"""Losslessly share sprite columns without changing the GBA blitter or its access cost.

Run after make_pack. Sprites share 64 KiB windows (16-bit relative offsets).
Cars have private windows because customization writes to a frame-sized buffer:
tools/borough.py packs them, with the material in the matching key.
"""
from pathlib import Path
from struct import iter_unpack, unpack_from, pack_into
import re
import sys

import car_pack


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
    # Rarely changing pictures are packed like close cars: people lying or tumbling, the burnt-out car up close.
    down, block = constant('PED_DOWN'), constant('PED_BLOCK')
    packed = set(range(constant('CAR_WRECK'), constant('CAR_WRECK') + 66))
    for name, first in re.findall(r'#define (PED_[A-Z_]+) (\d+)', h):
        if int(first) >= cars:
            packed.update(range(int(first) + down, int(first) + block))
    # So are the three story characters' near pictures: they are never in a crowd (v2.41). Not the player: he is
    # shown at this size while running, and unpacking every step cost 0.6 fps on foot.
    for name in ('PED_BOHDAN', 'PED_DEE', 'PED_MARTA'):
        packed.update(range(constant(name), constant(name) + block))
    # And what passers-by show only now and then (v3.15.1): standing still, running away, aiming. Their walk is drawn
    # straight from ROM. 37 pictures a direction: 4 idle, 16 of the walk, 16 of the run, 1 aiming.
    for name, first in re.findall(r'#define (PED_[A-Z_]+) (\d+)', h):
        if int(first) >= cars and name != 'PED_PLAYER':
            packed.update(int(first) + i for i in range(down) if not 4 <= i % 37 < 20)
    # Niko on the move with a gun (v3.17), in the numbers of Roman's and Dee's distant pictures
    import mh_legs_numbers
    packed.update(mh_legs_numbers.number(n, constant('PED_BOHDAN'), constant('PED_DEE'), block) for n in range(mh_legs_numbers.COUNT))
    entry = [None]*count                    # columns [(pixels, top, bottom)] of each frame
    for j in range(cars,count):
        end = tables[j+1] if j+1<count else bases[0]
        entry[j] = [(src[bases[j]+rel:bases[j]+rel+bottom-top] if bottom>top else b'',top,bottom)
                    for rel,top,bottom in iter_unpack('<HBB',src[tables[j]+4:end])]
    out = bytearray(4*count)
    at = [0]*count                          # each frame's table
    first, same = {}, {}                    # a picture that is exactly like an earlier one is that one (v3.16.1: Niko's faster runs from the side)
    for j in range(cars,count):
        k = first.setdefault((j in packed, tuple(entry[j])), j)
        if k != j: same[j] = k
    for j in range(cars,count):
        if j in same:
            pack_into('<I',out,4*j,at[same[j]])
            continue
        at[j] = len(out)
        pack_into('<I',out,4*j,len(out))
        out += bytes(4 if j in packed else 4+4*len(entry[j]))
    for j in sorted(packed - set(same)):
        pack_into('<I',out,at[j],len(out) | 1<<31)
        columns = [(t,b) if b>t else (0,0) for _,t,b in entry[j]]
        out += car_pack.stream(columns,b''.join(p for p,_,_ in entry[j]))
    rest = [j for j in range(cars,count) if j not in packed and j not in same]
    size = {j: sum(len(p) for p,_,_ in entry[j]) for j in rest}
    while rest:
        n = total = 0
        while n<len(rest) and total+size[rest[n]]<=65535:
            total += size[rest[n]]
            n += 1
        window, rest = rest[:n], rest[n:]
        blob, offsets = compact([p for j in window for p,_,_ in entry[j] if p], 1)
        for j in window:
            pack_into('<I',out,at[j],len(out))
            for x,(p,top,bottom) in enumerate(entry[j]):
                pack_into('<HBB',out,at[j]+4+4*x,offsets[p] if p else 0,top,bottom)
        out += blob
    out += bytes(8)
    Path(dest).write_bytes(out)
    print('Shared sprites', len(out), 'bytes')


if __name__ == '__main__':
    share(*sys.argv[1:])
