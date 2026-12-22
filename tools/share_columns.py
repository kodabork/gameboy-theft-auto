"""Losslessly share sprite columns without changing the GBA blitter or its access cost.

Run after make_pack. Sprites share 64 KiB windows (16-bit relative offsets).
Cars have private windows because customization writes to a frame-sized buffer:
tools/borough.py packs them, with the material in the matching key.
"""
from pathlib import Path
from struct import unpack_from, pack_into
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


def share(header, source, dest):
    """Every sprite but the cars (the first ones), which tools/borough.py packs."""
    h = Path(header).read_text()
    def constant(name):
        return int(re.search(r'#define '+name+r' (\d+)', h)[1])
    cars = constant('CAR_NSETS') * constant('CAR_SET_FRAMES')
    src = Path(source).read_bytes()
    count = unpack_from('<I',src)[0]//4
    tables = unpack_from('<%dI'%count,src)
    bases = [unpack_from('<I',src,t)[0] for t in tables] + [len(src)-8]
    out = bytearray(src[:bases[0]])
    i = cars
    while i < count:
        start = i
        i += 1
        while i<count and bases[i+1]-bases[start]<=65535:
            i += 1
        columns = {}
        for j in range(start,i):
            data = src[bases[j]:bases[j+1]]
            end = tables[j+1] if j+1<count else bases[0]
            for p in range(tables[j]+4,end,4):
                rel,top,bottom = unpack_from('<HBB',src,p)
                if bottom>top:
                    columns[p] = data[rel:rel+bottom-top]
        blob, offsets = compact(columns.values(), 1)
        assert len(blob) <= bases[i]-bases[start]
        for j in range(start,i):
            pack_into('<I',out,tables[j],len(out))
        for p,s in columns.items():
            pack_into('<H',out,p,offsets[s])
        out += blob
    out += bytes(8)
    Path(dest).write_bytes(out)
    print('Shared sprites', len(out), 'bytes')


if __name__ == '__main__':
    share(*sys.argv[1:])
