# Shop interiors: one pre-rendered room per shop type (gun shop, 24/7 store, pawn shop, car showroom),
# a counter layer drawn in front of the clerk, and the clerk in two poses (serving, hands up).
# Rooms are ray-cast boxes with simple lighting, then mapped onto the game's palette like the logo.
#   python3 tools/make_interiors.py src/assets.c src/interiors.c [preview.png]
import sys, os, re, math, random, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image

f32 = np.float32
csrc = open(sys.argv[1]).read()
pal15 = [int(v) for v in re.search(r'spr_palette\[\d+\] = \{\s*(.*?)\};', csrc, re.S).group(1).replace('\n', '').split(',') if v.strip()]
cols = [(i + 104, c) for i, c in enumerate(pal15) if i + 104 < 252]
cols += [(252, 0x10DF), (253, 0x03FF), (254, 0x7FFF), (255, 0x0000)]
P = np.array([((c & 31) / 31, ((c >> 5) & 31) / 31, ((c >> 10) & 31) / 31) for _, c in cols], f32)
IDX = np.array([i for i, _ in cols], np.uint8)
def lab(c): return np.sqrt(np.clip(c, 0, 1)) * np.array((1.0, 1.3, 0.8), f32)
PL = lab(P)
BAY = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) + 0.5) / 16 - 0.5

def to_idx(rgb, mask):
    h, w, _ = rgb.shape
    out = np.zeros((h, w), np.uint8)
    yy, xx = np.mgrid[0:h, 0:w]
    rgbd = np.clip(rgb + BAY[yy & 3, xx & 3][..., None] * 0.07, 0, 1)
    L = lab(rgbd[mask])
    best = np.empty(len(L), np.int64)
    for k in range(0, len(L), 20000):
        best[k:k + 20000] = ((L[k:k + 20000, None, :] - PL[None]) ** 2).sum(-1).argmin(1)
    out[mask] = IDX[best]
    return out

# ------------------------------------------------------------------ ray-cast room
W, H, SS = 240, 160, 2
CAM = np.array((0.0, -0.9, 1.66), f32)
TILT = math.radians(4)
FOCAL = 0.78 * W
HZ = 0.36                            # horizon row as a fraction of the height                     # pixels (logical 240-wide screen)
CLERK_Y = 4.75                       # depth of the clerk's feet
CLERK_X = {'gun': 0.0, 'store': 0.3, 'pawn': -0.3, 'cars': 2.0, 'bowl': 0.0, 'pool': 1.6, 'club': 2.2, 'golf': 0.4, 'safe': 0.3, 'mod': 1.7, 'clothes': -0.2}

def rays():
    j, i = np.mgrid[0:H * SS, 0:W * SS].astype(f32)
    u = (i + 0.5) / SS - W / 2; v = H * HZ - (j + 0.5) / SS
    d = np.stack([u, np.full_like(u, FOCAL), v], -1)
    ct, st = math.cos(TILT), math.sin(TILT)
    y = d[..., 1] * ct - d[..., 2] * st; z = d[..., 1] * st + d[..., 2] * ct
    d = np.stack([d[..., 0], y, z], -1)
    return d / np.linalg.norm(d, axis=-1, keepdims=True)

def project(p):
    """world point -> screen (x, y) on the 240x160 image"""
    q = np.array(p, f32) - CAM
    ct, st = math.cos(TILT), math.sin(TILT)
    y = q[1] * ct + q[2] * st; z = -q[1] * st + q[2] * ct
    return W / 2 + q[0] * FOCAL / y, H * HZ - z * FOCAL / y, FOCAL / y

class Room:
    def __init__(self, seed):
        self.boxes = []; self.rng = random.Random(seed)
    def box(self, lo, hi, col, tex='plain', fg=False):
        self.boxes.append((np.array(lo, f32), np.array(hi, f32), np.array(col, f32), tex, fg))

def shade_tex(tex, col, p, n):
    x, y, z = p[:, 0], p[:, 1], p[:, 2]
    c = np.tile(col, (len(p), 1))
    if tex == 'checker':
        k = ((np.floor(x / 0.5) + np.floor(y / 0.5)) % 2)[:, None]
        c = c * (0.82 + 0.25 * k)
    elif tex == 'tile':
        g = (np.abs((x / 0.6) % 1 - 0.5) > 0.47) | (np.abs((y / 0.6) % 1 - 0.5) > 0.47)
        c = c * np.where(g, 0.75, 1.0)[:, None]
    elif tex == 'brick':
        row = np.floor(z / 0.09); off = (row % 2) * 0.12
        a = np.where(np.abs(n[:, 1]) > 0.5, x, y)
        mort = ((z / 0.09) % 1 < 0.14) | (((a + off) / 0.24) % 1 < 0.07)
        var = 0.9 + 0.2 * ((np.sin(row * 12.9 + np.floor((a + off) / 0.24) * 7.1) * 43758.5) % 1)[:, None]
        c = np.where(mort[:, None], np.array((0.62, 0.60, 0.56), f32), c * var)
    elif tex == 'peg':
        a = np.where(np.abs(n[:, 1]) > 0.5, x, y)
        hole = (((a / 0.05) % 1 - 0.5) ** 2 + ((z / 0.05) % 1 - 0.5) ** 2) < 0.04
        c = c * np.where(hole, 0.45, 1.0)[:, None]
    elif tex == 'wood':
        a = np.where(np.abs(n[:, 2]) > 0.5, x, np.where(np.abs(n[:, 1]) > 0.5, x, y))
        c = c * (0.88 + 0.12 * np.sin(a * 37 + np.sin(z * 9 + y * 5) * 2))[:, None]
    elif tex == 'boards':                                    # bowling lane: 39 narrow maple boards, glossy
        b = np.floor((x + 5) / 0.0273)
        c = c * (0.90 + 0.10 * ((np.sin(b * 12.9898) * 43758.5) % 1))[:, None]
        c = c * np.where(((x + 5) / 0.0273) % 1 < 0.06, 0.85, 1.0)[:, None]
    elif tex == 'window':
        t = np.clip((z - 0.3) / 2.4, 0, 1)[:, None]
        c = np.array((0.80, 0.88, 0.96), f32) * (1 - t) + np.array((0.48, 0.66, 0.90), f32) * t
        frame = ((y / 1.6) % 1 < 0.03) | (z < 0.32) | (z > 2.68)
        c = np.where(frame[:, None], np.array((0.20, 0.21, 0.23), f32), c)
    return c

def render_room(room, extra=None):
    d = rays().reshape(-1, 3)
    n_r = len(d)
    tbest = np.full(n_r, 1e9, f32); ib = np.full(n_r, -1, np.int32); nb = np.zeros((n_r, 3), f32)
    inv = 1.0 / np.where(np.abs(d) < 1e-6, 1e-6, d)
    for k, (lo, hi, col, tex, fg) in enumerate(room.boxes):
        if tex == 'glass': continue
        t0 = (lo - CAM) * inv; t1 = (hi - CAM) * inv
        tmin = np.minimum(t0, t1); tmax = np.maximum(t0, t1)
        tn = tmin.max(1); tf = tmax.min(1)
        ok = (tf >= np.maximum(tn, 1e-3)) & (tn > 1e-3) & (tn < tbest)
        if not ok.any(): continue
        tbest[ok] = tn[ok]; ib[ok] = k
        ax = tmin[ok].argmax(1); m = ok.sum()
        nn = np.zeros((m, 3), f32)
        nn[np.arange(m), ax] = -np.sign(d[ok][np.arange(m), ax])
        nb[ok] = nn
    p = CAM + d * tbest[:, None]
    rgb = np.zeros((n_r, 3), f32); fgm = np.zeros(n_r, bool)
    L1 = np.array((0.25, -0.35, 0.90), f32); L1 /= np.linalg.norm(L1)
    for k, (lo, hi, col, tex, fg) in enumerate(room.boxes):
        sel = ib == k
        if not sel.any(): continue
        c = shade_tex(tex, col, p[sel], nb[sel])
        if tex in ('emit', 'window', 'screen'):
            rgb[sel] = c; fgm[sel] = fg; continue
        nn = nb[sel]
        lam = 0.50 + 0.42 * np.clip(nn @ L1, 0, 1) + 0.10 * (nn[:, 1] < -0.5)
        # soft darkening toward the floor and corners, and with distance
        q = p[sel]
        ao = 0.80 + 0.20 * np.clip(q[:, 2] / 1.2, 0, 1)
        corner = np.minimum(np.minimum(q[:, 0] + 3.2, 3.2 - q[:, 0]), 7.2 - q[:, 1])
        ao *= 0.86 + 0.14 * np.clip(corner / 0.6, 0, 1)
        fog = np.clip((tbest[sel] - 3.0) / 14, 0, 0.25)[:, None]
        if tex == 'gloss':
            refl = np.clip(1 - np.abs(q[:, 0]) / 3.2, 0, 1) * 0.18
            lam = lam + refl
        rgb[sel] = c * (lam * ao)[:, None] * (1 - fog) + fog * np.array((0.55, 0.55, 0.56), f32)
        fgm[sel] = fg
    for k, (lo, hi, col, tex, fg) in enumerate(room.boxes):     # glass: see-through, tinted, a little shine
        if tex != 'glass': continue
        t0 = (lo - CAM) * inv; t1 = (hi - CAM) * inv
        tn = np.minimum(t0, t1).max(1); tf = np.maximum(t0, t1).min(1)
        ok = (tf >= np.maximum(tn, 1e-3)) & (tn < tbest)
        q = CAM + d[ok] * tn[ok, None]
        shine = 0.10 + 0.10 * (((q[:, 0] * 0.8 + q[:, 2] * 1.6) % 1.0) < 0.18)
        rgb[ok] = rgb[ok] * 0.62 + col * 0.26 + shine[:, None]
        fgm[ok] |= fg
    rgb = rgb.reshape(H * SS, W * SS, 3).reshape(H, SS, W, SS, 3).mean((1, 3))
    fgm = fgm.reshape(H * SS, W * SS).reshape(H, SS, W, SS).mean((1, 3)) >= 0.5
    return np.clip(rgb, 0, 1), fgm

