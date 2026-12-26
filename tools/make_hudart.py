# HUD art (next version), drawn here: big outlined digits for the clock and money (heavy, condensed,
# in the spirit of classic crime-game HUDs, our own design), weapon icons, wanted stars and a heart.
# All 4bpp OBJ tiles sharing one 16-colour palette bank. Writes src/hudart.c / .h and a preview PNG.
import sys, numpy as np
from PIL import Image, ImageDraw, ImageFont

OUT_C, OUT_H, PREV = sys.argv[1:4]
PAL = [(0, 0, 0), (255, 255, 255), (8, 8, 10), (200, 200, 205), (140, 140, 148), (80, 80, 88),
       (110, 215, 90), (76, 150, 64), (255, 205, 40), (150, 95, 10), (230, 40, 40), (110, 10, 14),
       (255, 140, 140), (70, 160, 240), (20, 60, 120), (40, 40, 46)]
WHITE, BLACK, LGREY, MGREY, DGREY, GREEN, DGREEN, GOLD, DGOLD, RED, DRED, PINK, BLUE, DBLUE, PANEL = range(1, 16)

def outline(m, w=1):
    """pixels next to the shape (8-neighbourhood) for a black edge"""
    o = np.zeros_like(m)
    H, W = m.shape
    for dy in range(-w, w + 1):
        for dx in range(-w, w + 1):
            sh = np.zeros_like(m)
            ys, yd = (slice(max(dy, 0), H), slice(0, H - max(dy, 0))) if dy >= 0 else (slice(0, H + dy), slice(-dy, H))
            xs, xd = (slice(max(dx, 0), W), slice(0, W - max(dx, 0))) if dx >= 0 else (slice(0, W + dx), slice(-dx, W))
            sh[ys, xs] = m[yd, xd]
            o |= sh
    return o & ~m

