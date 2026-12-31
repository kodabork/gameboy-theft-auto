"""Ready-made pairs of pixels for trees, lamps and other fixed things: python3 tools/pixel_pairs.py <src/assets.c> <src/assets.h> <pack in> <pack out>

One screen halfword shows two pixels of a picture, so drawing took two reads from ROM for every row. A tree's crown right
at the camera is up to 10,000 of them. These pictures (never drawn mirrored) also get their pixels in pairs, one read a
row: every column c with column c + 1 and with column c + 2, all that is needed up to a step of 2 columns a pixel. The
old columns stay: for smaller sizes, for pairs that show one column twice, for the PC build.

Bit 27 of a directory's pixel offset says that the word before it is the place of the pairs in the pack:
    the pairs' offset in the pack
    for each band of rows (tools/split_rows.py)
        its first row << 16 | end << 24
        for each column, for c + 1 and for c + 2: offset in halfwords | first row << 16 | end << 24
A pair is the left pixel | right pixel << 8. If either is see-through the high byte is 0, and the low one says what there
is: left pixel - 104, right pixel - 104 + 128, or 120 for nothing."""
import re
import struct
import sys

import numpy as np

KINDS = ('TREE', 'LAMP', 'PROP_STREETTREE', 'PROP_WATERTOWER', 'FX_BEAM', 'FX_GARAGE')
FLAG, BASE, LIMIT = 1 << 27, (1 << 27) - 1, 65536


def main(source, header, given, out):
    c, h = open(source).read(), open(header).read()
    rows = [[int(v) for v in r.split(',')] for r in re.findall(r'\{([^{}]*)\}', c[c.index('spr_frames['):]) if r.count(',') == 5]
    names = {m[1]: int(m[2]) for m in re.finditer(r'#define (\w+) +(\d+)\b', h)}
    pack = bytearray(open(given, 'rb').read())
    many, plain = names['SPR_NFRAMES'], len(pack)
    starts = sorted(v for k, v in names.items() if re.match(r'(PED_[A-Z_]+|PROP_\w+|TREE|LAMP|FX_\w+|ST_\w+|CAT_\w+|CAR_WRECK|BLOOD_\w+)$', k) and v < many)
    todo = []
    for k in KINDS:                          # its pictures, and the other sizes of each
        a = names[k]
        for i in range(a, min(s for s in starts + [many] if s > a)):
            todo += [i] + [many - 1 + to for to in (rows[i][5] & 0xffff,) if to]
            while rows[i][5] >> 16:
                i = many - 1 + (rows[i][5] >> 16)
                todo.append(i)
    done, left = {}, 0
    for i in todo:
        w, hh = rows[i][:2]
        at = struct.unpack_from('<I', pack, 4 * i)[0]
        base = struct.unpack_from('<I', pack, at)[0]
        if at in done:
            struct.pack_into('<I', pack, 4 * i, done[at])
            continue
        if base >> 31 or base & FLAG or w < 2:
            continue
        bands, old = (base >> 28) + 1, pack[at + 4:at + 4 + 4 * w * ((base >> 28) + 1)]
        px, have, words = [], {}, b''
        for b in range(bands):
            im = np.zeros((hh, w + 2), int)
            for x, e in enumerate(struct.unpack_from('<%dI' % w, old, 4 * w * b)):
                rel, t, end = e & 0xffff, e >> 16 & 255, e >> 24
                if end > t:
                    im[t:end, x] = np.frombuffer(bytes(pack[(base & BASE) + rel:(base & BASE) + rel + end - t]), np.uint8)
            assert ((im == 0) | (im >= 104) & (im < 224)).all()
            ys = np.nonzero(im.any(1))[0]
            words += struct.pack('<I', int(ys[0]) << 16 | (int(ys[-1]) + 1) << 24 if len(ys) else 255 << 16)
            for x in range(w):
                for gap in (1, 2):
                    l, r = im[:, x], im[:, x + gap]
                    ys = np.nonzero(l | r)[0]
                    if x + gap >= w or not len(ys):
                        words += struct.pack('<I', 255 << 16)
                        continue
                    a, e = int(ys[0]), int(ys[-1]) + 1
                    l, r = l[a:e], r[a:e]
                    v = np.where((l > 0) & (r > 0), l | r << 8, np.where(l > 0, l - 104, np.where(r > 0, r - 104 + 128, 120))).astype('<u2').tobytes()
                    if v not in have:
                        have[v] = sum(len(q) for q in px) // 2
                        px.append(v)
                    assert have[v] < LIMIT
                    words += struct.pack('<I', have[v] | a << 16 | e << 24)
        while len(pack) % 4:
            pack.append(0)
        pairs = len(pack)
        pack += b''.join(px)
        while len(pack) % 4:
            pack.append(0)
        block = len(pack)
        pack += struct.pack('<I', pairs) + words
        pack += struct.pack('<I', block)
        done[at] = len(pack)
        struct.pack_into('<I', pack, 4 * i, len(pack))
        pack += struct.pack('<I', base | FLAG) + old
    assert len(pack) < FLAG
    open(out, 'wb').write(pack)
    print('pixel_pairs: %d pictures, %d bytes more' % (len(done), len(pack) - plain))


main(*sys.argv[1:])
