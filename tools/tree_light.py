# v2.21: relight the street-tree sprites (TREE, PROP_STREETTREE) in place, in the finished sprite set.
# Their renders came out almost black-green with black trunks, so they read as dark blobs. Each canopy pixel
# keeps its leaf-clump texture (its brightness relative to its neighbours) but gets sunlight from above and
# the sun side; trunks become grey-brown bark, lit on one side. Colours are matched to the existing sprite
# palette, so nothing else changes. Run once, after append_fx.py, on a freshly generated build/assets.bin.
#   python3 tools/tree_light.py src/assets.c src/assets.h build/assets.bin
import sys, os, re, numpy as np
cfile, hfile, bfile = sys.argv[1:4]
csrc, hsrc = open(cfile).read(), open(hfile).read()
table = [tuple(int(v) for v in r) for r in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+)\}', csrc.split('spr_frames')[1].split('};')[0])]
pal15 = [int(v) for v in re.search(r'spr_palette\[\d+\] = \{\s*(.*?)\};', csrc, re.S).group(1).replace('\n', '').split(',') if v.strip()]
pal = np.array([((c & 31) / 31.0, ((c >> 5) & 31) / 31.0, ((c >> 10) & 31) / 31.0) for c in pal15], np.float32)
NCOL = len(pal)                       # index NCOL (1-based) is the shadow colour
def tolab(c): return np.sqrt(np.clip(c, 0, 1)) * np.array((1.0, 1.25, 0.8), np.float32)
pal_lab = tolab(pal[:NCOL - 1])
d = np.fromfile(bfile, np.uint8)
BAYER = (np.array([[0, 2], [3, 1]], np.float32) + 0.5) / 4 - 0.5
GAIN = float(__import__('os').environ.get('TREE_GAIN', '1.0'))

def relight(fi):
    w, h, ox, oy, upx, off = table[fi]
    a = d[off:off + w * h].reshape(w, h).T.copy()            # rows x cols, palette index (1-based), 0 clear
    solid = (a > 0) & (a != NCOL)
    widths = solid.sum(1)
    canopy_rows = np.flatnonzero(widths > max(6, w // 6))
    top, bot = canopy_rows.min(), canopy_rows.max()
    rgb = np.zeros((h, w, 3), np.float32); rgb[solid] = pal[a[solid] - 1]
    lum = rgb.mean(2)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    # local texture: brightness against a 5x5 average of the canopy (as many centimetres in near_sprites.py's finer picture)
    k = max(2, round(2 * 164 / upx)); pad = np.pad(lum * solid, k); cnt = np.pad(solid.astype(np.float32), k)
    s = sum(pad[k + i:k + i + h, k + j:k + j + w] for i in range(-k, k + 1) for j in range(-k, k + 1))
    n = sum(cnt[k + i:k + i + h, k + j:k + j + w] for i in range(-k, k + 1) for j in range(-k, k + 1))
    tex = np.clip(lum / np.maximum(s / np.maximum(n, 1), 1e-3), 0.4, 1.8)
    out = rgb.copy()
    cols = np.flatnonzero(solid[top:bot + 1].any(0)); cx0, cx1 = cols.min(), cols.max()
    yn = (yy - top) / max(1, bot - top)                       # 0 top of the canopy, 1 bottom
    xn = (xx - cx0) / max(1, cx1 - cx0)                       # 0 left, 1 right (sun on the right, as the sky)
    light = (1 - yn) * 0.75 + xn * 0.30                      # 0..1.05
    base_dark = np.array((0.06, 0.12, 0.05)); base_lit = np.array((0.27, 0.52, 0.22))
    for c in range(3):
        v = base_dark[c] + (base_lit[c] - base_dark[c]) * np.clip(light, 0, 1) * GAIN
        out[..., c] = v * tex ** 1.6
    # brighter leaf green on the sunlit clumps (palette has (64,152,72); yellower greens map to orange)
    hi = (tex > 1.15) & (light > 0.6)
    out[hi] = out[hi] * 0.7 + np.array((0.25, 0.60, 0.28)) * 0.3
    # trunk: below the canopy, grey-brown bark lit on the sun side
    trunk = solid & (yy > bot)
    for r in range(bot + 1, h):
        xs = np.flatnonzero(solid[r])
        if len(xs) == 0: continue
        x0, x1 = xs.min(), xs.max()
        t = (xx[r, xs] - x0) / max(1, x1 - x0)
        out[r, xs] = np.array((0.26, 0.20, 0.15))[None] * (0.7 + 0.7 * t)[:, None]
    canopy = solid & ~trunk
    # inside the canopy just above the trunk: darker, under the leaves
    out[canopy & (yn > 0.85)] *= 0.8
    # with outlines on (SPR_OUTLINE=1), keep the dark ring of the silhouette
    m = np.pad(solid, 1)
    inner = m[1:-1, 1:-1] & m[:-2, 1:-1] & m[2:, 1:-1] & m[1:-1, :-2] & m[1:-1, 2:]
    edge = solid & ~inner & (os.environ.get('SPR_OUTLINE', '0') != '0')
    out[edge] = rgb[edge] * 0.9
    out[edge & trunk] = out[edge & trunk] * 0.6           # bark keeps a darker rim, not black
    cd = np.clip(out + (BAYER[yy.astype(int) & 1, xx.astype(int) & 1] * 0.04)[..., None], 0, 1)
    keep = solid & ~(edge & ~trunk)
    L_ = tolab(cd[keep])
    idx = ((L_[:, None, :] - pal_lab[None]) ** 2).sum(-1).argmin(1) + 1
    a[keep] = idx
    d[off:off + w * h] = a.T.reshape(-1)

names = dict(re.findall(r'#define (TREE|PROP_STREETTREE) (\d+)', hsrc))
for nm in ('TREE', 'PROP_STREETTREE'): relight(int(names[nm]))
d.tofile(bfile)
print('trees relit')
