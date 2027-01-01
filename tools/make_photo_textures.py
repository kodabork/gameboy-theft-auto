# Next-version facades from free CC0 photo textures (ambientCG, see art/cc0/README) plus our own
# windows, shop fronts, awnings and signs, lit by make_facades.Facade, then shrunk to game texels.
#
# Output (per-pixel textures, column-major, one byte per texel = palette index):
#   src/textures.c / .h : tiles (storey 4x3.5 m, ground 6x4 m, cornice 2x1 m, tower 8x7 m),
#                         8 variants (light side / shade side x 4 fog levels) x 4 mip levels
#   preview PNG
import sys, os, numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
import make_facades as MF
from sky_palette import SKY, STARS
from make_facades import Facade, C, RES

SRC, OUT_C, OUT_H, PREVIEW = sys.argv[1:5]
TEX = 10                                   # texels per metre in the game
TEX_PAL_BASE, TEX_NCOL = 224, 26  # 250 and 251 are reserved for stars
# Dedicated colours for near lightboxes. Keep them out of the general
# texture quantizer so that brickwork and sky reflections never light up.
NEON = np.array([(225, 43, 52), (255, 224, 145), (83, 202, 240)], np.float32)/255
NATURAL = TEX_NCOL - len(NEON)
SIGN_BASE = TEX_PAL_BASE + NATURAL
TEX_PAD = 6                                # copies of each column's last texel: rows that sample a little past
                                           # the end of a section (rounding at storey edges) get the edge colour