def tiles_of(img):
    """index image (h x w, multiples of 8) -> list of 8 u32 rows per tile, row-major tile order (1D OBJ mapping)"""
    H, W = img.shape; out = []
    for ty in range(H // 8):
        for tx in range(W // 8):
            t = img[ty * 8:(ty + 1) * 8, tx * 8:(tx + 1) * 8]
            out.append([sum(int(t[y, x]) << (x * 4) for x in range(8)) for y in range(8)])
    return out

# ------------------------------------------------------------------ big digits (8 x 16 each)
# v3.12: laid out by hand like the small text (tools/textfont.py): 2 pixel strokes, rounded corners ('+' = softer)
F_, O_, L_, R_, T_, B_ = '######', '##  ##', '##    ', '    ##', '+####+', '#####+'
BIG = {
 '0': [(T_, 1), (F_, 1), (O_, 8), (F_, 1), (T_, 1)],
 '1': [('  ##', 1), (' ###', 1), ('####', 1), ('  ##', 9)],
 '2': [(T_, 1), (F_, 1), (O_, 2), (R_, 1), ('   +##', 1), ('  +##+', 1), (' +##+ ', 1), ('+##+  ', 1), ('##+   ', 1), (F_, 2)],
 '3': [(T_, 1), (F_, 1), (O_, 1), (R_, 2), ('  ####', 1), ('  ####', 1), (R_, 2), (O_, 1), (F_, 1), (T_, 1)],
 '4': [('  +###', 1), ('  ####', 1), (' +#+##', 1), (' ## ##', 1), ('+#+ ##', 1), ('## +##', 1), ('##  ##', 1), (F_, 2), (R_, 3)],
 '5': [(F_, 2), (L_, 2), (B_, 1), (F_, 1), (R_, 3), (O_, 1), (F_, 1), (T_, 1)],
 '6': [(T_, 1), (F_, 1), (O_, 1), (L_, 1), (B_, 1), (F_, 1), (O_, 4), (F_, 1), (T_, 1)],
 '7': [(F_, 2), (R_, 1), ('   +##', 1), ('   ##+', 2), ('  +## ', 1), ('  ##+ ', 2), (' +##  ', 1), (' ##   ', 2)],
 '8': [(T_, 1), (F_, 1), (O_, 3), (T_, 1), (F_, 1), (O_, 3), (F_, 1), (T_, 1)],
 '9': [(T_, 1), (F_, 1), (O_, 4), (F_, 1), ('+#####', 1), (R_, 1), (O_, 1), (F_, 1), (T_, 1)],
 '$': [('  ##  ', 1), (T_, 1), (F_, 1), ('##    ', 2), (B_, 1), ('+#####', 1), (R_, 2), (F_, 1), (T_, 1), ('  ##  ', 1)],
 ':': [('  ', 3), ('##', 2), ('  ', 3), ('##', 2), ('  ', 2)],
}
def big_glyph(ch, fill, dark):
    rows = [r for r, n in BIG[ch] for _ in range(n)]; w = len(rows[0]); x = 1 + (6 - w + 1) // 2
    assert len(rows) == 12, ch
    img = np.zeros((16, 8), np.uint8)
    for y, r in enumerate(rows):
        for k, c in enumerate(r): img[2 + y, x + k] = {'#': fill, '+': dark, ' ': 0}[c]
    img[outline(img > 0)] = BLACK
    return img
DIGITS = '0123456789$:'
big_white = [big_glyph(c, WHITE, LGREY) for c in DIGITS]
big_green = [big_glyph(c, GREEN, DGREEN) for c in DIGITS]

# ------------------------------------------------------------------ weapon icons (32 x 16)
def icon(draw_fn):
    S = 8
    im = Image.new('L', (32 * S, 16 * S), 0); d = ImageDraw.Draw(im)
    draw_fn(d, S)
    a = np.asarray(im.resize((32, 16), Image.BOX)).astype(np.float32) / 255
    m = a > 0.40
    m[:, 0] = m[:, -1] = False; m[0, :] = m[-1, :] = False
    img = np.zeros((16, 32), np.uint8)
    img[outline(m)] = BLACK
    img[m] = WHITE
    hi = m & ~np.roll(m, 1, axis=0)                          # top edges catch the light
    lo = m & ~np.roll(m, -1, axis=0)
    img[m] = LGREY; img[hi] = WHITE; img[lo] = MGREY
    return img
def P(d, S, pts, v=255): d.polygon([(x * S, y * S) for x, y in pts], fill=v)
def R(d, S, x0, y0, x1, y1, v=255): d.rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], fill=v)
def fist(d, S):
    d.rounded_rectangle([8 * S, 3 * S, 24 * S, 13 * S], radius=3 * S, fill=255)
    for k in range(4): d.ellipse([(9 + k * 3.6) * S, 2 * S, (13 + k * 3.6) * S, 7 * S], fill=255)
    d.rounded_rectangle([5 * S, 6 * S, 11 * S, 11 * S], radius=2 * S, fill=255)      # thumb
    for k in range(3): d.line([((12.5 + k * 3.6) * S, 3 * S), ((12.5 + k * 3.6) * S, 7 * S)], fill=0, width=S // 2)
def pistol(d, S):
    R(d, S, 7, 4, 27, 8); R(d, S, 26, 4.5, 28, 7.5)                                   # slide, muzzle
    P(d, S, [(9, 8), (15, 8), (14, 14), (8, 14)])                                     # grip
    d.arc([14 * S, 7 * S, 19 * S, 12 * S], 0, 180, fill=255, width=S)                 # trigger guard
def smg(d, S):
    R(d, S, 7, 4, 24, 9); R(d, S, 23, 5, 29, 7)                                       # body, barrel
    R(d, S, 13, 9, 16, 15)                                                            # magazine
    P(d, S, [(8, 9), (11, 9), (10, 14), (7, 14)])                                     # grip
    R(d, S, 2, 5, 7, 7)                                                               # folded stock
def shotgun(d, S):
    R(d, S, 9, 5, 31, 7.5); R(d, S, 17, 7.5, 25, 9.5)                                 # barrel, pump
    P(d, S, [(1, 6), (10, 4.5), (13, 9), (3, 11)])                                    # stock
def rifle(d, S):
    R(d, S, 9, 6, 31, 8); R(d, S, 11, 3, 19, 5); R(d, S, 13, 5, 15, 6)                # barrel, scope, mount
    R(d, S, 15, 8, 18, 13)                                                            # magazine
    P(d, S, [(1, 6), (11, 5), (12, 10), (2, 11)])                                     # stock
def rocket(d, S):
    R(d, S, 3, 4, 30, 9); R(d, S, 28, 3, 31, 10); R(d, S, 1, 3.5, 4, 9.5)             # tube, flares
    R(d, S, 13, 9, 16, 14); R(d, S, 18, 2, 21, 4)                                     # grip, sight
import os as _o, sys as _s
_s.path.insert(0, _o.path.dirname(__file__))
import real_icons
ICONS = real_icons.make()      # drawn from real-world weapon profiles

# ------------------------------------------------------------------ stars and heart (8 x 8)
def star(filled):
    S = 8; im = Image.new('L', (8 * S, 8 * S), 0); d = ImageDraw.Draw(im)
    c = 3.5 * S + S / 2; pts = []
    for k in range(10):
        r = (3.9 if k % 2 == 0 else 1.6) * S; a = -np.pi / 2 + k * np.pi / 5
        pts.append((c + r * np.cos(a), c + r * np.sin(a) + 0.3 * S))
    d.polygon(pts, fill=255)
    m = np.asarray(im.resize((8, 8), Image.BOX)) > 100
    img = np.zeros((8, 8), np.uint8)
    img[outline(m) & ~m] = BLACK
    if filled:
        img[m] = GOLD; low = m.copy(); low[:4] = False; img[low] = DGOLD
    else:
        img[m] = PANEL
    return img
def heart():
    m = np.array([[0,1,1,0,1,1,0,0],[1,1,1,1,1,1,1,0],[1,1,1,1,1,1,1,0],[1,1,1,1,1,1,1,0],[0,1,1,1,1,1,0,0],[0,0,1,1,1,0,0,0],[0,0,0,1,0,0,0,0],[0,0,0,0,0,0,0,0]], bool)
    img = np.zeros((8, 8), np.uint8); img[m] = RED; img[0:2, 1:3][m[0:2, 1:3]] = PINK
    return img
STARS = [star(True), star(False)]; HEART = heart()

# ------------------------------------------------------------------ write
tiles = []; idx = {}
def add(name, img):
    idx[name] = len(tiles); tiles.extend(tiles_of(img))
for i, c in enumerate(DIGITS): add('bigw_%d' % i, big_white[i])
add('star_on', STARS[0]); add('star_off', STARS[1]); add('heart', HEART)
for i, im in enumerate(ICONS): add('icon_%d' % i, im)     # last: only the shown one is in VRAM (gba_main.c text_objs)
for i, c in enumerate(DIGITS): add('bigg_%d' % i, big_green[i])     # PC preview only: the GBA shows the white ones in another palette bank
assert {(int(a), int(b)) for w, g in zip(big_white, big_green) for a, b in zip(w.ravel(), g.ravel())} == {(0, 0), (1, 6), (2, 2), (3, 7)}     # gba_main.c, bank 7
def rgb15(c): return (c[0] >> 3) | ((c[1] >> 3) << 5) | ((c[2] >> 3) << 10)
L = ['/* generated by tools/make_hudart.py: HUD digits, weapon icons, stars (4bpp OBJ tiles, one palette bank) */', '#include "hudart.h"',
     'const unsigned int hud_art_tiles[%d][8] = {' % len(tiles)]
for t in tiles: L.append('  {%s},' % ','.join('0x%08X' % v for v in t))
L.append('};')
L.append('const unsigned short hud_art_pal[16] = { %s };' % ','.join(str(rgb15(c)) for c in PAL))
open(OUT_C, 'w').write('\n'.join(L) + '\n')
H = ['#ifndef HUDART_H', '#define HUDART_H', 'extern const unsigned int hud_art_tiles[][8];', 'extern const unsigned short hud_art_pal[16];',
     '#define HUD_ART_NTILES %d' % len(tiles)]
H += ['#define HA_BIGW %d   /* 12 glyphs x 2 tiles (8x16): 0-9 $ : */' % idx['bigw_0'], '#define HA_BIGG %d' % idx['bigg_0'],
      '#define HA_ICON %d   /* 6 icons x 8 tiles (32x16), last: fists pistol smg shotgun rifle rockets */' % idx['icon_0'],
      '#define HA_STAR_ON %d' % idx['star_on'], '#define HA_STAR_OFF %d' % idx['star_off'], '#define HA_HEART %d' % idx['heart'], '#endif']
open(OUT_H, 'w').write('\n'.join(H) + '\n')
# preview: a HUD mock-up at 4x
pal = np.array(PAL, np.uint8)
can = np.zeros((40, 240), np.uint8) + 0
def put(img, x, y):
    sub = can[y:y + img.shape[0], x:x + img.shape[1]]; m = img > 0; sub[m] = img[m]
for i, ch in enumerate('09:01'): put(big_white[DIGITS.index(ch)], 150 + i * 7, 2)
for i, ch in enumerate('$00004980'): put(big_green[DIGITS.index(ch)], 136 + i * 7, 18)
for i, im in enumerate(ICONS): put(im, 2 + i * 34, 22)
for i in range(5): put(STARS[0 if i < 3 else 1], 200 + i * 8, 2)
put(HEART, 200, 12)
rgb = pal[can]; rgb[can == 0] = (90, 110, 140)
Image.fromarray(rgb).resize((240 * 4, 40 * 4), Image.NEAREST).save(PREV)
print('tiles', len(tiles))
