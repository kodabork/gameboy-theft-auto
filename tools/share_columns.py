"""Losslessly share sprite columns without changing the GBA blitter or its access cost.

Run after make_pack and make_mods. Unmodified sprites share 64 KiB windows
(16-bit relative offsets). Cars have private windows because customization
writes to a frame-sized buffer. Their matching key includes material and
wing information, so sharing is safe for every combination of parts.
"""
from pathlib import Path
from struct import pack, unpack_from, pack_into
import re
import sys


def compact(columns, step):
    # A longest-overlap-first pass joins chains. Keep original indices and
    # copy each chain only once. Identical columns already share a node.
    unique = list(dict.fromkeys(columns))
    n = len(unique)
    first = list(range(n))
    last = first.copy()
    edges = {}
    for overlap in range(24*step, 0, -step):
        starts = {}
        for i, s in enumerate(unique):
            if first[i] == i and len(s) >= overlap:
                starts.setdefault(s[:overlap], []).append(i)
        for i, s in enumerate(unique):
            if last[i] != i or len(s) < overlap:
                continue
            candidates = starts.get(s[-overlap:])
            if not candidates:
                continue
            # Never close a cycle.
            if candidates[-1] == first[i]:
                if len(candidates) == 1:
                    continue
                candidates[-1], candidates[-2] = candidates[-2], candidates[-1]
            j = candidates.pop()
            edges[i] = j, overlap
            first[last[j]] = first[i]
            last[first[i]] = last[j]
            first[j] = first[i]
            last[i] = last[j]
    blob = bytearray()
    offset = {}
    for i in range(n):
        if first[i] != i:
            continue
        shared = 0
        while True:
            s = unique[i]
            offset[s] = (len(blob)-shared)//step
            blob.extend(s[shared:])
            if i not in edges:
                break
            i, shared = edges[i]
    assert len(offset) == n
    for s, pos in offset.items():
        assert blob[pos*step:pos*step+len(s)] == s
    return blob, offset


def material(data, index):
    pos, = unpack_from('<I', data, 4*index)
    length, count = unpack_from('<HH', data, pos)
    start = pos+4+2*count
    tags = bytearray()
    for code in data[start:start+length]:
        tags.extend(bytes([code >> 5])*((code & 31)+1))
    for p in unpack_from('<%dH'%count, data, pos+4):
        tags[p & 32767] |= 16 if p & 32768 else 8
    return tags


def encode(tags):
    wing = bytearray()
    runs = bytearray()
    for i, tag in enumerate(tags):
        if tag & 24:
            wing += pack('<H', i | (32768 if tag & 16 else 0))
        t = (tag & 7) << 5
        if runs and t <= runs[-1] < t+31:
            runs[-1] += 1
        else:
            runs.append(t)
    return pack('<HH', len(runs), len(wing)//2) + wing + runs + bytes(len(runs)%2)


def share(header, source, masks, dest, out_masks):
    h = Path(header).read_text()
    def constant(name):
        return int(re.search(r'#define '+name+r' (\d+)', h)[1])
    cars = constant('CAR_NSETS') * constant('CAR_SET_FRAMES')
    src, mods = Path(source).read_bytes(), Path(masks).read_bytes()
    count = unpack_from('<I',src)[0]//4
    tables = unpack_from('<%dI'%count,src)
    bases = [unpack_from('<I',src,t)[0] for t in tables] + [len(src)-8]
    out = bytearray(src[:bases[0]])
    newmods = bytearray(mods[:unpack_from('<I',mods)[0]])
    i = 0
    while i < count:
        start = i
        car = i < cars
        step = 2 if car else 1
        i += 1
        while not car and i<count and bases[i+1]-bases[start]<=65535:
            i += 1
        columns = {}
        for j in range(start,i):
            data = src[bases[j]:bases[j+1]]
            if car:
                tags = material(mods,j)
                assert len(tags) == len(data)
                paired = bytearray(len(data)*2)
                paired[::2], paired[1::2] = data, tags
                data = bytes(paired)
            end = tables[j+1] if j+1<count else bases[0]
            for p in range(tables[j]+4,end,4):
                rel,top,bottom = unpack_from('<HBB',src,p)
                if bottom>top:
                    columns[p] = data[rel*step:(rel+bottom-top)*step]
        blob, offsets = compact(columns.values(), step)
        assert len(blob)//step <= bases[i]-bases[start]
        for j in range(start,i):
            pack_into('<I',out,tables[j],len(out))
        for p,s in columns.items():
            pack_into('<H',out,p,offsets[s])
        if car:
            pack_into('<I',newmods,4*start,len(newmods))
            newmods += encode(blob[1::2])
            assert material(newmods,start) == blob[1::2]
        out += blob[::step]
    out += bytes(8)
    Path(dest).write_bytes(out)
    Path(out_masks).write_bytes(newmods)
    print('Shared columns saved',len(src)+len(mods)-len(out)-len(newmods),'bytes')


if __name__ == '__main__':
    share(*sys.argv[1:])