# Real bricks (6.5 cm high) are smaller than a texel (5 cm close up, 10 cm further off), so a brick photo shrinks
# to random speckle that reads as low resolution. Draw larger courses in the photo's own colours instead:
# 20 cm high, 50 cm long, a 5 cm joint, each brick one even tone. CLEAN_BRICK=0 brings the photo speckle back.
CLEAN_BRICK = os.environ.get('CLEAN_BRICK', '1') == '1'
def clean_brick(p, seed):
    m = 2                                                    # the pattern covers 2 m, then repeats
    n = int(m * RES); r = np.random.default_rng(seed)
    y, x = np.mgrid[:n, :n] / RES + 1e-4
    row = (y / 0.2).astype(int); xs = x + (row & 1) * 0.25
    col = (xs / 0.5).astype(int) % 4
    flat = p.reshape(-1, 3); lum = flat.mean(1); o = np.argsort(lum)
    mid = flat[o[len(o) * 35 // 100: len(o) * 90 // 100]].mean(0)   # the brick faces, without joints and shine
    tone = r.choice([0.90, 0.97, 1.0, 1.04, 1.12], (10, 4))[row, col]
    out = mid[None, None] * tone[..., None]
    joint = ((y % 0.2) >= 0.15) | ((xs % 0.5) >= 0.45)
    out[joint] = mid * 0.72
    return np.clip(out, 0, 1).astype(np.float32)
_cache = {}
def photo(name, metres):
    """the photo resized so one repeat covers `metres` at RES samples per metre (linear light colours)"""
    k = (name, metres)
    if k not in _cache:
        im = Image.open(os.path.join(SRC, name + '.png')).convert('RGB')
        w = int(metres * RES); h = int(w * im.size[1] / im.size[0])
        _cache[k] = np.asarray(im.resize((w, h), Image.LANCZOS)).astype(np.float32) / 255
        if CLEAN_BRICK and name.startswith('Bricks'): _cache[k] = clean_brick(_cache[k], len(_cache))
    return _cache[k]

def surf(f, x0, y0, x1, y1, name, metres, tint=None, z=0.0, ox=0, oy=0):
    s = f.box(x0, y0, x1, y1)
    H, W = f.z[s].shape
    p = photo(name, metres)
    yy = (np.arange(H) + oy) % p.shape[0]; xx = (np.arange(W) + ox) % p.shape[1]
    a = p[yy][:, xx]
    if tint is not None:                                       # recolour: keep the photo's light and dark, swap the hue
        lum = a.mean(-1, keepdims=True); m = lum.mean()
        a = np.clip(tint[None, None] * (lum / max(m, 1e-3)), 0, 1)
    f.alb[s] = a
    f.z[s] = z

# ------------------------------------------------------------------ facades
def storey(wall, metres, tint=None, kind='sash', seed=1, frame=C(232, 228, 218), sill=C(200, 190, 170), shutters=False):
    f = Facade(4.0, 3.5)
    surf(f, 0, 0, 4, 3.5, wall, metres, tint, ox=seed * 37, oy=seed * 11)
    r = np.random.default_rng(seed)
    curt = [C(206, 196, 160), C(150, 46, 40), None, C(120, 140, 160), None]
    for i, wx in enumerate((0.55, 2.35)):
        if kind == 'sash':
            f.ledge(wx - 0.12, 0.42, wx + 1.22, 0.62, sill, 0.05)
            f.window(wx, 0.66, wx + 1.1, 2.75, frame=frame, curtain=curt[r.integers(5)], seed=seed * 7 + i)
            f.ledge(wx - 0.1, 2.78, wx + 1.2, 2.9, sill, 0.07)
        elif kind == 'tall':
            f.ledge(wx - 0.1, 0.3, wx + 1.1, 0.55, sill, 0.06)
            f.window(wx + 0.1, 0.6, wx + 0.9, 2.85, frame=C(70, 50, 40), curtain=curt[r.integers(5)], seed=seed * 7 + i)
            f.ledge(wx - 0.05, 2.9, wx + 1.05, 3.0, sill, 0.06)
        if shutters:
            f.fill(wx - 0.36, 0.66, wx - 0.08, 2.75, (tint if tint is not None else C(150, 150, 150)) * 0.7, 0.03)
            f.fill(wx + 1.18, 0.66, wx + 1.46, 2.75, (tint if tint is not None else C(150, 150, 150)) * 0.7, 0.03)
    f.weather(seed, 0.10)
    return f
def fire_escape(f):
    blk = C(28, 28, 30)
    f.fill(0.2, 2.9, 3.8, 3.02, blk, 0.6)
    for x in np.arange(0.25, 3.8, 0.18): f.fill(x, 2.25, x + 0.03, 2.9, blk, 0.62)
    f.fill(0.2, 2.2, 3.8, 2.28, blk, 0.62)
    # A ladder linking the landings, thick enough for the 10 texel/m tile.
    for x in (1.70,2.30):
        f.fill(x,0,x+.08,3.5,blk,.66)
    for y in np.arange(.08,3.5,.36):
        f.fill(1.70,y,2.38,y+.066,blk,.68)
    return f
def ground_shop(name, wall, metres, tint=None, awning=None, board=C(28, 30, 34), ink=C(244, 214, 110), seed=4):
    f = MF.shopfront(name, lambda ff: surf(ff, 0, 0, 6, 4, wall, metres, tint, ox=seed * 29), awning, board, ink, seed)
    return f
def ground_stoop(wall, metres, seed=6):
    f = Facade(6.0, 4.0)
    surf(f, 0, 0, 6, 4, wall, metres, ox=seed * 13)
    f.window(0.6, 1.0, 1.7, 3.0, frame=C(70, 50, 40), seed=seed); f.window(4.3, 1.0, 5.4, 3.0, frame=C(70, 50, 40), seed=seed + 1)
    f.ledge(2.2, 0.55, 3.8, 0.8, C(170, 150, 120), 0.08)
    f.fill(2.35, 0.85, 3.65, 3.3, C(60, 38, 26), -0.12, 0.15, False)
    f.window(2.5, 1.0, 3.5, 1.6, frame=C(60, 38, 26), depth=0.1, bars=0, seed=seed + 2)
    for k in range(5):                                         # stone stoop: each step a little further out
        surf(f, 1.9 - k * 0.12, 3.3 + k * 0.14, 4.1 + k * 0.12, 3.44 + k * 0.14, 'Bricks076A', 1.2, z=0.2 + k * 0.25)
    for x in (2.48,3.08):
        for y in (1.80,2.58):
            f.fill(x,y,x+.44,y+.54,C(92,57,37),-.10)
            f.fill(x+.06,y+.06,x+.38,y+.49,C(54,34,23),-.11)
    f.fill(3.38,2.15,3.53,2.28,C(203,160,78),-.03)
    f.weather(seed, 0.12)
    return f
def ground_garage(seed=7):
    f = Facade(6.0, 4.0)
    surf(f, 0, 0, 6, 4, 'CorrugatedSteel005', 2.0)
    f.fill(0.5, 0.8, 4.2, 4.0, C(186, 160, 80), -0.05)
    for y in np.arange(0.9, 4.0, 0.22): f.fill(0.5, y, 4.2, y + 0.04, C(140, 118, 56), -0.06)
    f.fill(4.7, 1.6, 5.6, 4.0, C(80, 86, 92), -0.04)
    # Frame the loading door and add a high strip of inspection windows.
    for x in (.40,4.20):
        f.fill(x,.7,x+.12,4,C(56,55,53),.08)
    for x in np.arange(.76,3.97,.84):
        f.fill(x,1.56,x+.64,1.96,C(39,45,49),.02)
        f.fill(x+.06,1.62,x+.58,1.88,C(91,111,124),.01)
    f.weather(seed, 0.2)
    return f
def ground_lobby(seed=8):
    f = Facade(6.0, 4.0)
    surf(f, 0, 0, 6, 4, 'Concrete034', 2.0)
    f.fill(0.0, 0.7, 6.0, 3.85, C(40, 52, 66), -0.08, 1.0, True)
    for x in np.arange(0, 6.01, 1.0): f.fill(x, 0.7, x + 0.08, 3.85, C(186, 190, 196), 0.0, 0.3, False)
    f.fill(2.4, 1.7, 3.6, 3.85, C(26, 30, 36), -0.1, 0.5, True)
    f.weather(seed, 0.05)
    return f
def cornice(wall, metres, tint=None, stone=C(206, 196, 176)):
    f = Facade(2.0, 1.0)
    surf(f, 0, 0, 2, 1, wall, metres, tint)
    f.ledge(0, 0.0, 2, 0.22, stone, 0.12)
    f.ledge(0, 0.22, 2, 0.30, stone * 0.8, 0.08)
    for x in np.arange(0.05, 2, 0.2): f.ledge(x, 0.32, x + 0.1, 0.45, stone, 0.06)
    f.weather(3, 0.12)
    return f

def rail_tile():
    """guard rail: smooth concrete with a light cap, a shadow line under it and a joint every 2 m (the balusters turned to specks)"""
    f = Facade(2.0, 1.0)
    f.ledge(0, 0.0, 2, 1.0, C(136, 135, 132), 0.0)                 # the ground's own concrete and pavement colours: they never shift
    f.ledge(0, 0.0, 2, 0.2, C(184, 176, 161), 0.0)
    f.ledge(0, 0.2, 2, 0.3, C(106, 105, 103), 0.0)
    f.ledge(0, 0.8, 2, 1.0, C(106, 105, 103), 0.0)
    return f

BRICK_R, BRICK_O, BRICK_D, BRICK_W = 'Bricks059', 'Bricks092', 'Bricks074', 'Bricks101'
PASTEL = {'mint': C(150, 204, 184), 'peach': C(236, 192, 158), 'cream': C(232, 222, 190), 'sky': C(168, 200, 222), 'rose': C(222, 160, 160)}
STOREY = [storey(BRICK_R, 1.0, seed=1), fire_escape(storey(BRICK_R, 1.0, seed=2)), storey(BRICK_O, 1.1, seed=3),
          storey(BRICK_D, 1.4, seed=4, kind='tall', sill=C(176, 160, 130)),                  # 3 brownstone-ish
          storey('Plaster001', 1.5, PASTEL['mint'], seed=5, shutters=True, frame=C(244, 242, 236), sill=C(244, 242, 236)),
          storey('Plaster001', 1.5, PASTEL['peach'], seed=6, shutters=True, frame=C(244, 242, 236), sill=C(244, 242, 236)),
          storey('Plaster001', 1.5, PASTEL['cream'], seed=7, frame=C(244, 242, 236), sill=C(244, 242, 236)),
          storey('Plaster001', 1.5, PASTEL['sky'], seed=8, shutters=True, frame=C(244, 242, 236), sill=C(244, 242, 236)),
          storey(BRICK_W, 1.0, seed=9)]
GROUND = [ground_shop(None, BRICK_R, 1.0, None, C(36, 120, 64)), ground_shop(None, BRICK_R, 1.0, None, None, seed=8),
          ground_shop(None, BRICK_O, 1.1, None, None, seed=9), ground_shop(None, BRICK_O, 1.1, None, None, seed=10),
          ground_stoop(BRICK_D, 1.4), ground_shop(None, BRICK_D, 1.4, None, None, seed=11),
          ground_shop(None, 'Plaster001', 1.5, PASTEL['mint'], None, seed=12),
          ground_shop(None, 'Plaster001', 1.5, PASTEL['peach'], C(220, 90, 140), seed=13),
          ground_shop(None, 'Plaster001', 1.5, PASTEL['cream'], C(40, 120, 70), seed=14),
          ground_shop(None, 'Plaster001', 1.5, PASTEL['sky'], C(110, 60, 30), seed=15),
          ground_lobby(), ground_garage(), ground_shop(None, 'Concrete034', 2.0, None, None, seed=16)]
GSIGN = ['deli', 'pizza', 'bodega', 'laundry', None, 'bar', 'diner', 'nails', 'grocery', 'cafe', 'lobby', 'garage', 'hardware']
CORNICE = [cornice(BRICK_R, 1.0), cornice(BRICK_D, 1.4, stone=C(170, 150, 120)), cornice('Plaster001', 1.5, PASTEL['cream'], C(244, 242, 236)),
           cornice('Concrete034', 2.0, None, C(190, 192, 194)), cornice('CorrugatedSteel005', 2.0, None, C(130, 134, 138)), rail_tile()]

def tower(name):                                                # the photo-scanned towers, used as they are (8 m x 7 m per repeat)
    im = Image.open(os.path.join(SRC, name + '.png')).convert('RGB').resize((8 * TEX, 8 * TEX), Image.LANCZOS)
    return np.asarray(im).astype(np.float32)[:7 * TEX] / 255
TOWERS = [tower('Facade018A'), tower('Facade019A'), tower('Facade020A'), tower('Facade006')]

# Preserve the left/right difference of the original high-resolution
# render while applying the same glass, sill and lighting pass to both.
detail = []
close_tiles = []
def shrink(f):
    source = f.render()
    t = MF.down(source, TEX)
    hi = MF.down(source, TEX*2)
    close_tiles.append(hi)
    hi = (hi[::2] + hi[1::2]) * .5
    detail.append((hi[:,1::2] - hi[:,::2]) * .5)
    h, w = t.shape[:2]
    y, x = np.mgrid[:h, :w]
    glass = glass_mask(f, w, h)
    # Keep the glazing recessed under its lintel without painted streaks.
    t[glass] += (.04 + .15*(1-y[glass]/h)**2)[:,None]*[.52,.76,1.]
    above = np.roll(glass, 1, axis=0)
    above[0] = False
    t[glass & ~above] *= .68
    t[glass & ~np.roll(glass, 1, axis=1)] *= .80
    if h == 35:
        sill = above & ~glass
        t[sill] += np.array([.16,.14,.11])
        t[np.roll(sill, 1, axis=0) & ~glass] *= .70
    if h == 40:
        # Contact shade where the facade meets the pavement. Keep the
        # shop fascia clear for the painted and illuminated signs.
        t[-4:] *= np.array([.97,.88,.76,.63])[:,None,None]
        t[12:16] *= np.array([.68,.78,.90,.96])[:,None,None]
    return np.clip(t, 0, 1)

def glass_mask(f, w, h):
    mask = Image.fromarray(f.glass.astype(np.uint8)*255)
    return np.asarray(mask.resize((w, h), Image.BOX)) >= 160

import signs
sign_masks = []
sign_masks2 = []
word_w = []                                                       # where the letters of its name are (20 texels/m)
def signed(f, key):
    t = shrink(f)
    before = t.copy()
    if key: signs.SIGNS[key](t)
    sign_masks.append(Image.fromarray((np.abs(t-before).max(-1) > .05).astype(np.uint8)*255))
    # the same sign drawn at 20 texels/m for the close-up bank (not the 10 texel/m blow-up)
    hi = close_tiles[-1]; hb = hi.copy()
    if key: signs.SIGNS[key](signs.S2(hi))
    word_w.append(signs.word_mask(key, hi.shape) if key in signs.BOARDS else None)
    close_tiles[-1] = np.clip(hi, 0, 1)
    sign_masks2.append(np.abs(close_tiles[-1] - hb).max(-1) > .05)
    return np.clip(t, 0, 1)
tiles = [shrink(t) for t in STOREY] + [signed(t, k) for t, k in zip(GROUND, GSIGN)] + [shrink(t) for t in CORNICE] + TOWERS
NS, NG, NC, NT = len(STOREY), len(GROUND), len(CORNICE), len(TOWERS)
# v2.13: soft shading where the wall meets the sidewalk (the bottom 0.6 m of every ground floor, up to 38% darker), baked in
if os.environ.get('WALL_AO', '1') == '1':
    for _i in range(NS, NS + NG):
        for _t, _n in ((tiles[_i], 6), (close_tiles[_i], 12)):
            _r = np.arange(_n, dtype=np.float32)                    # 0 = bottom row
            _t[-_n:] *= (1 - 0.38 * (1 - _r / _n) ** 1.5)[::-1, None, None]
# styles: storey tiles, ground tiles, cornice
STYLES = [((0, 0, 1, 2), (0, 1, 2, 3), 0),          # 0 brick tenement
          ((3,), (4, 4, 5, 4), 1),                  # 1 brownstone
          ((NS + NG + NC - NS - NG - NC,), (10,), 3),  # 2 office: tower tile (set below)
          ((8,), (10, 12), 3),                      # 3 modern
          ((4, 5, 6, 7), (6, 7, 8, 9), 2),          # 4 pastel stucco
          ((8,), (11,), 4),                         # 5 warehouse
          ((8,), (11,), 5)]                         # 6 guard rail (all parapet)

# ------------------------------------------------------------------ variants, palette, data
haze = np.array((209, 225, 232), np.float32) / 255
fog_pct = (0, 20, 46, 80)
SUN = np.array((1.27, 1.15, 1.01), np.float32)
SHADE = np.array((0.75, 0.87, 1.06), np.float32)
def variant(rgb, light, fog):
    grey = rgb.mean(-1, keepdims=True)
    c = np.clip((grey + 1.35*(rgb-grey)) * (SUN if light else SHADE), 0, 1)
    return c + (haze - c) * fog_pct[fog] / 100

# v3.16 (owner: "jaggy and sharp"): a wall is drawn one texel a pixel, whichever lies under it, so detail finer than the pixels breaks up.
# The close bank is therefore softened here, as texture filtering would: each texel takes a part of its neighbours. 0 = as it was.
SOFT = float(os.environ.get('WALL_SOFT', .8))
def soften(a, k=1.0, axes=(0, 1)):
    for ax in axes:
        b = np.concatenate((a.take([0], ax), a, a.take([-1], ax)), ax); n = a.shape[ax]
        a = a + SOFT * k * ((b.take(range(0, n), ax) + b.take(range(2, n + 2), ax)) / 4 - a / 2)
    return a
def mips(t):
    out = [t]
    for m in range(1, 4):
        im = Image.fromarray((t * 255).astype(np.uint8))
        w, h = max(1, t.shape[1] >> m), max(1, t.shape[0] >> m)
        small = np.asarray(im.resize((w,h),Image.LANCZOS),np.float32)/255
        # Retain the main vertical frames between windows at middle distance.
        if m <= 2:
            smooth = (np.roll(small,1,axis=1)+np.roll(small,-1,axis=1))*.5
            small = np.clip(small+.14*(1-SOFT)*(small-smooth),0,1)
        out.append(soften(small, .6))
    return out

base_rgb = [(64,72,88),(184,176,161),(255,194,51),(90,156,72),(124,62,48),(98,72,58),(136,135,132),(204,180,134),(80,103,126),(26,113,145),(239,236,218),(56,52,50)]
dark_pct = (85, 81, 80, 86, 74, 74, 78, 76, 70, 83, 82, 74)
hz = (209, 225, 232)
fixed = {}
for m in range(12):
    for fg in range(4):
        for l in range(2):
            v = [base_rgb[m][k] * (100 if l else dark_pct[m]) // 100 for k in range(3)]
            c = [v[k] + (hz[k] - v[k]) * fog_pct[fg] // 100 for k in range(3)]
            fixed[8 + m * 8 + fg * 2 + l] = (np.clip(np.array(c) // 8, 0, 31) * 8)
# Reserve warm night colours for actual windows, keeping masonry unlit.
fix_idx = np.array(sorted(set(fixed) - set(SKY) - {73, 75, 77, 79})); fix_rgb = np.array([fixed[i] for i in fix_idx], np.float32) / 255
W_ = np.array((1.0, 1.25, 0.8), np.float32)
def lab(c): return np.sqrt(np.clip(c, 0, 1)) * W_
samp = []
rng = np.random.default_rng(3)
for ti, t in enumerate(tiles):
    if ti == NS + NG + NC - 1: continue                     # the guard rail takes what the buildings use
    px = t.reshape(-1, 3)
    for l in (0, 1):
        for fg in range(3):
            samp.append(variant(px[rng.choice(len(px), min(len(px), 400), replace=False)], l, fg))
S = lab(np.concatenate(samp)); F = lab(fix_rgb)
free = S[rng.choice(len(S), NATURAL, replace=False)]
for it in range(25):
    P = np.concatenate([F, free])
    a = np.empty(len(S), np.int32)
    for k in range(0, len(S), 20000): a[k:k + 20000] = ((S[k:k + 20000, None] - P[None]) ** 2).sum(-1).argmin(1)
    for k in range(NATURAL):
        m = a == len(F) + k
        if m.any(): free[k] = S[m].mean(0)
free_rgb = np.clip(((free / W_) ** 2 * 31).round() / 31, 0, 1)
pal_idx = np.concatenate([fix_idx, np.arange(TEX_PAL_BASE, TEX_PAL_BASE + NATURAL)])
pal_rgb = np.concatenate([fix_rgb, free_rgb]); P = lab(pal_rgb)
BAYER = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], np.float32) + 0.5) / 16 - 0.5
def quant(img, amp=0.026):
    H, W = img.shape[:2]
    yy, xx = np.mgrid[0:H, 0:W]
    d = np.clip(img + (BAYER[yy & 3, xx & 3] * amp)[..., None], 0, 1)
    L_ = lab(d.reshape(-1, 3)); out = np.empty(len(L_), np.int32)
    for k in range(0, len(L_), 20000): out[k:k + 20000] = ((L_[k:k + 20000, None] - P[None]) ** 2).sum(-1).argmin(1)
    return pal_idx[out].reshape(H, W)

# Keep the original 20 samples/metre on both axes for nearby walls.
# Transfer the lighting from the base tile, but not its downsampling blur.
for name in ('Facade018A','Facade019A','Facade020A','Facade006'):
    tower_img = Image.open(os.path.join(SRC, name + '.png')).convert('RGB')
    close_tiles.append(np.asarray(tower_img.resize((160,160),Image.LANCZOS),np.float32)[:140]/255)

# v2.28: one bank of texel pairs (the two pixels of a wall column), in a vertical mip and four horizontal ones.
# A wall column is two pixels wide; the renderer picks the horizontal level by how many texels it steps over per
# column, so windows seen at an angle are averaged instead of skipped, and head-on walls get a true texel a pixel.
def halfgroups(img, spec, g):
    """img (h, w, 3) and spec (h, w; palette index or -1 where it has a fixed colour) shrunk to groups of g columns,
    an even number of them: (rgb, spec)"""
    h, w = img.shape[:2]; n = max(2, -(-w // g)); n += n & 1
    out = np.zeros((h, n, 3), np.float32); sp = np.full((h, n), -1, np.int32)
    for i in range(n):
        a = min(i * g, w - 1); b = max(a + 1, min((i + 1) * g, w))
        out[:, i] = np.sqrt((img[:, a:b] ** 2).mean(1))
        s = spec[:, a:b]; many = (s >= 0).sum(1) * 2 >= (b - a)
        for y in np.nonzero(many)[0]:
            v = s[y][s[y] >= 0]; sp[y, i] = np.bincount(v).argmax()
    if g > 1:                                             # keep some of the window rhythm that averaging washes out
        smooth = (np.roll(out, 1, 1) + np.roll(out, -1, 1)) * .5
        out = np.clip(out + .12 * (1 - SOFT) * (out - smooth), 0, 1)
        out = soften(out, .8, (1,))
    return out, sp
def pair_columns(img, spec, g, pad, every=False, sign=None):
    rgb, sp = halfgroups(img, spec, g)
    q = quant(rgb, amp=0); q[sp >= 0] = sp[sp >= 0]
    if sign: sign(q)
    if every:                                             # a pair starting at every pixel: (0,1) (1,2) (2,3) ..
        q = np.stack((q, np.concatenate((q[:, 1:], q[:, -1:]), 1)), 2).reshape(len(q), -1)
    h, n = q.shape
    pr = q.reshape(h, n // 2, 2).transpose(1, 0, 2).astype(np.uint8)
    return np.pad(pr, ((0, 0), (0, pad), (0, 0)), mode='edge').tobytes(), n // 2
def sign_ink(tile, l, fg):
    """a shop's board, letters and the shade between them, as palette entries"""
    x0, y0, x1, y1 = (2 * v for v in signs.BOARDS[GSIGN[tile-NS]][1]); box = np.s_[y0+4:y1-3, x0+4:x1-3]
    rgb, letters = close_tiles[tile][box], word_w[tile-NS][box]
    cb, ci = np.median(rgb[~letters], 0), np.median(rgb[letters], 0)
    def one(c, lamp=True):
        r, g, b = c
        if lamp and not fg:                                                        # lit at night, by the rule for all sign paint
            if b > .62 and b > 1.38*r: return SIGN_BASE+2
            if r > .80 and g > .65: return SIGN_BASE+1
            if r > .58 and g < .55*r: return SIGN_BASE
        return int(quant(variant(c[None, None], l, fg), amp=0)[0, 0])
    return one(cb), one(ci), one((cb + ci) / 2, False)
def sign_of(tile, fine, l, fg, m, lv):
    """paints a shop's sign into one of the coarser versions: the same board, word and colours as close up, in letters as long as
    there are columns for them (0.2 m), as a bar where the word is beyond that"""
    if not NS <= tile < NS + NG: return None
    gx, gy = groups(m, lv) << (m + 1 if m else 0), 1 << (m + 1 if m else 0)         # texels of the close version in one of this
    key = GSIGN[tile-NS]; lit = sign_masks2[tile-NS] & (fine >= SIGN_BASE)
    def paint(q):
        h, n = q.shape
        for y in range(h):                                                         # lit lettering and neon: what covers most of a texel
            for x in range(n):
                if fg: break
                a = fine[y*gy:y*gy+gy, x*gx:x*gx+gx]; b = lit[y*gy:y*gy+gy, x*gx:x*gx+gx]
                if b.size and b.mean() > .5: q[y, x] = np.bincount(a[b]).argmax()
        if key not in signs.BOARDS: return
        word, (x0, y0, x1, y1), (cx, cy) = signs.BOARDS[key]
        x0, y0, x1, y1, cx, cy = (2 * v for v in (x0, y0, x1, y1, cx, cy))
        ib, ii, im = sign_ink(tile, l, fg)
        ys, xs = np.nonzero(word_w[tile-NS]); ty0, ty1, tx0, tx1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        Y, X = np.mgrid[:h, :n]; py, px = (Y + .5) * gy, (X + .5) * gx
        if gx <= 2:                                                                # close up: clean letters on a clean board
            q[(py > ty0 - 2) & (py < ty1 + 2) & (px > tx0 - 2) & (px < tx1 + 2)] = ib
            q[word_w[tile-NS].reshape(h, n, gx).mean(2) >= .5] = ii
            return
        q[(py > y0) & (py < y1) & (px > x0) & (px < x1)] = ib
        if gx == 4:
            w = signs.word_cells(word); left = int(round(cx / 4 - w.shape[1] / 2)); top = np.ceil(((ty0 + ty1) / 2 - 2.5 * max(gy, (ty1 - ty0) / 5)) / gy) * gy
            r = np.floor((py - top) / max(gy, (ty1 - ty0) / 5)).astype(int); c = X - left
            ok = (r >= 0) & (r < 5) & (c >= 0) & (c < w.shape[1])
            q[ok & w[r.clip(0, 4), c.clip(0, w.shape[1] - 1)]] = ii
        else: q[(py > ty0 + 2) & (py < ty1 - 2) & (px > tx0) & (px < tx1)] = im
    return paint
SHAPES = ((20,10),(40,35),(60,40),(80,70))
def groups(m, lv): return 1 << lv if m == 0 else 1 << (max(lv, 1) - 1)   # columns (of the 20/m bank or the mip) in one pixel
def level_width(w, m, lv):
    W = 2 * w if m == 0 else w >> m
    n = max(2, -(-W // groups(m, lv))); n += n & 1; return n if lv == 1 else n // 2   # level 1: a pair at every pixel
blob = bytearray(); meta = []; preview = []
for tile, t in enumerate(tiles):
    shop = NS <= tile < NS + NG
    if shop:                                              # the sign as drawn for close up, in every version
        half = lambda a: a.reshape(a.shape[0] // 2, 2, a.shape[1] // 2, 2, -1).mean((1, 3))
        part = half(sign_masks2[tile-NS].astype(np.float32)); t = t * (1 - part) + half(close_tiles[tile]) * part
    fine_of = {}
    ms = mips(t)
    lights = []
    for img in ms:
        h, w = img.shape[:2]
        if tile in (0, 2, 4, 7):
            y, x = np.mgrid[:h, :w]
            pane = x < w//2 if tile in (0, 7) else x >= w//2
            # Leave the sash and blinds visible across lit panes.
            lit = glass_mask(STOREY[tile], w, h) & pane & (y < h*.63)
            if w >= 20:
                lit &= (x != (w*11//40 if tile in (0,7) else w*29//40)) & (y != h*3//7)
            lights.append(lit)
        elif tile >= NS + NG + NC:
            # Keep the mullions in the scan. Only illuminate cool,
            # mid-tone glass in a few irregular groups of offices.
            y, x = np.mgrid[:h, :w]
            r, g, b = img.transpose(2,0,1)
            rooms = ((x*8//w)*13 + (y*4//h)*7 + tile*3) % 11
            lights.append((rooms < 4) & (b > r*1.04) & (g > .22) & (g < .64))
        else:
            lights.append(None)
    offs = []
    for l in (0, 1):
        for fg in range(4):
            for m, img in enumerate(ms):
                # A fogged wall starts beyond the base mip. Fog 2 and
                # above start beyond mip 1 as well. See tex_interpolate
                # for the grazing-angle correction at block ends.
                if (fg and m == 0) or (fg >= 2 and m == 1):
                    offs.append(0)
                    continue
                q = quant(variant(img, l, fg), amp=0)
                if lights[m] is not None:
                    q[lights[m]] = 73 + 2*fg
                if fg == 0 and m == 0:
                    hi = close_tiles[tile]
                    h,w = q.shape
                    avg = hi.reshape(h,2,w,2,3).mean((1,3))
                    def twice(a): return a.repeat(2,0).repeat(2,1)
                    sharp = soften(twice(img) + (1.12 - .12*SOFT)*(hi-twice(avg)))
                    if NS <= tile < NS+NG:
                        sharp[sign_masks2[tile-NS]] = soften(hi, .5)[sign_masks2[tile-NS]]   # the 2x sign as drawn
                    fine = quant(variant(np.clip(sharp,0,1),l,0),amp=0)
                    keep = (q == 73) | (q >= SIGN_BASE)
                    if NS <= tile < NS+NG:
                        # signs come from the 20 texel/m drawing; neon colours by the same rule as above
                        keep = q == 73
                        sign2 = sign_masks2[tile-NS]
                        r, g, b = hi.transpose(2,0,1)
                        fine[sign2 & (r > .58) & (g < .55*r)] = SIGN_BASE
                        fine[sign2 & (r > .80) & (g > .65)] = SIGN_BASE+1
                        fine[sign2 & (b > .62) & (b > 1.38*r)] = SIGN_BASE+2
                    fine[twice(keep)] = twice(q)[twice(keep)]
                    fine_of[l] = fine
                    if shop and GSIGN[tile-NS] in signs.BOARDS: sign_of(tile, fine, l, 0, 0, 0)(fine)
                    lit_rgb = variant(np.clip(sharp,0,1),l,0)
                    fspec = np.where((fine == 73) | (fine >= SIGN_BASE), fine, -1)
                    offs.append(len(blob))
                    flat = fine.reshape(2*h,w,2).transpose(1,0,2).astype(np.uint8)
                    blob += np.pad(flat, ((0,0),(0,2*TEX_PAD),(0,0)), mode='edge').tobytes()
                    for lv in (1, 2, 3):
                        c_, n_ = pair_columns(lit_rgb, fspec, groups(0, lv), 2*TEX_PAD, lv == 1, sign_of(tile, fine_of[l], l, 0, 0, lv))
                        assert n_ == level_width(w, 0, lv); blob += c_
                if l and fg == 0 and m == 0:
                    preview.append(q)
                if m == 0: continue
                assert q.shape[0] == t.shape[0] >> m and q.shape[1] == t.shape[1] >> m
                offs.append(len(blob))
                special = (q >= SIGN_BASE) | ((q >= 73) & (q <= 79) & (q % 2 == 1))
                rgb, sp = variant(img, l, fg), np.where(special, q, -1)
                for lv in (1, 2, 3):
                    c_, n_ = pair_columns(rgb, sp, groups(m, lv), TEX_PAD, lv == 1, sign_of(tile, fine_of[l], l, fg, m, lv))
                    assert n_ == level_width(t.shape[1], m, lv); blob += c_
    meta.append((t.shape[1], t.shape[0], offs))
assert len(blob) % 2 == 0
assert set(blob).isdisjoint(SKY + STARS)
L = ['/* generated by tools/make_photo_textures.py from CC0 photo textures (art/cc0) and original details */',
     '#include "textures.h"', '']
assert all((w,h) in SHAPES for w,h,_ in meta)
# where column x (10 texels/m) of a tile starts, in pairs: [shape][mip * 4 + horizontal level][x]
L.append('const unsigned short tex_cols[4][16][128] = {')
for w, h in SHAPES:
    L.append(' {')
    for m in range(4):
        for lv in range(4):
            stride = 2*(h + TEX_PAD) if m == 0 else (h >> m) + TEX_PAD
            base = sum(level_width(w, m, k) for k in range(0 if m == 0 else 1, lv))
            n = level_width(w, m, max(lv, 1) if m else lv)          # the mips have no level 0
            L.append('  {' + ','.join(str((base + min(x >> (m + (0, 0, 2, 3)[lv]), n - 1)) * stride) for x in range(128)) + '},')
    L.append(' },')
L.append('};')
L.append('const TexTile tex_tiles[%d] = {' % len(meta))
for w, h, offs in meta: L.append('  {%d,%d,%d,{%s}},' % (w, h, -(-(1 << 20) // w), ','.join(map(str, offs))))
L.append('};')
def rgb15(c): r, g, b = (np.clip(c, 0, 1) * 31).round().astype(int); return r | (g << 5) | (b << 10)
L.append('const unsigned short tex_palette[%d] = { %s };' % (TEX_NCOL, ','.join(str(rgb15(c)) for c in np.vstack((free_rgb, NEON)))))
L.append('const TexStyle tex_styles[%d] = {' % len(STYLES))
TW = NS + NG + NC                                                   # first tower tile
for si, (st, gr, co) in enumerate(STYLES):
    if si == 2: st = (TW, TW + 1, TW + 2, TW + 3)
    sl = list(st) + [st[0]] * (4 - len(st)); gl = (list(gr) * 8)[:8]
    L.append('  {%d,%d,{%s},{%s},%d},' % (len(st), len(gr), ','.join(str(i) for i in sl[:4]), ','.join(str(NS + i) for i in gl), NS + NG + co))
L.append('};')
open(OUT_C, 'w').write('\n'.join(L) + '\n')
open(sys.argv[2].replace('.c', '_data.bin') if False else os.path.join(os.path.dirname(OUT_C), '../build/textures.bin'), 'wb').write(blob)
open(OUT_H, 'w').write('''#ifndef TEXTURES_H
#define TEXTURES_H
/* per-pixel facade textures: column-major bytes (palette indices) in tex_pixels (build/textures.bin);
   every texel is a pair, the two pixels of a wall column. off[(light*4 + fog)*4 + mip]; mip 0 (fog 0 only) is the
   20 texel/m close bank. In each, the columns of horizontal levels 0..3 (1..3 for mips 1..3) follow each other
   (tex_cols gives the start). Each column is followed by TEX_PAD (close bank: twice that) copies of its last texel */
typedef struct { unsigned char w, h; unsigned short rw; unsigned int off[32]; } TexTile;  /* texels; rw = ceil(2^20 / w) */
typedef struct { unsigned char ns, ng, st[4], gr[8], co; } TexStyle;
extern const TexTile tex_tiles[%d];
extern const unsigned short tex_palette[];
extern const TexStyle tex_styles[%d];
extern const unsigned char tex_pixels[];
extern const unsigned short tex_cols[4][16][128];
#define TEX_PAD %d           /* padding copies of each column's last texel */
#define TEX_PAL_BASE %d
#define TEX_NCOL %d
#define TEX_SIGN_BASE %d
#define TEX_TPM %d          /* texels per metre */
#define TEX_BYTES %d
#endif
''' % (len(meta), len(STYLES), TEX_PAD, TEX_PAL_BASE, TEX_NCOL, SIGN_BASE, TEX, len(blob)))
# preview: lit side, no fog, quantised
pal_full = np.zeros((256, 3)); pal_full[pal_idx] = pal_rgb
def pad(img, h, w):
    o = np.full((h, w, 3), 0.12); o[:img.shape[0], :img.shape[1]] = img; return o
pal_full[SIGN_BASE:SIGN_BASE+len(NEON)] = NEON
for fg in range(4):
    pal_full[73 + 2*fg] = fixed[73 + 2*fg]/255
qs = [pal_full[q] for q in preview]
row1 = np.concatenate([pad(q, 72, q.shape[1] + 2) for q in qs[:NS] + qs[NS + NG + NC:]], 1)
row2 = np.concatenate([pad(q, 72, q.shape[1] + 2) for q in qs[NS:NS + NG]], 1)
Wm = max(row1.shape[1], row2.shape[1])
img = np.concatenate([pad(row1, 72, Wm), pad(row2, 72, Wm)], 0)
Image.fromarray((img * 255).astype(np.uint8)).resize((img.shape[1] * 3, img.shape[0] * 3), Image.NEAREST).save(PREVIEW)
print('tiles', len(tiles), 'bytes', len(blob))
