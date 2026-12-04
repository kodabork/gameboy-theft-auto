# Original facade textures (next version): pixel-art building fronts drawn here from simple shapes,
# stored as run-length columns so the wall renderer fills runs exactly like the old facade bands
# (same speed shape: one fill per run, never one texture read per pixel).
#
# Scale: 8 texels per metre (2 game units per texel). Tiles:
#   storey  32 x 28 texels (4 m bay, 3.5 m storey)
#   ground  48 x 32 texels (6 m shop front, 4 m tall)
#   cornice 16 x  8 texels (1 m parapet at the roof line)
# Each run stores its bottom edge (game units above the tile's base) and a palette index for each of
# 8 variants: light side / shade side x 4 fog levels. Mip levels 1..3 merge runs to 2/4/8 texels.
#
# Output: src/textures.c, src/textures.h, build/textures_preview.png
import sys, os, numpy as np
from PIL import Image

OUT_C, OUT_H, PREVIEW = sys.argv[1], sys.argv[2], sys.argv[3]
TEX_PAL_BASE, TEX_NCOL = 224, 28                    # new colours at 224..251 (sprites use 104..223)

def C(*c): return np.array(c, np.float32)
# ------------------------------------------------------------------ 3x5 pixel font for shop signs
FONT = {
 'A': '010101111101101', 'B': '110101110101110', 'C': '011100100100011', 'D': '110101101101110',
 'E': '111100110100111', 'F': '111100110100100', 'G': '011100101101011', 'H': '101101111101101',
 'I': '111010010010111', 'K': '101101110101101', 'L': '100100100100111', 'M': '101111111101101',
 'N': '110101101101101', 'O': '010101101101010', 'P': '110101110100100', 'Q': '010101101110011',
 'R': '110101110101101', 'S': '011100010001110', 'T': '111010010010010', 'U': '101101101101111',
 'V': '101101101101010', 'W': '101101111111101', 'Y': '101101010010010', 'Z': '111001010100111',
 "'": '010010000000000', '&': '010101010101011', ' ': '000000000000000', '2': '110001010100111',
 '4': '101101111001001', '7': '111001010010010', '1': '010110010010111', '0': '111101101101111',
}
def text(img, s, x, y, col):
    for ch in s:
        g = FONT[ch]
        for k in range(15):
            if g[k] == '1': img[y + k // 3, x + k % 3] = col
        x += 4
def text_w(s): return len(s) * 4 - 1

def rect(img, x0, y0, x1, y1, col):                 # inclusive-exclusive
    img[max(0, y0):y1, max(0, x0):x1] = col

def window(img, x0, y0, w, h, frame, sash=True, glass=C(46, 60, 84), refl=C(104, 136, 172)):
    rect(img, x0 - 1, y0 - 1, x0 + w + 1, y0 + h + 1, frame)
    rect(img, x0, y0, x0 + w, y0 + h, glass)
    for i in range(w):                               # sky reflection: one diagonal streak per pane
        for j in range(h):
            if 0 <= (i + j) - (w // 2) < 3 and j < h * 0.7: img[y0 + j, x0 + i] = refl
    if sash: rect(img, x0, y0 + h // 2, x0 + w, y0 + h // 2 + 1, frame)

# ------------------------------------------------------------------ storey tiles
def st_brick(wall=C(164, 76, 56), mortar=C(146, 66, 50)):
    t = np.zeros((28, 32, 3), np.float32); t[:] = wall
    for y in range(0, 28, 4): rect(t, 0, y, 32, y + 1, mortar)        # brick courses (merge away at mip 1+)
    for wx in (5, 19):                                                  # paired sash windows
        rect(t, wx - 2, 4, wx + 10, 6, C(204, 194, 172))               # stone lintel
        window(t, wx, 7, 8, 14, C(226, 222, 210))
        rect(t, wx - 2, 22, wx + 10, 23, C(204, 194, 172))             # sill
    return t
def st_brick_fe():                                   # brick with a black fire escape
    t = st_brick()
    rect(t, 2, 22, 30, 24, C(30, 30, 32))                              # landing
    for x in range(3, 30, 3): rect(t, x, 18, x + 1, 22, C(30, 30, 32)) # railings
    rect(t, 2, 17, 30, 18, C(30, 30, 32))
    return t
def st_brown():
    t = np.zeros((28, 32, 3), np.float32); t[:] = C(118, 80, 62)
    for wx in (6, 20):
        rect(t, wx - 2, 2, wx + 8, 5, C(150, 112, 88))                 # carved stone cap
        window(t, wx, 6, 6, 17, C(60, 40, 32))
        rect(t, wx - 1, 24, wx + 7, 25, C(150, 112, 88))
    return t
def st_office():
    t = np.zeros((28, 32, 3), np.float32)
    rect(t, 0, 0, 32, 6, C(66, 76, 90))                                 # spandrel
    for y in range(6, 28):                                              # glass, brighter toward the top
        t[y, :] = C(96, 150, 196) if y < 12 else (C(76, 124, 170) if y < 20 else C(60, 102, 148))
    for x in range(0, 32, 8): rect(t, x, 0, x + 1, 28, C(176, 182, 188))
    return t
def st_modern():
    t = np.zeros((28, 32, 3), np.float32); t[:] = C(196, 192, 182)
    window(t, 3, 7, 26, 14, C(70, 72, 76), sash=False, glass=C(52, 70, 92), refl=C(120, 150, 180))
    rect(t, 0, 24, 32, 25, C(170, 166, 156))
    return t
def st_stucco(wall, trim=C(240, 238, 228)):
    t = np.zeros((28, 32, 3), np.float32); t[:] = wall
    for wx in (6, 20):
        window(t, wx, 7, 7, 13, trim, glass=C(56, 90, 124), refl=C(130, 170, 204))
        rect(t, wx - 3, 7, wx - 1, 20, wall * 0.78)                    # shutters
        rect(t, wx + 8, 7, wx + 10, 20, wall * 0.78)
        rect(t, wx - 2, 21, wx + 9, 22, trim)
    rect(t, 0, 0, 32, 1, wall * 0.9)
    return t
def st_shed():
    t = np.zeros((28, 32, 3), np.float32)
    for x in range(32): t[:, x] = C(150, 156, 160) if (x % 4) < 2 else C(122, 128, 134)   # vertical ribs: free
    rect(t, 0, 3, 32, 8, C(86, 100, 108))                               # high window strip
    for x in range(0, 32, 4): rect(t, x, 3, x + 1, 8, C(60, 64, 68))
    return t

# ------------------------------------------------------------------ ground-floor tiles
def shop(sign, wall, awn=None, board=C(28, 30, 34), ink=C(240, 220, 120), glass=C(52, 70, 92)):
    t = np.zeros((32, 48, 3), np.float32); t[:] = wall
    rect(t, 0, 0, 48, 2, wall * 0.8)                                    # band
    rect(t, 3, 3, 45, 11, board)                                        # sign board
    text(t, sign, 24 - text_w(sign) // 2, 5, ink)
    if awn is not None:                                                 # striped awning
        for x in range(2, 46): rect(t, x, 12, x + 1, 17, awn if (x // 3) % 2 == 0 else C(236, 234, 226))
        rect(t, 2, 17, 46, 18, awn * 0.7)
    top = 19 if awn is not None else 13
    rect(t, 3, top, 30, 30, glass)                                      # display window
    for i in range(27):
        for j in range(30 - top):
            if 0 <= i + j - 12 < 3: t[top + j, 3 + i] = C(110, 140, 170)
    rect(t, 6, 26, 26, 30, C(150, 120, 80))                             # goods on display
    rect(t, 34, top, 44, 31, C(60, 44, 32))                             # door
    rect(t, 35, top + 1, 43, top + 8, glass)
    rect(t, 0, 30, 48, 32, C(70, 66, 62))                               # plinth
    return t
def lobby():
    t = np.zeros((32, 48, 3), np.float32); t[:] = C(60, 64, 70)
    rect(t, 0, 0, 48, 5, C(176, 182, 188))
    for y in range(5, 30): t[y, :] = C(90, 138, 180) if y < 14 else C(64, 104, 146)
    for x in range(0, 48, 8): rect(t, x, 5, x + 1, 30, C(176, 182, 188))
    rect(t, 18, 14, 30, 30, C(36, 40, 46)); rect(t, 23, 14, 25, 30, C(176, 182, 188))
    rect(t, 0, 30, 48, 32, C(150, 150, 146))
    return t
def stoop(wall):
    t = np.zeros((32, 48, 3), np.float32); t[:] = wall
    window(t, 5, 8, 8, 14, C(60, 40, 32)); window(t, 35, 8, 8, 14, C(60, 40, 32))
    rect(t, 18, 4, 30, 6, C(150, 112, 88))
    rect(t, 19, 7, 29, 26, C(46, 30, 22)); rect(t, 20, 8, 28, 13, C(56, 80, 104))
    for k in range(4): rect(t, 15 - k, 26 + k * 1, 33 + k, 27 + k, C(150, 112, 88) if k % 2 == 0 else C(128, 94, 74))
    rect(t, 0, 30, 48, 32, C(90, 64, 50))
    return t
def garage():
    t = np.zeros((32, 48, 3), np.float32)
    for x in range(48): t[:, x] = C(150, 156, 160) if (x % 4) < 2 else C(122, 128, 134)
    rect(t, 4, 6, 34, 31, C(176, 150, 70))                              # roll-up door
    for y in range(8, 31, 3): rect(t, 4, y, 34, y + 1, C(150, 126, 58))
    rect(t, 38, 14, 45, 31, C(70, 76, 82))
    rect(t, 0, 31, 48, 32, C(70, 70, 70))
    return t

BRICK, BROWN, CREAM = C(164, 76, 56), C(118, 80, 62), C(228, 216, 180)
MINT, PEACH, SKY = C(150, 198, 176), C(232, 186, 150), C(170, 198, 216)
STOREY = [st_brick(), st_brick_fe(), st_brown(), st_office(), st_modern(),
          st_stucco(MINT), st_stucco(PEACH), st_stucco(CREAM), st_stucco(SKY), st_shed()]
GROUND = [shop('DELI', BRICK, C(30, 110, 60)), shop('PIZZA', BRICK, C(170, 30, 30)),
          shop('BODEGA', BRICK, C(230, 180, 40), ink=C(250, 250, 250)), shop('LAUNDRY', BRICK, None, ink=C(140, 200, 240)),
          shop('BAR', BROWN, None, ink=C(240, 90, 80)), stoop(BROWN), shop('TAILOR', BROWN, C(40, 50, 110)),
          lobby(), shop('CAFE', C(196, 192, 182), C(110, 60, 30)), shop('SHOES', C(196, 192, 182), None, ink=C(250, 250, 250)),
          shop('DINER', MINT, C(200, 40, 50), ink=C(250, 240, 120)), shop('NAILS', PEACH, C(220, 90, 140)),
          shop('GROCERY', CREAM, C(40, 120, 70)), shop('HARDWARE', SKY, None, ink=C(250, 200, 60)), garage()]
def cornice(base, light):
    t = np.zeros((8, 16, 3), np.float32); t[:] = base
    rect(t, 0, 0, 16, 2, light); rect(t, 0, 2, 16, 3, base * 0.7)
    for x in range(1, 16, 3): rect(t, x, 3, x + 2, 5, light)              # dentils
    rect(t, 0, 6, 16, 7, base * 0.8)
    return t
CORNICE = [cornice(BRICK, C(206, 196, 176)), cornice(BROWN, C(150, 112, 88)), cornice(C(66, 76, 90), C(176, 182, 188)),
           cornice(C(196, 192, 182), C(222, 218, 210)), cornice(MINT, C(240, 238, 228)), cornice(C(150, 156, 160), C(120, 126, 132))]
# styles: storey tiles, ground tiles, cornice
STYLES = [
    ((0, 0, 1), (0, 1, 2, 3, 0, 2), 0),        # 0 brick tenement
    ((2,), (5, 5, 4, 6, 5), 1),                # 1 brownstone
    ((3,), (7,), 2),                           # 2 office tower
    ((4,), (8, 9, 7), 3),                      # 3 modern
    ((5, 6, 7, 8), (10, 11, 12, 13), 4),       # 4 pastel stucco
    ((9,), (14,), 5),                          # 5 warehouse
]

# ------------------------------------------------------------------ variants and palette
haze = np.array((170, 174, 178), np.float32)
fog_pct = (0, 20, 46, 80)
SHADE = np.array((0.72, 0.75, 0.82), np.float32)     # shade side: darker and a little cooler
def variant(rgb, light, fog):
    c = rgb * (1.0 if light else SHADE)
    return c + (haze - c) * fog_pct[fog] / 100

# the fixed world palette (entries 8..103), computed exactly like palette_build in world.c
base_rgb = [(74,74,77),(150,147,140),(200,168,62),(70,96,52),(124,62,48),(98,72,58),(136,135,132),(176,156,122),(82,100,116),(52,72,86),(196,198,200),(56,52,50)]
dark_pct = (92, 88, 80, 88, 74, 74, 78, 76, 66, 86, 82, 74)
def q15(c): return (np.clip(np.array(c) // 8, 0, 31) * 8).astype(np.float32)
fixed = {}
for m in range(12):
    for f in range(4):
        for l in range(2):
            v = [base_rgb[m][k] * (100 if l else dark_pct[m]) // 100 for k in range(3)]
            c = [v[k] + (haze[k] - v[k]) * fog_pct[f] // 100 for k in range(3)]
            fixed[8 + m * 8 + f * 2 + l] = q15(c)
fix_idx = np.array(sorted(fixed)); fix_rgb = np.array([fixed[i] for i in fix_idx])
W_ = np.array((1.0, 1.25, 0.8), np.float32)
def lab(c): return np.sqrt(np.clip(np.asarray(c, np.float32), 0, 255) / 255) * W_

tiles = STOREY + GROUND + CORNICE
allc = []
for t in tiles:
    u = np.unique(t.reshape(-1, 3), axis=0)
    for l in (0, 1):
        for f in range(4): allc.append(variant(u, l, f))
allc = np.concatenate(allc)
uc, cnt = np.unique(np.round(allc), axis=0, return_counts=True)
S = lab(uc); wts = cnt.astype(np.float32)
F = lab(fix_rgb)
rng = np.random.default_rng(1)
free = S[rng.choice(len(S), TEX_NCOL, replace=False, p=wts / wts.sum())]
for it in range(30):
    P = np.concatenate([F, free])
    a = ((S[:, None] - P[None]) ** 2).sum(-1).argmin(1)
    for k in range(TEX_NCOL):
        m = a == len(F) + k
        if m.any(): free[k] = (S[m] * wts[m, None]).sum(0) / wts[m].sum()
free_rgb = q15((free / W_) ** 2 * 255)
pal_idx = np.concatenate([fix_idx, np.arange(TEX_PAL_BASE, TEX_PAL_BASE + TEX_NCOL)])
pal_rgb = np.concatenate([fix_rgb, free_rgb])
P = lab(pal_rgb)
def nearest(c):
    return pal_idx[((lab(c)[:, None] - P[None]) ** 2).sum(-1).argmin(1)]

# ------------------------------------------------------------------ run-length columns
runs = []            # (h_end_units, c[8])
cols = []            # per tile: per mip: per column: first run index
tile_meta = []
NMIP = 4
for t in tiles:
    H, Wt = t.shape[:2]
    first = len(cols)
    for mip in range(NMIP):
        g = 1 << mip
        for x in range(Wt):
            col = t[:, x]
            # mip: each group of g texels takes its most common colour
            keys = [tuple(c) for c in col]
            out = []
            for y0 in range(0, H, g):
                grp = keys[y0:y0 + g]
                best = max(set(grp), key=grp.count)
                out += [best] * len(grp)
            cols.append(len(runs))
            y = 0
            while y < H:
                y1 = y
                while y1 < H and out[y1] == out[y]: y1 += 1
                c = np.array(out[y], np.float32)[None]
                cv = [int(nearest(variant(c, l, f))[0]) for l in (0, 1) for f in range(4)]
                runs.append(((H - y1) * 2, cv))
                y = y1
    tile_meta.append((Wt, H * 2, first))
assert len(runs) < 65536 and len(cols) < 65536

# ------------------------------------------------------------------ write C
L = ['/* generated by tools/make_textures.py: original facade textures as run-length columns */',
     '#include "textures.h"', '']
L.append('const TexRun tex_runs[%d] = {' % len(runs))
for h, cv in runs: L.append('  {%d,{%s}},' % (h, ','.join(map(str, cv))))
L.append('};')
L.append('const unsigned short tex_cols[%d] = {' % len(cols))
for i in range(0, len(cols), 16): L.append('  ' + ','.join(map(str, cols[i:i + 16])) + ',')
L.append('};')
L.append('const TexTile tex_tiles[%d] = {' % len(tile_meta))
for w, hu, f in tile_meta: L.append('  {%d,%d,%d},' % (w, hu, f))
L.append('};')
def rgb15(c): r, g, b = (np.clip(c, 0, 255) // 8).astype(int); return r | (g << 5) | (b << 10)
L.append('const unsigned short tex_palette[%d] = { %s };' % (TEX_NCOL, ','.join(str(rgb15(c)) for c in free_rgb)))
ns = len(STOREY); ng = len(GROUND)
L.append('const TexStyle tex_styles[%d] = {' % len(STYLES))
for st, gr, co in STYLES:
    sl = list(st) + [st[0]] * (4 - len(st)); gl = list(gr) + list(gr) * 8
    L.append('  {%d,%d,{%s},{%s},%d},' % (len(st), len(gr), ','.join(str(i) for i in sl[:4]),
             ','.join(str(ns + i) for i in gl[:8]), ns + ng + co))
L.append('};')
open(OUT_C, 'w').write('\n'.join(L) + '\n')
open(OUT_H, 'w').write('''#ifndef TEXTURES_H
#define TEXTURES_H
typedef struct { unsigned char h, c[8]; } TexRun;                       /* bottom edge (units above tile base), colour per variant (light*4 + fog) */
typedef struct { unsigned char w, hu; unsigned short col0; } TexTile;   /* width in texels, height in units, first column (mip m: col0 + m*w + x) */
typedef struct { unsigned char ns, ng, st[4], gr[8], co; } TexStyle;   /* storey tiles, ground tiles, cornice */
extern const TexRun tex_runs[];
extern const unsigned short tex_cols[];
extern const TexTile tex_tiles[];
extern const unsigned short tex_palette[];
extern const TexStyle tex_styles[];
#define TEX_PAL_BASE %d
#define TEX_NCOL %d
#define TEX_NSTYLES %d
#define TEX_NMIP %d
#endif
''' % (TEX_PAL_BASE, TEX_NCOL, len(STYLES), NMIP))

# ------------------------------------------------------------------ preview (quantised, lit side, no fog)
pal_full = np.zeros((256, 3)); pal_full[pal_idx] = pal_rgb
rows = []
def qimg(t, light=1, fog=0):
    u, inv = np.unique(t.reshape(-1, 3), axis=0, return_inverse=True)
    return pal_full[nearest(variant(u, light, fog))][inv.reshape(-1)].reshape(t.shape)
def pad(img, h, w):
    o = np.full((h, w, 3), 40.0); o[:img.shape[0], :img.shape[1]] = img; return o
strip1 = np.concatenate([pad(qimg(t), 30, 34) for t in STOREY], 1)
strip2 = np.concatenate([pad(qimg(t), 34, 50) for t in GROUND[:8]], 1)
strip3 = np.concatenate([pad(qimg(t), 34, 50) for t in GROUND[8:]], 1)
Wm = max(strip1.shape[1], strip2.shape[1], strip3.shape[1])
img = np.concatenate([pad(s, s.shape[0], Wm) for s in (strip1, strip2, strip3)], 0)
Image.fromarray(img.astype(np.uint8)).resize((img.shape[1] * 4, img.shape[0] * 4), Image.NEAREST).save(PREVIEW)
print('tiles', len(tiles), 'runs', len(runs), 'bytes', len(runs) * 9 + len(cols) * 2,
      'avg runs/col mip0', round(np.mean([cols[t[2] + x + 1] - cols[t[2] + x] for t in tile_meta for x in range(t[0] - 1)]), 1))
