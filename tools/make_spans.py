# Per-column opaque spans of every sprite frame, so blit() skips the transparent rows above and below
# the figure (the picture is unchanged: only fully transparent pixels are skipped).
#   python3 tools/make_spans.py src/assets.c build/assets.bin build/sprspan.bin
# Layout: u32 offset (from the start of the file) per frame, then per column of that frame two bytes:
# first opaque row, last opaque row + 1 (an empty column is 255, 0).
import re, sys, numpy as np
src, binf, out = sys.argv[1:4]
txt = open(src).read()
body = txt.split('spr_frames')[1].split('};')[0]
fr = [tuple(map(int, m)) for m in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(\d+)\}', body)]
d = np.fromfile(binf, np.uint8)
n = len(fr)
offs = np.zeros(n, np.uint32); parts = []; pos = 4 * n
for i, (w, h, ox, oy, upx, off) in enumerate(fr):
    a = d[off:off + w * h].reshape(w, h) != 0
    anyc = a.any(1)
    first = np.where(anyc, np.argmax(a, 1), 255)
    end = np.where(anyc, h - np.argmax(a[:, ::-1], 1), 0)
    s = np.stack([first, end], 1).astype(np.uint8).ravel()
    offs[i] = pos; parts.append(s); pos += len(s)
with open(out, 'wb') as f:
    f.write(offs.tobytes())
    for s in parts: f.write(s.tobytes())
print('spans: %d frames, %d bytes' % (n, pos))
