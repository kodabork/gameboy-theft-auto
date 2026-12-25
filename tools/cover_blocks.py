"""Solid blocks inside every near car picture (v3.9): the street under them need not be drawn (render.c street_cover).

python3 tools/cover_blocks.py src/assets.c build/sprpack.bin build/cover.bin

8 bytes for each of the 66 near views (levels 0 and 1) of the 69 cars: two blocks x0, x1, y0, y1 in the picture's own
columns and rows (x1, y1 exclusive) in which every pixel is painted. The largest one, then the largest one beside it:
together about 70% of a car.
"""
import multiprocessing, re, struct, sys
from pathlib import Path
import numpy as np
import car_pack

CARS, SET, NEAR = 69, 100, 66

def solid(i):
    offset = struct.unpack_from('<I', DATA, struct.unpack_from('<I', DATA, 4 * i)[0])[0]
    w, h = REC[i][:2]
    a = np.zeros((h, w), bool)
    if offset >> 31:
        at = offset & 0x7fffffff
        cols, pos = car_pack.unpack_columns(DATA, at + 2, w)
        pixels = bytes(car_pack.decode(DATA, pos, struct.unpack_from('<H', DATA, at)[0]))
    else:
        at = struct.unpack_from('<I', DATA, 4 * i)[0] + 4
        cols = [struct.unpack_from('<HBB', DATA, at + 4 * x) for x in range(w)]
        pixels = DATA[offset & 0x07ffffff:(offset & 0x07ffffff) + w * h]
    for x, (rel, top, end) in enumerate(cols):
        if end > top: a[top:end, x] = np.frombuffer(pixels, np.uint8, end - top, rel) != 0
    return a

def largest(a):
    h, w = a.shape; run = [0] * (w + 1); best = (0, 0, 0, 0, 0)
    for y, row in enumerate(a.tolist()):
        stack = []
        for x in range(w + 1):
            n = run[x] = run[x] + 1 if x < w and row[x] else 0
            start = x
            while stack and stack[-1][1] >= n:
                start, tall = stack.pop()
                area = (x - start) * tall
                if area > best[0]: best = (area, start, x, y - tall + 1, y + 1)
            stack.append((start, n))
    return best[1:]

def blocks(i):
    a = solid(i); out = b''
    for _ in range(2):
        x0, x1, y0, y1 = largest(a)
        assert a[y0:y1, x0:x1].all()
        a[y0:y1, x0:x1] = False
        out += bytes((x0, x1, y0, y1))
    return out

if __name__ == '__main__':
    text = Path(sys.argv[1]).read_text(); DATA = Path(sys.argv[2]).read_bytes()
    REC = [[int(v) for v in r.split(',')] for r in re.findall(r'\{([-0-9,]+)\}', text.split('spr_frames[')[1].split('};')[0])]
    with multiprocessing.get_context('fork').Pool() as pool:
        out = b''.join(pool.map(blocks, [c * SET + p for c in range(CARS) for p in range(NEAR)], 16))
    Path(sys.argv[3]).write_bytes(out)
    print('Solid blocks', len(out), 'bytes')