# ------------------------------------------------------------------ the rooms
def shell(r, wall, floor, ftex='tile', wtex='plain', ceil=(0.86, 0.86, 0.84)):
    r.box((-3.4, -1, -0.2), (3.4, 7.4, 0.0), floor, ftex)              # floor
    r.box((-3.4, -1, 3.0), (3.4, 7.4, 3.2), ceil)                       # ceiling
    r.box((-3.4, -1, 0), (-3.2, 7.4, 3), wall, wtex)                    # left wall
    r.box((3.2, -1, 0), (3.4, 7.4, 3), wall, wtex)                      # right wall
    r.box((-3.4, 7.2, 0), (3.4, 7.4, 3), wall, wtex)                    # back wall
    for y in (1.5, 4.0, 6.3):                                           # ceiling light panels
        r.box((-0.9, y - 0.25, 2.97), (0.9, y + 0.25, 3.0), (1.0, 1.0, 0.94), 'emit')
    r.box((-3.2, -1, 0), (-3.15, 7.2, 0.12), (0.18, 0.18, 0.19))        # skirting
    r.box((3.15, -1, 0), (3.2, 7.2, 0.12), (0.18, 0.18, 0.19))
    r.box((-3.2, 7.15, 0), (3.2, 7.2, 0.12), (0.18, 0.18, 0.19))

def counter(r, top=(0.30, 0.20, 0.14), front=(0.42, 0.28, 0.18), glass=False, x0=-2.3, x1=2.3, ftex='wood'):
    y0, y1 = 3.75, 4.35
    if glass:
        r.box((x0, y0, 0), (x1, y1, 0.35), front, 'wood', True)
        r.box((x0, y0, 0.35), (x1, y1, 0.98), (0.70, 0.80, 0.84), 'glass', True)
        r.box((x0, y0, 0.35), (x0 + 0.04, y1, 0.98), front, 'plain', True); r.box((x1 - 0.04, y0, 0.35), (x1, y1, 0.98), front, 'plain', True)
        r.box((x0 + 0.1, y0 + 0.1, 0.36), (x1 - 0.1, y1 - 0.1, 0.38), (0.55, 0.12, 0.12), 'plain', True)   # velvet
    else:
        r.box((x0, y0, 0), (x1, y1, 0.98), front, ftex, True)
    r.box((x0 - 0.05, y0 - 0.08, 0.98), (x1 + 0.05, y1, 1.05), top, 'wood', True)
    r.box((1.2, 3.95, 1.05), (1.65, 4.3, 1.28), (0.16, 0.16, 0.17), 'plain', True)   # cash register
    r.box((1.25, 3.9, 1.28), (1.6, 4.0, 1.36), (0.25, 0.55, 0.30), 'emit', True)

def shelf_unit(r, x0, x1, y0, y1, zs, back, depth_axis='y', palette=None, col=(0.72, 0.72, 0.74), tex='plain'):
    """open shelving: a back panel, two end posts, boards and goods. depth_axis 'y': runs along x, back at y1;
    'x': runs along y with its back at x0 (left wall) or x1 (right wall) as given by back ('-' or '+')"""
    top = zs[-1] + 0.45
    if depth_axis == 'y':
        r.box((x0, y1 - 0.04, 0), (x1, y1, top), col, tex)
        r.box((x0, y0, 0), (x0 + 0.04, y1, top), col, tex); r.box((x1 - 0.04, y0, 0), (x1, y1, top), col, tex)
        products(r, x0 + 0.04, x1 - 0.04, y0, y1 - 0.04, zs, 'y', palette)
    else:
        if back == '-': r.box((x0, y0, 0), (x0 + 0.04, y1, top), col, tex); a0, a1 = x0 + 0.04, x1
        else: r.box((x1 - 0.04, y0, 0), (x1, y1, top), col, tex); a0, a1 = x0, x1 - 0.04
        r.box((x0, y0, 0), (x1, y0 + 0.04, top), col, tex); r.box((x0, y1 - 0.04, 0), (x1, y1, top), col, tex)
        products(r, a0, a1, y0 + 0.04, y1 - 0.04, zs, 'x', palette)
    r.box((x0, y0, top - 0.03), (x1, y1, top), col, tex)

def products(r, x0, x1, y0, y1, zs, depth_axis='y', palette=None):
    pal = palette or [(0.80, 0.15, 0.12), (0.95, 0.75, 0.10), (0.15, 0.40, 0.75), (0.20, 0.60, 0.25),
                      (0.90, 0.90, 0.88), (0.85, 0.45, 0.10), (0.55, 0.20, 0.55), (0.10, 0.65, 0.70)]
    for z in zs:
        r.box((x0, y0, z - 0.03), (x1, y1, z), (0.70, 0.70, 0.72))               # shelf board
        a = x0 if depth_axis == 'y' else y0
        end = x1 if depth_axis == 'y' else y1
        while a < end - 0.08:
            w = r.rng.uniform(0.08, 0.22); h = r.rng.uniform(0.12, 0.30)
            c = r.rng.choice(pal); g = r.rng.uniform(0.8, 1.1)
            col = tuple(min(1, v * g) for v in c)
            dd = r.rng.uniform(0.05, 0.12)
            if depth_axis == 'y': r.box((a, y1 - 0.02 - (y1 - y0) * 0.8, z), (min(a + w, end), y1 - 0.02, z + h), col)
            else: r.box((x0 + 0.02, a, z), (x1 - 0.02, min(a + w, end), z + h), col)
            a += w + r.rng.uniform(0.0, 0.03)

def gun_shape(r, x, z, length, col=(0.08, 0.08, 0.09), y=7.03, long=True):
    r.box((x, y, z), (x + length, y + 0.06, z + 0.07), col)                             # barrel + body
    if long: r.box((x + length * 0.62, y, z - 0.10), (x + length, y + 0.06, z + 0.04), (0.40, 0.24, 0.12), 'wood')   # stock
    r.box((x + length * 0.45, y, z - 0.13), (x + length * 0.52, y + 0.06, z), col)      # grip

