"""Cuts the empty stretches out of props and trees (v3.3): python3 tools/split_rows.py <src/assets.c> <src/assets.h> <pack in> <pack out>

A packed sprite column stores one run of rows, from its first solid pixel to its last. A street tree's runs from the
leaves down to the shadow on the ground, with up to half of it air, and an empty row costs the drawing loop more than
a filled one: a tree right at the camera took 210k cycles, 0.4 of a frame. Such pictures get up to 8 bands of rows,
each with its own column directory over the same pixels; blit (render.c) draws them one after the other.
Bits 28-30 of the directory's pixel offset = bands - 1, the directories follow each other. The rows left out are clear
in the column and in its neighbours, so the picture is the same. People and cars have no such gaps and stay as they are."""
import re
import struct
import sys

import numpy as np

SETUP, EMPTY, TOTAL = 4.0, 2.0, 6.0        # in rows drawn: a column in a band, a column with nothing in it, a band


def bands(solid):
    """solid: rows x columns, already widened by one column. The cheapest cut into bands and the rows it draws."""
    h, w = solid.shape
    cost = np.full((h + 1, h + 1), 1e9)
    for a in range(h):
        first = np.full(w, -1)
        last = np.zeros(w, int)
        for b in range(a, h):                # band a..b
            row = solid[b]
            first[row & (first < 0)] = b
            last[row] = b + 1
            some = first >= 0
            cost[a, b + 1] = (last - first)[some].sum() + SETUP * some.sum() + EMPTY * (w - some.sum()) + TOTAL
    best = np.full((9, h + 1), 1e9)
    prev = np.zeros((9, h + 1), int)
    best[0, 0] = 0
    for k in range(1, 9):
        t = best[k - 1][:, None] + cost
        prev[k], best[k] = t.argmin(0), t.min(0)
    whole = cost[0, h]
    k = int(best[1:, h].argmin()) + 1
    if best[k, h] > 0.85 * whole or whole - best[k, h] < 40:
        return None, whole, whole
    cuts, b = [], h
    for j in range(k, 0, -1):
        cuts.append((int(prev[j, b]), b))
        b = int(prev[j, b])
    return cuts[::-1], whole, best[k, h]


def main(source, header, given, out):
    c, h = open(source).read(), open(header).read()
    rows = [[int(v) for v in r.split(',')] for r in re.findall(r'\{([^{}]*)\}', c[c.index('spr_frames['):]) if r.count(',') == 5]
    names = {m[1]: int(m[2]) for m in re.finditer(r'#define (\w+) +(\d+)\b', h)}
    pack = bytearray(open(given, 'rb').read())
    n = struct.unpack_from('<I', pack, 0)[0] // 4
    done, cache, link = 0, {}, {}
    for i, r in enumerate(rows):             # the sizes of a car or a person belong to it
        for to in (r[5] & 0xffff, r[5] >> 16):
            if to:
                link.setdefault(names['SPR_NFRAMES'] - 1 + to, i)
    ped = sorted((v, k) for k, v in names.items() if re.match(r'(PED_[A-Z_]+|PROP_\w+|TREE|LAMP|FX_\w+|ST_\w+)$', k) and v > 1000)

    def root(i):
        for _ in range(9):
            if i < names['SPR_NFRAMES']:
                return i
            i = link.get(i, 0)
        return 0

    def kind(i):
        i = root(i)
        got = 'CAR'
        for v, k in ped:
            if v <= i:
                got = k
        return got

    seen = {}
    for i in range(n):
        k = kind(i)
        if k == 'CAR' or k.startswith('PED_'):
            continue
        w, hh = rows[i][:2]
        at = struct.unpack_from('<I', pack, 4 * i)[0]
        base = struct.unpack_from('<I', pack, at)[0]
        if base >> 28:
            continue
        if at in cache:
            if cache[at]:
                struct.pack_into('<I', pack, 4 * i, cache[at])
            continue
        cols = [(e & 0xffff, e >> 16 & 255, e >> 24) for e in struct.unpack_from('<%dI' % w, pack, at + 4)]
        im = np.zeros((hh, w), bool)
        for x, (rel, t, e) in enumerate(cols):
            if e > t:
                im[t:e, x] = np.frombuffer(bytes(pack[base + rel:base + rel + e - t]), np.uint8) != 0
        wide = im.copy()
        wide[:, 1:] |= im[:, :-1]
        wide[:, :-1] |= im[:, 1:]
        cuts, a, b = bands(wide)
        cache[at] = 0
        if not cuts:
            continue
        new = bytearray(struct.pack('<I', base | (len(cuts) - 1) << 28))
        for lo, hi in cuts:
            for x, (rel, t, e) in enumerate(cols):
                ys = np.nonzero(wide[lo:hi, x])[0]
                if len(ys):
                    y0, y1 = lo + int(ys[0]), lo + int(ys[-1]) + 1
                    assert t <= y0 and y1 <= e
                    new += struct.pack('<I', rel + y0 - t | y0 << 16 | y1 << 24)
                else:
                    new += b'\0\0\0\0'
        while len(pack) % 4:
            pack.append(0)
        cache[at] = len(pack)
        struct.pack_into('<I', pack, 4 * i, len(pack))
        pack += new
        done += 1
        s = seen.setdefault(k, [0, 0, 0])
        s[0] += 1; s[1] += a; s[2] += b
    open(out, 'wb').write(pack)
    print('split_rows: %d pictures in bands, pack %d bytes; %s' % (done, len(pack), ', '.join('%s %d (-%d%%)' % (k, v[0], 100 - 100 * v[2] / v[1]) for k, v in sorted(seen.items()))))


main(*sys.argv[1:])
