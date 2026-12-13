# Packed sprite pixels: each column keeps only the rows from the first to the last opaque pixel of itself and
# the neighbours within PAD_R (1) column, so a pair of adjacent columns can be read over the rows of both.
#   python3 tools/make_pack.py src/assets.c build/assets.bin build/sprpack.bin
# Layout (little endian, 4-byte aligned):
#   u32 tab[nframes]            offset of frame i's block
#   frame block: u32 base       offset of the frame's pixel bytes
#                u32 col[w]     rel | top << 16 | end << 24: column x's bytes are rows top..end-1 at
#                               base + rel; top..end covers the opaque rows of columns x-radius..x+radius (an
#                               empty neighbourhood is top 255, end 0)
#   pixel bytes of every frame, column after column: palette index (value + PAL_BASE), 0 = transparent
import re, sys, numpy as np
src, binf, out = sys.argv[1:4]
PAL_BASE = 103                                       # SPR_PAL_BASE: stored values are palette indices
PAD_R = 1                                            # render.c SPR_PAD_R
txt = open(src).read()
body = txt.split('spr_frames')[1].split('};')[0]
fr = [tuple(map(int, m)) for m in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(\d+)\}', body)]
d = np.fromfile(binf, np.uint8)
n = len(fr)
tabsize = 4 * n + sum(4 * (1 + f[0]) for f in fr)
tab = np.zeros(n, np.uint32); blocks = []; pix = bytearray(); pos = 4 * n
for i, (w, h, ox, oy, upx, off) in enumerate(fr):
    a = d[off:off + w * h].reshape(w, h)
    # Some compact minivan views include a sliver of the next sheet
    # row below the shadow. Keep everything through the ground contact.
    if 1800 <= i < 1900:
        gaps = np.flatnonzero(~a.any(axis=0))
        below = gaps[gaps > -oy]
        if below.size:
            a[:, below[0]:] = 0
    base = tabsize + len(pix); cols = np.zeros(w, np.uint32); rel = 0
    # Close cars often span two source columns per output pair.
    # Pad those columns once so the inner loop can skip bounds checks.
    radius = 2 if i < 3900 else PAD_R
    op = a != 0
    anyc = op.any(1)
    ft = np.where(anyc, np.argmax(op, 1), 255); fe = np.where(anyc, h - np.argmax(op[:, ::-1], 1), 0)
    for x in range(w):
        lo, hi = max(0, x - radius), min(w, x + radius + 1)
        t, e = int(ft[lo:hi].min()), int(fe[lo:hi].max())
        if t >= e: cols[x] = 255 << 16; continue
        assert rel < 65536 and e <= 255
        cols[x] = rel | (t << 16) | (e << 24)
        col = a[x, t:e].astype(np.int32)
        assert col.max() + PAL_BASE <= 255
        pix += np.where(col != 0, col + PAL_BASE, 0).astype(np.uint8).tobytes(); rel += e - t
    tab[i] = pos
    blocks.append(np.concatenate([np.array([base], np.uint32), cols]).tobytes()); pos += 4 * (1 + w)
assert pos == tabsize
with open(out, 'wb') as f:
    f.write(tab.tobytes())
    for b in blocks: f.write(b)
    f.write(bytes(pix))
    f.write(bytes(8))                                # slack: the sprite loops may read one byte past a column
print('sprpack: %d frames, %d bytes (tables %d, pixels %d)' % (n, tabsize + len(pix) + 8, tabsize, len(pix)))