def gun_room():
    r = Room(1)
    shell(r, (0.52, 0.30, 0.22), (0.40, 0.40, 0.42), 'tile', 'brick')
    r.box((-2.9, 7.1, 0.9), (2.9, 7.15, 2.6), (0.78, 0.66, 0.46), 'peg')              # pegboard
    for k in range(6):
        gun_shape(r, -2.7 + (k % 3) * 1.85, 2.35 - (k // 3) * 0.55, 1.15 if k < 3 else 0.95)
    for k in range(5):
        gun_shape(r, -2.6 + k * 1.1, 1.18, 0.38, long=False)
    counter(r, glass=True)
    for k in range(5):                                                                  # handguns in the case
        r.box((-2.0 + k * 0.85, 3.95, 0.39), (-1.6 + k * 0.85, 4.15, 0.43), (0.10, 0.10, 0.11), 'plain', True)
    shelf_unit(r, -3.2, -2.6, 0.6, 3.2, (0.4, 0.85, 1.3, 1.75), '-', 'x',
               [(0.75, 0.62, 0.20), (0.30, 0.40, 0.25), (0.70, 0.15, 0.10), (0.20, 0.22, 0.25)], (0.30, 0.22, 0.16), 'wood')
    r.box((3.1, 1.2, 1.0), (3.15, 2.4, 2.2), (0.92, 0.90, 0.85))                      # target poster
    for rad, cc in ((0.45, (0.10, 0.10, 0.10)), (0.32, (0.92, 0.90, 0.85)), (0.18, (0.75, 0.10, 0.10))):
        r.box((3.08, 1.8 - rad, 1.6 - rad), (3.1, 1.8 + rad, 1.6 + rad), cc)
    r.box((2.5, 0.6, 0), (3.15, 3.0, 1.0), (0.24, 0.25, 0.22))                        # crates
    r.box((2.6, 1.0, 1.0), (3.1, 2.0, 1.45), (0.36, 0.38, 0.30))
    return r

def store_room():
    r = Room(2)
    shell(r, (0.85, 0.84, 0.78), (0.82, 0.82, 0.80), 'checker')
    r.box((-3.2, 7.1, 2.3), (3.2, 7.15, 2.7), (0.10, 0.45, 0.25))                     # sign band
    shelf_unit(r, -3.0, 3.0, 6.75, 7.15, (0.3, 0.75, 1.2, 1.65), None)                  # back shelves
    shelf_unit(r, -3.2, -2.65, 0.3, 3.3, (0.3, 0.75, 1.2), '-', 'x')                 # wall shelves, left
    r.box((3.15, 0.3, 0), (3.2, 3.3, 2.2), (0.85, 0.92, 0.98), 'emit')                # fridges, right
    shelf_unit(r, 2.7, 3.15, 0.3, 3.3, (0.3, 0.72, 1.14, 1.56), '+', 'x',
               [(0.85, 0.10, 0.10), (0.10, 0.30, 0.80), (0.95, 0.85, 0.20), (0.20, 0.70, 0.30)], (0.6, 0.6, 0.62))
    r.box((2.68, 0.3, 0), (2.72, 3.3, 2.2), (0.80, 0.90, 0.96), 'glass')
    counter(r, top=(0.80, 0.80, 0.80), front=(0.22, 0.45, 0.30), ftex='plain')
    r.box((-2.2, 3.85, 1.05), (-1.2, 4.25, 1.5), (0.82, 0.80, 0.70))                  # lottery / snack rack
    products(r, -2.15, -1.25, 3.9, 4.2, (1.1, 1.3), palette=[(0.9, 0.2, 0.1), (0.9, 0.8, 0.1), (0.2, 0.3, 0.8)])
    return r

def pawn_room():
    r = Room(3)
    shell(r, (0.46, 0.40, 0.30), (0.35, 0.24, 0.16), 'wood', 'plain')
    for k in range(5):                                                                # guitars on the back wall
        x = -2.6 + k * 1.15; c = [(0.70, 0.30, 0.10), (0.15, 0.15, 0.16), (0.80, 0.10, 0.12), (0.85, 0.65, 0.30), (0.20, 0.30, 0.65)][k]
        r.box((x, 7.05, 1.3), (x + 0.40, 7.15, 1.75), c)
        r.box((x + 0.06, 7.05, 1.75), (x + 0.34, 7.15, 2.0), c)
        r.box((x + 0.17, 7.07, 2.0), (x + 0.23, 7.15, 2.65), (0.30, 0.20, 0.12))
    r.box((-3.2, 0.6, 0), (-3.15, 3.6, 2.4), (0.30, 0.22, 0.16), 'wood')              # TV shelves
    for z in (0.1, 1.15):
        r.box((-3.15, 0.6, z - 0.05), (-2.4, 3.6, z), (0.30, 0.22, 0.16), 'wood')
    for k in range(6):
        y = 0.8 + (k % 3) * 0.95; z = 0.1 + (k // 3) * 1.05
        r.box((-2.95, y, z), (-2.45, y + 0.8, z + 0.65), (0.12, 0.12, 0.13))
        r.box((-2.45, y + 0.08, z + 0.08), (-2.43, y + 0.72, z + 0.57), (0.30, 0.42, 0.55), 'screen')
    counter(r, glass=True, top=(0.25, 0.18, 0.12), front=(0.35, 0.24, 0.16))
    for k in range(7):                                                                # jewellery
        r.box((-2.0 + k * 0.6, 3.95, 0.39), (-1.85 + k * 0.6, 4.1, 0.44), (0.95, 0.80, 0.25), 'plain', True)
    r.box((2.4, 0.5, 0), (3.15, 1.6, 0.9), (0.55, 0.15, 0.12))                        # armchair
    r.box((2.4, 1.4, 0), (3.15, 1.6, 1.4), (0.50, 0.13, 0.10))
    r.box((2.6, 2.2, 0), (3.1, 3.2, 1.6), (0.25, 0.25, 0.27))                         # safe
    r.box((2.58, 2.6, 0.7), (2.6, 2.8, 0.9), (0.75, 0.70, 0.40))
    r.box((-1.0, 7.1, 2.75), (1.0, 7.15, 2.95), (0.85, 0.65, 0.15), 'emit')           # neon sign
    return r

def car_room():
    r = Room(4)
    shell(r, (0.88, 0.88, 0.90), (0.70, 0.71, 0.74), 'tile', 'plain', ceil=(0.92, 0.92, 0.93))
    r.boxes[0] = (r.boxes[0][0], r.boxes[0][1], np.array((0.62, 0.63, 0.66), f32), 'gloss', False)
    r.box((-3.21, 0.0, 0.0), (-3.19, 7.2, 3.0), (0.8, 0.9, 1.0), 'window')            # glass wall
    r.box((-3.2, 7.1, 2.2), (3.2, 7.15, 2.7), (0.70, 0.08, 0.08))                     # brand band
    r.box((1.0, 3.75, 0), (3.0, 4.35, 0.98), (0.20, 0.20, 0.22), 'plain', True)       # sales desk (right)
    r.box((0.95, 3.67, 0.98), (3.05, 4.35, 1.05), (0.85, 0.85, 0.86), 'plain', True)
    r.box((2.0, 3.9, 1.05), (2.5, 4.2, 1.35), (0.15, 0.15, 0.16), 'plain', True)      # monitor
    r.box((2.05, 3.89, 1.09), (2.45, 3.9, 1.31), (0.40, 0.60, 0.85), 'screen', True)
    for k in range(3):                                                                # posters
        r.box((3.15, 0.6 + k * 1.6, 1.1), (3.2, 1.8 + k * 1.6, 2.1), [(0.2, 0.3, 0.7), (0.8, 0.6, 0.1), (0.1, 0.5, 0.3)][k])
    r.box((-2.9, 3.0, 0), (-0.2, 6.4, 0.02), (0.55, 0.12, 0.10))                      # display rug
    return r

def bowl_room():
    """the bowling alley front desk: shoe cubbies behind, lanes glimpsed to the sides"""
    r = Room(5)
    shell(r, (0.22, 0.16, 0.30), (0.20, 0.14, 0.26), 'checker', 'plain', ceil=(0.12, 0.10, 0.16))
    r.boxes = [b for b in r.boxes if b[3] != 'emit']
    for x in (-2.4, -0.8, 0.8, 2.4):                                                 # neon strips
        r.box((x - 0.06, 1.0, 2.96), (x + 0.06, 6.5, 3.0), (0.95, 0.35, 0.80) if x < 0 else (0.30, 0.85, 0.95), 'emit')
    r.box((-2.9, 7.0, 0.3), (2.9, 7.15, 2.3), (0.35, 0.25, 0.18), 'wood')            # shoe cubbies
    for k in range(10):
        for z in (0.5, 0.9, 1.3, 1.7):
            c = [(0.75, 0.15, 0.12), (0.15, 0.35, 0.70), (0.85, 0.80, 0.70), (0.20, 0.55, 0.30)][(k + int(z * 10)) % 4]
            r.box((-2.7 + k * 0.55, 6.95, z), (-2.35 + k * 0.55, 7.0, z + 0.22), c)
    r.box((-2.0, 7.1, 2.45), (2.0, 7.15, 2.85), (1.0, 0.85, 0.25), 'emit')           # sign
    counter(r, top=(0.85, 0.25, 0.20), front=(0.25, 0.20, 0.35), ftex='plain')
    for x in (-3.15, 2.55):                                                           # ball racks with balls
        r.box((x, 1.0, 0), (x + 0.6, 3.2, 0.7), (0.30, 0.30, 0.32))
        for k in range(8):
            c = [(0.10, 0.20, 0.70), (0.70, 0.10, 0.15), (0.10, 0.55, 0.30), (0.45, 0.10, 0.55)][k % 4]
            r.box((x + 0.12, 1.1 + k * 0.26, 0.7), (x + 0.36, 1.32 + k * 0.26, 0.94), c)
    return r

def pool_room():
    """the pool hall: a table under a hanging lamp, the bar at the back"""
    r = Room(6)
    shell(r, (0.30, 0.22, 0.16), (0.28, 0.18, 0.12), 'wood', 'brick', ceil=(0.15, 0.13, 0.12))
    r.boxes = [b for b in r.boxes if b[3] != 'emit']
    r.box((-1.9, 2.9, 0), (0.6, 4.2, 0.72), (0.30, 0.18, 0.10), 'wood')              # table body
    r.box((-1.95, 2.85, 0.72), (0.65, 4.25, 0.80), (0.38, 0.22, 0.12), 'wood')        # rails
    r.box((-1.8, 3.0, 0.80), (0.5, 4.1, 0.81), (0.10, 0.45, 0.22))                    # felt
    for (x, y, c) in ((-1.2, 2.1, (0.9, 0.85, 0.2)), (-0.9, 2.3, (0.8, 0.1, 0.1)), (-1.0, 2.0, (0.1, 0.2, 0.7)),
                      (-0.6, 2.2, (0.05, 0.05, 0.05)), (0.0, 2.4, (0.95, 0.95, 0.9))):
        r.box((x - 0.03, y + 1.27, 0.81), (x + 0.03, y + 1.33, 0.87), c)
    r.box((-1.2, 3.2, 2.2), (-0.1, 3.9, 2.4), (0.10, 0.30, 0.15))                     # lamp shade
    r.box((-1.1, 3.3, 2.18), (-0.2, 3.8, 2.2), (1.0, 0.95, 0.75), 'emit')
    r.box((-0.7, 3.5, 2.4), (-0.6, 3.6, 3.0), (0.1, 0.1, 0.1))
    counter(r, top=(0.30, 0.18, 0.10), front=(0.22, 0.14, 0.09), x0=0.6, x1=3.0)      # the bar, right
    shelf_unit(r, 0.8, 3.1, 6.8, 7.15, (1.0, 1.4, 1.8), None, palette=[(0.55, 0.30, 0.10), (0.2, 0.45, 0.2), (0.75, 0.70, 0.55), (0.35, 0.10, 0.10)],
               col=(0.25, 0.16, 0.10), tex='wood')
    r.box((-3.1, 2.0, 0.9), (-3.15, 4.0, 2.0), (0.10, 0.10, 0.10))                    # cue rack
    for k in range(6): r.box((-3.1, 2.2 + k * 0.3, 0.95), (-3.05, 2.25 + k * 0.3, 1.95), (0.70, 0.50, 0.25))
    r.box((-1.0, 7.12, 2.2), (0.6, 7.15, 2.7), (0.95, 0.30, 0.25), 'emit')            # neon
    return r

STAGE_Y0, STAGE_Y1, STAGE_Z = 4.9, 6.9, 0.42      # the club stage (depth range, height)
POLES = (-1.15, 0.95)                               # x of the two dance poles (at y = 5.9)
def club_room():
    """the strip club: a lit stage with two poles at the back, the bar on the right, lounge tables in front"""
    r = Room(7)
    shell(r, (0.16, 0.06, 0.18), (0.10, 0.06, 0.12), 'checker', 'plain', ceil=(0.06, 0.04, 0.07))
    r.boxes = [b for b in r.boxes if b[3] != 'emit']
    for x in (-3.15, 3.13):                                                          # neon strips along the side walls
        r.box((x, -0.5, 2.55), (x + 0.04, 7.2, 2.63), (1.0, 0.25, 0.75), 'emit')
        r.box((x, -0.5, 0.55), (x + 0.04, 7.2, 0.6), (0.30, 0.75, 1.0), 'emit')
    r.box((-2.6, STAGE_Y0, 0), (2.4, STAGE_Y1, STAGE_Z), (0.20, 0.08, 0.22), 'gloss')   # stage
    r.box((-2.6, STAGE_Y0 - 0.04, STAGE_Z - 0.06), (2.4, STAGE_Y0, STAGE_Z), (1.0, 0.55, 0.85), 'emit')   # lit stage edge
    r.box((-2.2, STAGE_Y0 + 0.2, STAGE_Z), (2.0, STAGE_Y1 - 0.1, STAGE_Z + 0.005), (0.62, 0.30, 0.55), 'gloss')   # spotlit floor
    for x in POLES:                                                                  # chrome poles
        r.box((x - 0.035, 5.865, STAGE_Z), (x + 0.035, 5.935, 3.0), (0.92, 0.92, 0.96), 'gloss')
    r.box((-2.8, 7.15, 0.4), (2.6, 7.2, 2.9), (0.30, 0.05, 0.25))                    # stage curtain
    for k in range(14):
        r.box((-2.8 + k * 0.385, 7.1, 0.4), (-2.62 + k * 0.385, 7.15, 2.9), (0.40, 0.07, 0.32))
    r.box((-1.4, 7.08, 2.35), (1.2, 7.1, 2.75), (1.0, 0.30, 0.80), 'emit')           # neon sign
    r.box((-1.25, 7.07, 2.42), (1.05, 7.08, 2.68), (1.0, 0.85, 0.95), 'emit')
    counter(r, top=(0.12, 0.10, 0.14), front=(0.30, 0.08, 0.28), x0=1.25, x1=3.15, ftex='plain')   # the bar, right
    r.boxes = [b for b in r.boxes if not (b[3] == 'emit' and abs(float(b[0][1]) - 3.9) < 0.01)]    # (no till light)
    r.box((1.25, 3.70, 0.92), (3.15, 3.75, 0.96), (0.30, 0.75, 1.0), 'emit', True)   # bar-front neon
    shelf_unit(r, 1.4, 3.1, 6.8, 7.15, (1.0, 1.4, 1.8), None, palette=[(0.85, 0.65, 0.20), (0.20, 0.55, 0.30), (0.75, 0.15, 0.20), (0.60, 0.60, 0.70)],
               col=(0.10, 0.08, 0.12), tex='plain')
    for (x, y) in ((-2.3, 1.6), (-0.6, 1.2), (-1.6, 3.0)):                           # lounge tables with candles
        r.box((x - 0.35, y - 0.35, 0.68), (x + 0.35, y + 0.35, 0.72), (0.08, 0.06, 0.08), 'gloss')
        r.box((x - 0.05, y - 0.05, 0.0), (x + 0.05, y + 0.05, 0.68), (0.25, 0.25, 0.28))
        r.box((x - 0.03, y - 0.03, 0.72), (x + 0.03, y + 0.03, 0.80), (1.0, 0.75, 0.35), 'emit')
    return r

def booth_room():
    """a private dance booth: red velvet seating round a small floor, dim pink light"""
    r = Room(8)
    r.box((-3.4, -1, -0.2), (3.4, 7.4, 0.0), (0.14, 0.05, 0.10), 'checker')         # floor
    r.box((-3.4, -1, 3.0), (3.4, 7.4, 3.2), (0.05, 0.02, 0.05))                      # ceiling
    r.box((-3.4, 4.4, 0), (3.4, 4.6, 3), (0.32, 0.05, 0.12))                         # back wall
    for k in range(18):                                                              # quilted velvet
        r.box((-3.4 + k * 0.38, 4.35, 0.4), (-3.25 + k * 0.38, 4.4, 2.6), (0.42, 0.07, 0.16))
    r.box((-3.4, -1, 0), (-2.0, 4.4, 3), (0.32, 0.05, 0.12))                         # side walls
    r.box((2.0, -1, 0), (3.4, 4.4, 3), (0.32, 0.05, 0.12))
    r.box((-2.0, 3.7, 0), (2.0, 4.35, 0.45), (0.55, 0.08, 0.18))                     # the seat along the back
    r.box((-2.0, 4.0, 0.45), (2.0, 4.35, 1.05), (0.50, 0.07, 0.16))
    r.box((-1.95, 4.3, 2.2), (1.95, 4.35, 2.28), (1.0, 0.35, 0.75), 'emit')          # neon line
    r.box((-0.5, 1.0, 2.96), (0.5, 1.6, 3.0), (1.0, 0.55, 0.80), 'emit')             # soft overhead light
    return r

BOOTH_Y = 3.05                                      # where the private dancer stands

def golf_room():
    """the golf clubhouse pro shop: wood panelling, green carpet, racks of clubs and bags, a window on the course"""
    r = Room(9)
    shell(r, (0.50, 0.34, 0.20), (0.16, 0.36, 0.20), 'plain', 'wood', ceil=(0.90, 0.88, 0.82))
    r.box((-2.9, 7.14, 1.0), (2.9, 7.16, 2.5), (0.55, 0.78, 0.95), 'emit')              # the big window: sky
    r.box((-2.9, 7.13, 1.0), (2.9, 7.15, 1.55), (0.36, 0.62, 0.30), 'emit')             # the course beyond
    r.box((-1.2, 7.12, 1.0), (0.4, 7.14, 1.28), (0.50, 0.76, 0.38), 'emit')             # a fairway
    r.box((0.9, 7.11, 1.3), (1.6, 7.13, 1.6), (0.20, 0.42, 0.20), 'emit')               # trees
    r.box((-2.6, 7.11, 1.32), (-1.9, 7.13, 1.66), (0.18, 0.40, 0.20), 'emit')
    for x in (-2.95, -1.0, 1.0, 2.95):                                                  # window bars
        r.box((x - 0.05, 7.08, 1.0), (x + 0.05, 7.12, 2.5), (0.92, 0.90, 0.85))
    r.box((-2.95, 7.08, 0.95), (2.95, 7.12, 1.0), (0.92, 0.90, 0.85)); r.box((-2.95, 7.08, 2.5), (2.95, 7.12, 2.56), (0.92, 0.90, 0.85))
    r.box((-3.2, -1, 0.9), (-3.15, 7.2, 0.96), (0.32, 0.20, 0.10), 'wood')              # dado rails
    r.box((3.15, -1, 0.9), (3.2, 7.2, 0.96), (0.32, 0.20, 0.10), 'wood')
    for k in range(3):                                                                  # club racks on the left wall
        y0 = 0.4 + k * 1.1
        r.box((-3.15, y0, 0.0), (-2.75, y0 + 0.9, 0.55), (0.30, 0.18, 0.10), 'wood')
        for j in range(7):
            yy = y0 + 0.08 + j * 0.115; hgt = 1.05 + 0.04 * ((j * 5 + k) % 3)
            r.box((-3.0, yy, 0.55), (-2.98, yy + 0.02, hgt), (0.75, 0.75, 0.78))      # shafts
            r.box((-3.06, yy - 0.02, hgt), (-2.92, yy + 0.05, hgt + 0.08), (0.12, 0.12, 0.12) if j % 2 else (0.70, 0.70, 0.74))  # heads
    for (x, y, c) in ((2.55, 0.8, (0.70, 0.12, 0.12)), (2.65, 1.6, (0.12, 0.22, 0.55)), (2.5, 2.5, (0.90, 0.90, 0.88))):   # golf bags, right
        r.box((x - 0.2, y - 0.2, 0.0), (x + 0.2, y + 0.2, 0.95), c)
        r.box((x - 0.21, y - 0.21, 0.40), (x + 0.21, y + 0.21, 0.46), (0.15, 0.15, 0.15))
        for j in range(3): r.box((x - 0.12 + j * 0.1, y - 0.05, 0.95), (x - 0.06 + j * 0.1, y + 0.05, 1.15 + 0.05 * j), (0.18, 0.18, 0.18) if j != 1 else (0.75, 0.70, 0.40))
    counter(r, top=(0.28, 0.17, 0.09), front=(0.36, 0.22, 0.12), ftex='wood')
    r.box((-2.2, 3.9, 1.05), (-1.6, 4.25, 1.15), (0.95, 0.95, 0.95), 'plain', True)    # a box of balls on the counter
    for j in range(4): r.box((-2.15 + j * 0.14, 3.95, 1.15), (-2.05 + j * 0.14, 4.05, 1.25), (1.0, 1.0, 1.0), 'plain', True)
    r.box((-2.2, 7.1, 2.62), (-0.6, 7.12, 2.9), (0.12, 0.30, 0.16)); r.box((0.6, 7.1, 2.62), (2.2, 7.12, 2.9), (0.12, 0.30, 0.16))  # pennants
    r.box((-0.45, 7.06, 2.58), (0.45, 7.1, 2.95), (0.85, 0.70, 0.25), 'emit')            # the club crest
    return r

def safe_room():
    """a safehouse: a small flat, city windows at the back, wardrobe on the right. hud.c stands Niko in it."""
    r = Room(9)
    shell(r, (0.60, 0.50, 0.40), (0.42, 0.28, 0.17), 'wood', 'plain', ceil=(0.74, 0.71, 0.66))
    r.box((-1.5, 7.1, 0.95), (1.1, 7.15, 2.45), (0.86, 0.84, 0.78))                   # window frame, then the city at dusk
    r.box((-1.4, 7.05, 1.03), (1.0, 7.1, 2.37), (0.96, 0.62, 0.42), 'emit')
    r.box((-1.4, 7.03, 1.85), (1.0, 7.05, 2.37), (0.45, 0.52, 0.72), 'emit')
    for k, (w, h) in enumerate(((0.30, 0.62), (0.26, 0.95), (0.34, 0.5), (0.24, 1.1), (0.36, 0.74), (0.28, 0.9), (0.34, 0.56))):
        x = -1.4 + k * 0.345
        r.box((x, 7.0, 1.03), (x + w, 7.03, 1.03 + h), (0.13, 0.14, 0.22))
        for j in range(int(h / 0.2)):
            if (j * 5 + k * 3) % 4: r.box((x + 0.07 + 0.09 * ((j + k) % 2), 6.98, 1.10 + j * 0.2), (x + 0.13 + 0.09 * ((j + k) % 2), 7.0, 1.17 + j * 0.2), (1.0, 0.86, 0.45), 'emit')
    r.box((-0.24, 6.97, 1.03), (-0.16, 7.0, 2.37), (0.86, 0.84, 0.78))
    for x0, x1 in ((-1.85, -1.4), (1.0, 1.45)): r.box((x0, 6.94, 0.35), (x1, 7.0, 2.62), (0.46, 0.13, 0.12))   # curtains
    r.box((-3.15, 4.3, 0.0), (-1.75, 6.7, 0.42), (0.34, 0.21, 0.13), 'wood')          # bed
    r.box((-3.12, 4.35, 0.42), (-1.78, 6.66, 0.62), (0.88, 0.86, 0.82))
    r.box((-3.13, 4.33, 0.45), (-1.77, 5.75, 0.68), (0.18, 0.30, 0.48))
    r.box((-2.95, 6.05, 0.62), (-2.0, 6.55, 0.80), (0.95, 0.94, 0.90))
    r.box((-3.15, 6.66, 0.0), (-1.75, 6.75, 1.05), (0.34, 0.21, 0.13), 'wood')
    r.box((-3.15, 3.3, 0.0), (-2.65, 3.9, 0.55), (0.34, 0.21, 0.13), 'wood')          # night stand and lamp
    r.box((-2.94, 3.55, 0.55), (-2.86, 3.63, 0.85), (0.75, 0.62, 0.30))
    r.box((-3.06, 3.42, 0.85), (-2.74, 3.76, 1.12), (1.0, 0.88, 0.60), 'emit')
    r.box((2.35, 4.4, 0.0), (3.15, 6.9, 2.25), (0.36, 0.23, 0.14), 'wood')            # wardrobe, open, with clothes
    r.box((2.33, 4.55, 0.15), (2.36, 6.75, 2.12), (0.12, 0.09, 0.07))
    for k, c in enumerate(((0.62, 0.30, 0.12), (0.72, 0.10, 0.10), (0.15, 0.42, 0.20), (0.14, 0.20, 0.42), (0.86, 0.80, 0.64), (0.50, 0.51, 0.55), (0.10, 0.10, 0.12))):
        r.box((2.28, 4.62 + k * 0.30, 0.85), (2.33, 4.85 + k * 0.30, 1.92), c)
    r.box((-1.35, 2.7, 0.0), (1.55, 6.1, 0.02), (0.48, 0.16, 0.14))                   # rug
    r.box((-1.2, 2.85, 0.02), (1.4, 5.95, 0.03), (0.66, 0.52, 0.32))
    r.box((1.62, 6.6, 0.0), (2.25, 7.1, 0.75), (0.30, 0.19, 0.12), 'wood')            # small TV on a chest
    r.box((1.66, 6.62, 0.75), (2.2, 6.95, 1.2), (0.10, 0.10, 0.11))
    r.box((1.71, 6.6, 0.8), (2.15, 6.62, 1.15), (0.35, 0.55, 0.70), 'screen')
    r.box((-3.15, 1.5, 1.3), (-3.1, 2.9, 2.2), (0.75, 0.66, 0.42))                    # picture
    r.box((-3.1, 1.6, 1.4), (-3.08, 2.8, 2.1), (0.22, 0.38, 0.50))
    r.box((-2.2, 1.55, 0.36), (-0.9, 2.05, 0.42), (0.40, 0.26, 0.16), 'wood', True)   # coffee table
    r.box((-2.1, 1.6, 0.0), (-1.0, 2.0, 0.36), (0.30, 0.19, 0.12), 'wood', True)
    return r

def mod_room():
    """a workshop: a car on the lift, tool wall, tyres, a bench for the counter"""
    r = Room(10)
    shell(r, (0.44, 0.47, 0.50), (0.36, 0.36, 0.37), 'tile', 'brick', ceil=(0.30, 0.31, 0.33))
    r.box((-3.0, 7.1, 0.0), (-0.1, 7.15, 2.5), (0.62, 0.63, 0.62))                    # roller door
    for k in range(9): r.box((-3.0, 7.08, 0.1 + k * 0.27), (-0.1, 7.1, 0.14 + k * 0.27), (0.42, 0.43, 0.43))
    r.box((0.2, 7.1, 1.05), (3.1, 7.15, 2.45), (0.80, 0.34, 0.10), 'peg')             # tool board
    for k in range(9):
        x = 0.38 + k * 0.30
        r.box((x, 7.04, 1.35 + 0.08 * (k % 3)), (x + 0.07, 7.1, 2.05 + 0.06 * (k % 2)), (0.72, 0.73, 0.75))
        r.box((x - 0.04, 7.03, 2.0 + 0.06 * (k % 2)), (x + 0.11, 7.1, 2.16 + 0.06 * (k % 2)), [(0.75, 0.12, 0.10), (0.72, 0.73, 0.75), (0.15, 0.25, 0.55)][k % 3])
    r.box((0.3, 6.55, 0.0), (3.1, 7.05, 0.85), (0.70, 0.12, 0.10))                    # tool chest
    for k in range(4): r.box((0.36, 6.53, 0.12 + k * 0.19), (3.04, 6.55, 0.14 + k * 0.19), (0.25, 0.04, 0.04))
    for x in (-3.05, -0.35):                                                          # lift posts
        r.box((x, 4.6, 0.0), (x + 0.2, 4.85, 2.7), (0.86, 0.66, 0.12))
    for j in range(2):                                                                # tyre stacks, right
        for k in range(4 - j):
            r.box((2.5, 2.0 + j * 0.85, 0.02 + k * 0.24), (3.1, 2.7 + j * 0.85, 0.24 + k * 0.24), (0.09, 0.09, 0.10))
            r.box((2.49, 2.2 + j * 0.85, 0.08 + k * 0.24), (2.5, 2.5 + j * 0.85, 0.18 + k * 0.24), (0.55, 0.56, 0.58))
    r.box((-3.18, 0.8, 1.2), (-3.15, 2.6, 2.2), (0.90, 0.88, 0.82))                   # poster
    r.box((-3.15, 1.0, 1.4), (-3.13, 2.4, 1.9), (0.75, 0.10, 0.10))
    r.box((0.55, 3.75, 0), (3.0, 4.35, 0.90), (0.26, 0.28, 0.30), 'plain', True)      # work bench
    r.box((0.48, 3.67, 0.90), (3.05, 4.35, 0.98), (0.52, 0.38, 0.22), 'wood', True)
    r.box((2.35, 3.85, 0.98), (2.85, 4.2, 1.22), (0.70, 0.12, 0.10), 'plain', True)
    r.box((0.75, 3.85, 0.98), (1.0, 4.1, 1.2), (0.15, 0.25, 0.55), 'plain', True)
    return r

def clothes_room():
    """THREADS: rails of jackets, shelves of shirts, shoes along the wall"""
    r = Room(11)
    shell(r, (0.90, 0.88, 0.84), (0.58, 0.42, 0.28), 'wood', 'plain', ceil=(0.90, 0.89, 0.87))
    r.box((-3.2, 7.1, 2.45), (3.2, 7.15, 2.85), (0.10, 0.11, 0.14))                   # name board
    r.box((-1.1, 7.05, 2.58), (1.1, 7.1, 2.72), (1.0, 0.88, 0.55), 'emit')
    hues = [(0.72, 0.10, 0.10), (0.90, 0.84, 0.68), (0.14, 0.20, 0.42), (0.16, 0.45, 0.22), (0.50, 0.51, 0.55), (0.62, 0.30, 0.12), (0.12, 0.12, 0.14), (0.20, 0.48, 0.55)]
    for x0 in (-2.95, 0.95):                                                          # back rails
        r.box((x0, 6.9, 2.1), (x0 + 2.0, 6.95, 2.15), (0.75, 0.76, 0.78))
        for k in range(9): r.box((x0 + 0.06 + k * 0.21, 6.72, 0.95 + 0.06 * (k % 2)), (x0 + 0.24 + k * 0.21, 6.98, 2.08), hues[(k * 3 + int(x0 > 0)) % 8])
    for z in (0.35, 0.85, 1.35):                                                      # folded shirts, centre
        r.box((-0.75, 6.8, z - 0.05), (0.75, 7.1, z), (0.42, 0.28, 0.17), 'wood')
        for k in range(4): r.box((-0.68 + k * 0.36, 6.78, z), (-0.38 + k * 0.36, 7.05, z + 0.22), hues[(k + int(z * 10)) % 8])
    r.box((-3.2, 0.5, 0.9), (-2.8, 3.4, 0.95), (0.42, 0.28, 0.17), 'wood')            # shoes, left
    r.box((-3.2, 0.5, 0.4), (-2.8, 3.4, 0.45), (0.42, 0.28, 0.17), 'wood')
    for k in range(6):
        for z in (0.45, 0.95): r.box((-3.1, 0.62 + k * 0.46, z), (-2.84, 0.92 + k * 0.46, z + 0.15), hues[(k * 2 + int(z * 10)) % 8])
    r.box((3.15, 1.0, 0.2), (3.2, 2.6, 2.3), (0.72, 0.80, 0.86), 'window')            # mirror
    r.box((2.3, 4.9, 0.0), (2.4, 5.0, 1.9), (0.35, 0.23, 0.14), 'wood')               # tailor's dummy
    r.box((2.12, 4.8, 0.95), (2.58, 5.1, 1.65), (0.50, 0.51, 0.55)); r.box((2.27, 4.78, 1.2), (2.43, 4.8, 1.62), (0.95, 0.95, 0.95))
    r.box((2.33, 4.77, 1.2), (2.37, 4.78, 1.6), (0.72, 0.10, 0.10)); r.box((2.28, 4.85, 1.65), (2.42, 5.0, 1.8), (0.85, 0.72, 0.58))
    counter(r, top=(0.82, 0.80, 0.76), front=(0.16, 0.17, 0.21), x0=-1.9, x1=1.4, ftex='plain')
    r.box((-1.6, 3.9, 1.05), (-1.1, 4.2, 1.3), (0.72, 0.10, 0.10), 'plain', True)
    return r

ROOMS = [('gun', gun_room), ('store', store_room), ('pawn', pawn_room), ('cars', car_room), ('bowl', bowl_room), ('pool', pool_room), ('club', club_room),
         ('golf', golf_room), ('safe', safe_room), ('mod', mod_room), ('clothes', clothes_room)]

# ------------------------------------------------------------------ minigame art
LANE_CAM = (np.array((0.0, -2.5, 1.6), f32), math.radians(-6), 300.0, 0.30)   # camera, tilt, focal, horizon
LANE_HW, PIN_Y = 0.533, 18.29
PIN_CAM = (np.array((0.0, 18.29 - 3.4, 1.0), f32), math.radians(-18), 250.0, 0.30)   # the close-up on the pin deck                                                 # lane half-width, head pin distance (m)

def lane_room(pincam=False):
    r = Room(7)
    wood = (0.80, 0.58, 0.32)
    r.box((-4, -6, -0.3), (4, 30, -0.06), (0.10, 0.08, 0.10))                       # pit floor / under
    for lx in (-1.75, 0.0, 1.75):                                                     # this lane and its neighbours
        r.box((lx - LANE_HW, -6, -0.06), (lx + LANE_HW, 19.4, 0.0), wood, 'boards')
        for sgn in (-1, 1):                                                           # gutters
            r.box((lx + sgn * LANE_HW - (0.12 if sgn > 0 else 0), -6, -0.12), (lx + sgn * LANE_HW + (0.12 if sgn < 0 else 0), 19.4, -0.08), (0.28, 0.28, 0.30))
        if lx: r.box((lx - 0.2, PIN_Y + 1.0, 0.0), (lx + 0.2, PIN_Y + 1.1, 0.2), (0.9, 0.9, 0.9))
    for lx in (-0.875, 0.875):                                                        # ball-return caps between lanes
        r.box((lx - 0.21, -6, 0.0), (lx + 0.21, 19.4, 0.15), (0.30, 0.25, 0.40))
    for k in range(7):                                                                # aiming arrows
        x = (k - 3) * 0.13
        r.box((x - 0.012, 4.6 - abs(k - 3) * 0.12, 0.0), (x + 0.012, 4.75 - abs(k - 3) * 0.12, 0.002), (0.25, 0.12, 0.06))
    r.box((-0.53, -6, 0.0), (0.53, 0.0, 0.002), (0.70, 0.52, 0.30), 'wood')           # approach
    r.box((-0.53, -0.01, 0.0), (0.53, 0.01, 0.003), (0.10, 0.10, 0.12))               # foul line
    r.box((-4, PIN_Y + 1.3, -0.3), (4, PIN_Y + 1.5, 2.5), (0.06, 0.05, 0.07))         # pit back
    if not pincam:
        r.box((-4, PIN_Y - 1.2, 0.85), (4, PIN_Y - 0.9, 2.5), (0.20, 0.10, 0.40))     # masking unit
        for k, c in enumerate([(0.95, 0.30, 0.70), (0.30, 0.85, 0.95), (1.0, 0.80, 0.20)]):
            r.box((-3 + k * 2.1, PIN_Y - 1.21, 1.2), (-1.4 + k * 2.1, PIN_Y - 1.2, 1.7), c, 'emit')
    r.box((-4.5, -6, -0.3), (-4.2, 30, 4), (0.18, 0.12, 0.24))                        # walls, ceiling
    r.box((4.2, -6, -0.3), (4.5, 30, 4), (0.18, 0.12, 0.24))
    r.box((-4.5, -6, 3.5), (4.5, 30, 3.8), (0.08, 0.07, 0.10))
    for y in range(0, 18, 3):
        r.box((-3.5, y, 3.45), (3.5, y + 0.3, 3.5), (0.85, 0.80, 0.95), 'emit')
    return r

def pin_sprite(h_px, fallen=0):
    """a bowling pin, h_px tall (rendered 4x and box-filtered); fallen = -1/+1 lies to that side"""
    S = 4; hh = h_px * S; ww = int(hh * 0.45) | 1
    z = (hh - 1 - np.arange(hh)) / hh                        # 0 bottom .. 1 top
    prof = np.interp(z, [0, 0.05, 0.3, 0.45, 0.62, 0.70, 0.82, 0.93, 1.0], [0.42, 0.55, 1.0, 0.85, 0.40, 0.38, 0.55, 0.45, 0.10])
    xs = (np.arange(ww) - ww / 2 + 0.5) / (ww / 2)
    r = prof[:, None] * 0.88
    m = np.abs(xs[None, :]) < r
    t = np.clip(xs[None, :] / np.maximum(r, 1e-3), -1, 1)
    sh = 0.62 + 0.38 * np.sqrt(np.clip(1 - t ** 2, 0, 1)) - 0.12 * t
    rgb = np.ones((hh, ww, 3), f32) * sh[..., None] * 0.97
    stripe = ((z > 0.63) & (z < 0.67)) | ((z > 0.69) & (z < 0.72))
    rgb[stripe] = rgb[stripe] * np.array((0.85, 0.12, 0.10), f32)
    if fallen:
        im = Image.fromarray((np.dstack([rgb, m[..., None]]) * 255).astype(np.uint8).reshape(hh, ww, 4), 'RGBA')
        im = im.rotate(-82 * fallen, expand=True, resample=Image.BICUBIC)
        a = np.asarray(im).astype(f32) / 255; rgb, m = a[..., :3], a[..., 3] > 0.5
        hh, ww = m.shape
    hh2, ww2 = hh // S * S, ww // S * S
    rgb = rgb[:hh2, :ww2].reshape(hh2 // S, S, ww2 // S, S, 3).mean((1, 3))
    m = m[:hh2, :ww2].reshape(hh2 // S, S, ww2 // S, S).mean((1, 3)) > 0.45
    return rgb, m

def ball_sprite(d_px, base, stripe=None, number_dot=True, gloss=0.5, marble=False):
    S = 4; n = max(2, int(round(d_px))) * S
    yy, xx = (np.mgrid[0:n, 0:n] + 0.5) / n * 2 - 1
    rr = xx ** 2 + yy ** 2; m = rr < 1
    nz = np.sqrt(np.clip(1 - rr, 0, 1))
    L = np.array((-0.45, -0.55, 0.70)); L /= np.linalg.norm(L)
    lam = np.clip(xx * L[0] + yy * L[1] + nz * L[2], 0, 1)
    col = np.tile(np.array(base, f32), (n, n, 1))
    if marble:
        v = 0.5 + 0.5 * np.sin(xx * 9 + np.sin(yy * 7) * 2.5)
        col = col * (0.75 + 0.45 * v[..., None])
    if stripe is not None:
        band = np.abs(yy) < 0.42
        col = np.where(band[..., None], np.array(stripe, f32), np.array((0.95, 0.95, 0.92), f32))
    if number_dot:
        dot = (xx + 0.05) ** 2 + (yy + 0.05) ** 2 < 0.13
        col = np.where(dot[..., None], np.array((0.97, 0.97, 0.95), f32), col)
    rgb = col * (0.35 + 0.75 * lam[..., None])
    spec = np.clip((xx + 0.4) ** 2 + (yy + 0.45) ** 2, 0, 1) < 0.04
    rgb = np.where(spec[..., None], np.array((1, 1, 1), f32) * gloss + rgb * (1 - gloss), rgb)
    k = n // S
    rgb = rgb.reshape(k, S, k, S, 3).mean((1, 3)); m = m.reshape(k, S, k, S).mean((1, 3)) > 0.45
    return np.clip(rgb, 0, 1), m

POOL = dict(x0=28, y0=34, x1=212, y1=126)       # felt rectangle on the 240x160 screen
def pool_table():
    yy, xx = np.mgrid[0:H, 0:W].astype(f32)
    plank = np.floor(yy / 9)
    rgb = np.zeros((H, W, 3), f32)
    rgb[:] = np.array((0.26, 0.17, 0.10), f32)
    rgb *= (0.85 + 0.15 * np.sin(xx * 0.35 + plank * 2.1 + np.sin(yy * 0.2) * 1.5))[..., None]
    rgb[(yy % 9) < 1] *= 0.6
    x0, y0, x1, y1 = POOL['x0'], POOL['y0'], POOL['x1'], POOL['y1']
    rail = (xx >= x0 - 12) & (xx < x1 + 12) & (yy >= y0 - 12) & (yy < y1 + 12)
    rgb[rail] = np.array((0.42, 0.22, 0.10), f32) * (0.85 + 0.15 * np.sin(xx[rail] * 0.6 + yy[rail] * 0.15))[:, None]
    edge = rail & ~((xx >= x0 - 10) & (xx < x1 + 10) & (yy >= y0 - 10) & (yy < y1 + 10))
    rgb[edge] *= 0.7
    cush = (xx >= x0 - 4) & (xx < x1 + 4) & (yy >= y0 - 4) & (yy < y1 + 4)
    rgb[cush] = (0.06, 0.32, 0.15)
    felt = (xx >= x0) & (xx < x1) & (yy >= y0) & (yy < y1)
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    lamp = 1.0 - 0.35 * np.clip(((xx - cx) / 110) ** 2 + ((yy - cy) / 70) ** 2, 0, 1)
    rgb[felt] = np.array((0.10, 0.52, 0.25), f32) * lamp[felt][:, None]
    for i in range(1, 8):                                    # diamonds on the rails
        for (px, py) in ((x0 + (x1 - x0) * i / 8, y0 - 8), (x0 + (x1 - x0) * i / 8, y1 + 8)):
            if i == 4: continue
            rgb[(np.abs(xx - px) + np.abs(yy - py)) < 1.6] = (0.92, 0.88, 0.75)
    for i in range(1, 4):
        for (px, py) in ((x0 - 8, y0 + (y1 - y0) * i / 4), (x1 + 8, y0 + (y1 - y0) * i / 4)):
            rgb[(np.abs(xx - px) + np.abs(yy - py)) < 1.6] = (0.92, 0.88, 0.75)
    for (px, py) in POCKETS:
        rgb[((xx - px) ** 2 + (yy - py) ** 2) < 6.5 ** 2] = (0.02, 0.02, 0.02)
        ring = (((xx - px) ** 2 + (yy - py) ** 2) < 7.5 ** 2) & (((xx - px) ** 2 + (yy - py) ** 2) >= 6.5 ** 2)
        rgb[ring] = (0.55, 0.50, 0.40)
    rgb[(np.abs(xx - (x0 + (x1 - x0) * 0.25)) < 0.6) & felt] *= 1.25            # head string
    rgb[((xx - (x0 + (x1 - x0) * 0.75)) ** 2 + (yy - cy) ** 2) < 1.2] = (0.85, 0.85, 0.8)   # foot spot
    return np.clip(rgb, 0, 1)
POCKETS = [(POOL['x0'] - 1, POOL['y0'] - 1), ((POOL['x0'] + POOL['x1']) / 2, POOL['y0'] - 3), (POOL['x1'] + 1, POOL['y0'] - 1),
           (POOL['x0'] - 1, POOL['y1'] + 1), ((POOL['x0'] + POOL['x1']) / 2, POOL['y1'] + 3), (POOL['x1'] + 1, POOL['y1'] + 1)]
POOL_COLS = [(0.95, 0.95, 0.92), (0.95, 0.78, 0.10), (0.10, 0.25, 0.80), (0.85, 0.12, 0.10), (0.40, 0.12, 0.60), (0.95, 0.45, 0.08),
             (0.05, 0.50, 0.25), (0.55, 0.12, 0.10), (0.04, 0.04, 0.04)]

def minigame_art():
    """returns [(name, index image)], [(name, value)] for minigame_art.c"""
    global CAM, TILT, FOCAL, HZ
    out = []; consts = []
    saved = (CAM, TILT, FOCAL, HZ)
    CAM, TILT, FOCAL, HZ = LANE_CAM
    rgb, _ = render_room(lane_room())
    out.append(('lane_img', to_idx(rgb, np.ones((H, W), bool))))
    _, pin_sy, pin_ppm = project((0, PIN_Y, 0))
    CAM, TILT, FOCAL, HZ = PIN_CAM
    rgb, _ = render_room(lane_room(True))
    out.append(('pincam_img', to_idx(rgb, np.ones((H, W), bool))))
    _, _, big_ppm = project((0, PIN_Y + 0.4, 0))
    CAM, TILT, FOCAL, HZ = saved
    bh = int(round(0.38 * big_ppm))
    for nm, fl in (('pinbig_up', 0), ('pinbig_l', -1), ('pinbig_r', 1)):
        prgb, pm = pin_sprite(bh, fl); out.append((nm, to_idx(prgb, pm)))
    ph = int(round(0.38 * pin_ppm * 1.5))                     # pins drawn 1.5x so they read on a GBA screen
    for nm, fl in (('pin_up', 0), ('pin_l', -1), ('pin_r', 1)):
        prgb, pm = pin_sprite(ph, fl); out.append((nm, to_idx(prgb, pm)))
    for k, dpx in enumerate((4, 5, 6, 7, 8, 10, 12, 14, 17, 20, 24, 28)):
        brgb, bm = ball_sprite(dpx, (0.18, 0.12, 0.55), number_dot=False, gloss=0.6, marble=True)
        out.append(('bball_%d' % k, to_idx(brgb, bm)))
    out.append(('pool_img', to_idx(pool_table(), np.ones((H, W), bool))))
    for n in range(16):
        if n == 0: b = ball_sprite(9, POOL_COLS[0], number_dot=False)
        elif n <= 8: b = ball_sprite(9, POOL_COLS[n])
        else: b = ball_sprite(9, None or (0.95, 0.95, 0.92), stripe=POOL_COLS[n - 8])
        out.append(('pball_%d' % n, to_idx(*b)))
    consts += [('LANE_CAMY_MM', int(LANE_CAM[0][1] * 1000)), ('LANE_CAMZ_MM', int(LANE_CAM[0][2] * 1000)),
               ('LANE_TILT_COS', int(math.cos(LANE_CAM[1]) * 16384)), ('LANE_TILT_SIN', int(math.sin(LANE_CAM[1]) * 16384)),
               ('LANE_FOCAL', int(LANE_CAM[2])), ('LANE_HZ_Y', int(H * LANE_CAM[3])),
               ('PCAM_Y_MM', int(PIN_CAM[0][1] * 1000)), ('PCAM_Z_MM', int(PIN_CAM[0][2] * 1000)),
               ('PCAM_COS', int(math.cos(PIN_CAM[1]) * 16384)), ('PCAM_SIN', int(math.sin(PIN_CAM[1]) * 16384)),
               ('PCAM_FOCAL', int(PIN_CAM[2])), ('PCAM_HZ_Y', int(H * PIN_CAM[3])),
               ('POOL_X0', POOL['x0']), ('POOL_Y0', POOL['y0']), ('POOL_X1', POOL['x1']), ('POOL_Y1', POOL['y1'])]
    return out, consts

# ------------------------------------------------------------------ clerk and the showroom car
from frame_render import render_frame
from sprites_people import Human
class Clerk(Human):
    """the shop clerk; hands_up raises both arms (a hold-up)"""
    def __init__(self, outfit, hands_up):
        super().__init__(outfit, 0.0, mode='idle')
        if not hands_up: return
        J = self.J; arms = []
        for sg in (1, -1):
            sh = np.array((0.0, sg * 0.19, 0.455 + 0.0), f32) + self.J['pelvis']
            up = np.array((0.05, sg * 0.55, 0.83), f32); up /= np.linalg.norm(up)
            el = sh + up * 0.28
            fa = np.array((0.12, sg * 0.10, 1.0), f32); fa /= np.linalg.norm(fa)
            wr = el + fa * 0.25
            arms.append((sh, el, wr, wr + fa * 0.05))
        self.arms = arms

import os as _os
NEXTP = bool(_os.environ.get('NEXT_ASSETS'))        # next version: realistic mesh people
if NEXTP:
    from humanmesh import MeshHuman

from golf_sprite import GOLF_PX, golfer_frames, golfer_head

def sprite_img(model, yaw, elev, scale, w, up, down):
    mesh = hasattr(model, 'render_mesh')
    rgb, m, sm, ox, oy, upx = render_frame(model, yaw, elev, scale, w, up, down, shadow=False, ss=3 if mesh else 2, outline=not mesh)
    return rgb, m, ox, oy

def clerk_layer(hands_up, outfit, x):
    fx, fy, ppm = project((x, CLERK_Y, 0.0))
    s = 1.0 / ppm
    who = MeshHuman(outfit, human=Clerk(outfit, hands_up)) if NEXTP else Clerk(outfit, hands_up)
    rgb, m, ox, oy = sprite_img(who, math.pi, math.radians(4), s, 90, 130, 4)
    return rgb, m, int(round(fx + ox)), int(round(fy + oy))

def car_layer():
    if NEXTP:
        from carmesh import MeshCar
        from car_models import M as CM, PAINT as CP
        car = MeshCar(CM['pony_modern'], CP['red'])
    else:
        from cars3 import Car3
        car = Car3('gt', (0.62, 0.05, 0.05))
    cx, cy, ppm = project((-1.5, 4.6, 0.0))
    rgb, m, ox, oy = sprite_img(car, math.radians(125), math.radians(6), 1.0 / ppm, 200, 110, 30)
    return rgb, m, int(round(cx + ox)), int(round(cy + oy))

if __name__ == '__main__':
    imgs = []; prev = []
    outfits = {'gun': 'green', 'store': 'grey', 'pawn': 'suit', 'cars': 'white', 'bowl': 'red', 'pool': 'navy', 'club': 'dee', 'golf': 'white', 'safe': 'player', 'mod': 'bohdan', 'clothes': 'woman_b'}
    for name, fn in ROOMS:
        rgb, fgm = render_room(fn())
        if name in ('cars', 'mod'):                          # the car on the showroom floor or on the lift
            crgb, cm, x0, y0 = car_layer()
            if name == 'mod': y0 -= 16
            h, w = cm.shape
            for yy in range(h):
                for xx in range(w):
                    X, Y = x0 + xx, y0 + yy
                    if cm[yy, xx] and 0 <= X < W and 0 <= Y < H: rgb[Y, X] = crgb[yy, xx]
        full = np.ones((H, W), bool)
        bg = to_idx(rgb, full)
        fg = np.where(fgm, bg, 0).astype(np.uint8)
        imgs.append(('room_' + name, bg)); imgs.append(('front_' + name, fg))
        prev.append((rgb, fgm, name))
        for up in (0, 1):
            if name == 'safe':                               # nobody behind a counter at home: hud.c draws Niko there
                imgs.append(('clerk_safe_%d' % up, np.zeros((1, 1), np.uint8))); imgs.append(('clerkpos_safe_%d' % up, (0, 0))); continue
            crgb, cm, x0, y0 = clerk_layer(up, outfits[name], CLERK_X[name])
            imgs.append(('clerk_%s_%d' % (name, up), to_idx(crgb, cm)))
            imgs.append(('clerkpos_%s_%d' % (name, up), (x0, y0)))
    L = ['/* generated by tools/make_interiors.py: shop rooms, counters and clerks as palette indices, 0 = transparent */',
         '#include "engine.h"', '#include "interiors.h"']
    Hh = ['#ifndef INTERIORS_H', '#define INTERIORS_H', '#include "logo.h"', '/* per shop type (0 gun, 1 store, 2 pawn, 3 cars, 4 bowling, 5 pool, 6 club, 7 golf, 8 safehouse, 9 workshop, 10 clothes) */', '#define NROOMS %d' % len(ROOMS),
          'extern const Img *const room_img[NROOMS], *const front_img[NROOMS], *const clerk_img[NROOMS][2];', 'extern const s16 clerk_pos[NROOMS][2][2];']
    pos = {}
    for name, a in imgs:
        if name.startswith('clerkpos'): pos[name] = a; continue
        h, w = a.shape
        ys, xs = np.nonzero(a)
        if name.startswith('front'):                   # crop the counter layer to its pixels
            y0c = ys.min(); a = a[y0c:98]; pos[name] = y0c; h = a.shape[0]     # rows 98.. lie under the menu panel (hud.c)
        if name.startswith('room'): a = a[:98]; h = 98
        L.append('static const u8 %s_px[%d] __attribute__((aligned(4))) = {' % (name, w * h))
        flat = a.reshape(-1)
        for k in range(0, len(flat), 40): L.append('  ' + ','.join(str(int(v)) for v in flat[k:k + 40]) + ',')
        L.append('};')
        L.append('static const Img %s = { %d, %d, %s_px };' % (name, w, h, name))
    # the golfer's swing frames (golf minigame), offsets from the feet, and the club head at address
    gfr = golfer_frames(GOLF_PX)
    for k, (rgb, m, ox, oy) in enumerate(gfr):
        a = to_idx(rgb, m); h, w = a.shape
        L.append('static const u8 golfer_%d_px[%d] __attribute__((aligned(4))) = {' % (k, w * h))
        flat = a.reshape(-1)
        for q in range(0, len(flat), 40): L.append('  ' + ','.join(str(int(v)) for v in flat[q:q + 40]) + ',')
        L.append('};'); L.append('static const Img golfer_%d = { %d, %d, golfer_%d_px };' % (k, w, h, k))
    L.append('const Img *const golfer_img[NGOLF_FR] = { %s };' % ', '.join('&golfer_%d' % k for k in range(len(gfr))))
    L.append('const s16 golfer_pos[NGOLF_FR][2] = { %s };' % ', '.join('{%d,%d}' % (ox, oy) for _, _, ox, oy in gfr))
    hx, hy = golfer_head(GOLF_PX)
    L.append('const s16 golfer_head[2] = { %d, %d };' % (hx, hy))
    Hh += ['#define NGOLF_FR %d' % len(gfr), 'extern const Img *const golfer_img[NGOLF_FR];', 'extern const s16 golfer_pos[NGOLF_FR][2], golfer_head[2];']
    # trees for the golf shot view, in a few sizes (drawn by distance)
    from sprites_sdf import Tree
    rgb, m, ox, oy = sprite_img(Tree(), 0.0, math.radians(5), 0.05, 200, 220, 10)
    tree_m = m.shape[0] * 0.05
    TREE_PX = [100, 72, 52, 38, 28, 20, 14, 10, 7]
    for k, hp in enumerate(TREE_PX):
        rgb, m, ox, oy = sprite_img(Tree(), 0.0, math.radians(5), tree_m / hp, 200, 220, 10)
        a = to_idx(rgb, m); h, w = a.shape
        L.append('static const u8 gtree_%d_px[%d] __attribute__((aligned(4))) = {' % (k, w * h))
        flat = a.reshape(-1)
        for q in range(0, len(flat), 40): L.append('  ' + ','.join(str(int(v)) for v in flat[q:q + 40]) + ',')
        L.append('};'); L.append('static const Img gtree_%d = { %d, %d, gtree_%d_px };' % (k, w, h, k))
        imgs.append(('gtreepos_%d' % k, (ox, oy)))
    L.append('const Img *const gtree_img[NGTREE] = { %s };' % ', '.join('&gtree_%d' % k for k in range(len(TREE_PX))))
    L.append('const s16 gtree_pos[NGTREE][2] = { %s };' % ', '.join('{%d,%d}' % dict(imgs)['gtreepos_%d' % k] for k in range(len(TREE_PX))))
    L.append('const u8 gtree_px[NGTREE] = { %s };' % ', '.join(map(str, TREE_PX)))
    Hh += ['#define NGTREE %d' % len(TREE_PX), '#define GTREE_H_DM %d   /* the tree is this tall (1/10 m) */' % round(tree_m * 10),
           'extern const Img *const gtree_img[NGTREE];', 'extern const s16 gtree_pos[NGTREE][2];', 'extern const u8 gtree_px[NGTREE];']
    names = [n for n, _ in ROOMS]
    L.append('const Img *const room_img[NROOMS] = { %s };' % ', '.join('&room_' + n for n in names))
    L.append('const Img *const front_img[NROOMS] = { %s };' % ', '.join('&front_' + n for n in names))
    L.append('const Img *const clerk_img[NROOMS][2] = { %s };' % ', '.join('{ &clerk_%s_0, &clerk_%s_1 }' % (n, n) for n in names))
    L.append('const s16 clerk_pos[NROOMS][2][2] = { %s };' % ', '.join('{ {%d,%d}, {%d,%d} }' % (*pos['clerkpos_%s_0' % n], *pos['clerkpos_%s_1' % n]) for n in names))
    L.append('const s16 front_y[NROOMS] = { %s };' % ', '.join(str(pos['front_' + n]) for n in names))
    Hh.append('extern const s16 front_y[NROOMS];')
    Hh.append('#endif')
    out = sys.argv[2]
    open(out, 'w').write('\n'.join(L) + '\n')
    open(out.replace('.c', '.h'), 'w').write('\n'.join(Hh) + '\n')
    if len(sys.argv) > 3:                               # preview: palette-mapped rooms with clerks
        lut = np.zeros((256, 3), np.uint8)
        for k, i in enumerate(IDX): lut[i] = (P[k] * 255).astype(np.uint8)
        d = dict((n, a) for n, a in imgs)
        S = Image.new('RGB', (W * 2, H * len(names)))
        for k, n in enumerate(names):
            for up in (0, 1):
                im = lut[d['room_' + n]].copy()
                c = d['clerk_%s_%d' % (n, up)]; x0, y0 = pos['clerkpos_%s_%d' % (n, up)]
                for yy in range(c.shape[0]):
                    for xx in range(c.shape[1]):
                        if c[yy, xx] and 0 <= x0 + xx < W and 0 <= y0 + yy < H: im[y0 + yy, x0 + xx] = lut[c[yy, xx]]
                f = d['front_' + n]; fy0 = pos['front_' + n]
                im[f > 0] = lut[f[f > 0]]
                S.paste(Image.fromarray(im), (up * W, k * H))
        S.resize((W * 4, H * 2 * len(names)), Image.NEAREST).save(sys.argv[3])
    # minigame art -> minigame_art.c / .h
    mg, consts = minigame_art()
    L = ['/* generated by tools/make_interiors.py: bowling and pool art, palette indices, 0 = transparent */',
         '#include "engine.h"', '#include "minigame_art.h"']
    Hh = ['#ifndef MINIGAME_ART_H', '#define MINIGAME_ART_H', '#include "logo.h"']
    for nm, a in mg:
        h, w = a.shape
        L.append('static const u8 %s_px[%d] __attribute__((aligned(4))) = {' % (nm, w * h))
        flat = a.reshape(-1)
        for k in range(0, len(flat), 40): L.append('  ' + ','.join(str(int(v)) for v in flat[k:k + 40]) + ',')
        L.append('};'); L.append('const Img %s = { %d, %d, %s_px };' % (nm, w, h, nm))
        if not nm.startswith(('bball_', 'pball_')): Hh.append('extern const Img %s;' % nm)
    nb = len([1 for nm, _ in mg if nm.startswith('bball_')])
    L.append('const Img *const bball_img[%d] = { %s };' % (nb, ', '.join('&bball_%d' % k for k in range(nb))))
    L.append('const Img *const pball_img[16] = { %s };' % ', '.join('&pball_%d' % k for k in range(16)))
    Hh.append('#define NBBALL %d' % nb); Hh.append('extern const Img *const bball_img[NBBALL], *const pball_img[16];')
    Hh.append('static const unsigned char bball_d[NBBALL] = { %s };' % ', '.join(str(a.shape[1]) for nm, a in mg if nm.startswith('bball_')))
    for nm, v in consts: Hh.append('#define %s %d' % (nm, v))
    Hh.append('#endif')
    mgo = out.replace('interiors.c', 'minigame_art.c')
    open(mgo, 'w').write('\n'.join(L) + '\n'); open(mgo.replace('.c', '.h'), 'w').write('\n'.join(Hh) + '\n')
    if len(sys.argv) > 3:
        lut = np.zeros((256, 3), np.uint8)
        for k, i in enumerate(IDX): lut[i] = (P[k] * 255).astype(np.uint8)
        d = dict(mg)
        S = Image.new('RGB', (W * 2, H), (60, 60, 60))
        S.paste(Image.fromarray(lut[d['lane_img']]), (0, 0)); S.paste(Image.fromarray(lut[d['pool_img']]), (W, 0))
        x = 4
        S.paste(Image.fromarray(lut[d['pincam_img']]).resize((120, 80)), (2, H - 82))
        for nm in ['pin_up', 'pin_l', 'pin_r', 'pinbig_up', 'pinbig_l'] + ['bball_%d' % k for k in range(nb)] + ['pball_%d' % k for k in range(16)]:
            a = d[nm]; im = Image.fromarray(lut[a]); S.paste(im, (x if x < 2 * W - 30 else 2, 2), Image.fromarray(((a > 0) * 255).astype(np.uint8)))
            x += a.shape[1] + 2
        S.resize((W * 4, H * 2), Image.NEAREST).save(sys.argv[3].replace('.png', '_mg.png'))
    # club art -> club_art.c / .h: stage dancers, the bouncer, the private booth and its dancers
    def char_layer(model, yaw, pos, elev=4):
        fx, fy, ppm = project(pos)
        up, w = int(2.35 * ppm) + 6, int(1.7 * ppm) + 8
        mesh = hasattr(model, 'render_mesh')
        rgb, m, sm, ox, oy, upx = render_frame(model, yaw, math.radians(elev), 1.0 / ppm, w, up, 4, shadow=False, ss=3 if mesh else 2, outline=not mesh)
        return to_idx(rgb, m), int(round(fx + ox)), int(round(fy + oy))
    from sprites_people import Human as _H
    if NEXTP: _H = MeshHuman
    NDF = 8
    club = []                                        # (name, image or position)
    stage = [('dancer_a', POLES[0] + 0.32, 0.0), ('dancer_b', POLES[1] + 0.32, math.pi)]
    for d, (outfit, x, ph0) in enumerate(stage):
        for k in range(NDF):
            ph = ph0 + k * 2 * math.pi / NDF
            yaw = math.pi + 0.55 * math.sin(k * 2 * math.pi / NDF) + (0.0 if d == 0 else -0.3)
            a, x0, y0 = char_layer(_H(outfit, ph, mode='dance'), yaw, (x, 5.9, STAGE_Z))
            club.append(('stage_%d_%d' % (d, k), a)); club.append(('stagepos_%d_%d' % (d, k), (x0, y0)))
    a, x0, y0 = char_layer(_H('suit', 0.0, mode='idle'), math.radians(160), (-1.95, 3.6, 0.0))
    club.append(('bouncer', a)); club.append(('bouncerpos', (x0, y0)))
    brgb, _ = render_room(booth_room())
    club.append(('booth', to_idx(brgb, np.ones((H, W), bool))))
    for d, outfit in enumerate(('dancer_a', 'dancer_b', 'dancer_c')):
        for k in range(NDF):
            ph = k * 2 * math.pi / NDF
            yaw = math.pi + [0.0, 0.35, 0.9, 1.7, 3.14, -1.7, -0.9, -0.35][k]     # turns round as she dances
            a, x0, y0 = char_layer(_H(outfit, ph, mode='dance'), yaw, (0.0, BOOTH_Y, 0.0), elev=8)
            club.append(('priv_%d_%d' % (d, k), a)); club.append(('privpos_%d_%d' % (d, k), (x0, y0)))
    L = ['/* generated by tools/make_interiors.py: club dancers, bouncer, private booth (palette indices, 0 = transparent) */',
         '#include "engine.h"', '#include "club_art.h"']
    Hh = ['#ifndef CLUB_ART_H', '#define CLUB_ART_H', '#include "logo.h"', '#define NCLUB_FR %d' % NDF,
          'extern const Img *const stage_img[2][NCLUB_FR], *const priv_img[3][NCLUB_FR], booth_img, bouncer_img;',
          'extern const s16 stage_pos[2][NCLUB_FR][2], priv_pos[3][NCLUB_FR][2], bouncer_pos[2];', '#endif']
    cpos = {}
    for nm, a in club:
        if 'pos' in nm: cpos[nm] = a; continue
        h, w = a.shape
        L.append('static const u8 %s_px[%d] __attribute__((aligned(4))) = {' % (nm, w * h))
        flat = a.reshape(-1)
        for k in range(0, len(flat), 40): L.append('  ' + ','.join(str(int(v)) for v in flat[k:k + 40]) + ',')
        L.append('};')
        L.append('%sconst Img %s%s = { %d, %d, %s_px };' % ('' if nm in ('booth', 'bouncer') else 'static ', nm, '_img' if nm in ('booth', 'bouncer') else '', w, h, nm))
    L.append('const Img *const stage_img[2][NCLUB_FR] = { %s };' % ', '.join('{ %s }' % ', '.join('&stage_%d_%d' % (d, k) for k in range(NDF)) for d in range(2)))
    L.append('const Img *const priv_img[3][NCLUB_FR] = { %s };' % ', '.join('{ %s }' % ', '.join('&priv_%d_%d' % (d, k) for k in range(NDF)) for d in range(3)))
    L.append('const s16 stage_pos[2][NCLUB_FR][2] = { %s };' % ', '.join('{ %s }' % ', '.join('{%d,%d}' % cpos['stagepos_%d_%d' % (d, k)] for k in range(NDF)) for d in range(2)))
    L.append('const s16 priv_pos[3][NCLUB_FR][2] = { %s };' % ', '.join('{ %s }' % ', '.join('{%d,%d}' % cpos['privpos_%d_%d' % (d, k)] for k in range(NDF)) for d in range(3)))
    L.append('const s16 bouncer_pos[2] = { %d, %d };' % cpos['bouncerpos'])
    co = out.replace('interiors.c', 'club_art.c')
    open(co, 'w').write('\n'.join(L) + '\n'); open(co.replace('.c', '.h'), 'w').write('\n'.join(Hh) + '\n')
    if len(sys.argv) > 3:                            # preview: the club with its dancers, and the booth
        lut = np.zeros((256, 3), np.uint8)
        for k, i in enumerate(IDX): lut[i] = (P[k] * 255).astype(np.uint8)
        dd = dict((n, a) for n, a in imgs); cd = dict(club)
        def put(im, a, x0, y0):
            hh, ww = a.shape
            for yy in range(hh):
                for xx in range(ww):
                    if a[yy, xx] and 0 <= x0 + xx < W and 0 <= y0 + yy < H: im[y0 + yy, x0 + xx] = lut[a[yy, xx]]
        S = Image.new('RGB', (W * 3, H))
        for f, k in enumerate((0, 3)):
            im = lut[dd['room_club']].copy()
            for d in range(2): put(im, cd['stage_%d_%d' % (d, k)], *cpos['stagepos_%d_%d' % (d, k)])
            put(im, cd['bouncer'], *cpos['bouncerpos'])
            put(im, dd['clerk_club_0'], *pos['clerkpos_club_0'])
            fr = dd['front_club']; im[fr > 0] = lut[fr[fr > 0]]
            S.paste(Image.fromarray(im), (f * W, 0))
        im = lut[cd['booth']].copy(); put(im, cd['priv_0_1'], *cpos['privpos_0_1'])
        S.paste(Image.fromarray(im), (2 * W, 0))
        S.resize((W * 6, H * 2), Image.NEAREST).save(sys.argv[3].replace('.png', '_club.png'))
    print('interiors done')
