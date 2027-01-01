# The owner's vehicle fleet (39 vehicles from 3D models, made with Codex; the owner chose to use them
# as they are, see CLAUDE.md "Fleet cars"). The source atlases (64 headings x 4 camera elevations,
# 28 px/m, ground pivot (128, 113) per 256x160 cell) are big, so `prep` resamples only the frames the
# game stores to the game's sprite scale and keeps them in art/fleet/ (one indexed PNG sheet per
# vehicle plus fleet.json). make_assets.py reads them back with `frames()`.
#
#   python3 -I tools/fleet.py prep art/fleet <atlas dir> [<atlas dir> ...]
#
# Each atlas dir holds Fleet-Manifest.json and atlases/<NN-name>/elevation-EE.png.
import sys, os, json, math, numpy as np

# camera elevation levels and frames per level: must match make_assets.py (ELEV, CAR_ANGLES)
ELEV = [(16, 0.040), (11, 0.050), (7, 0.065), (4, 0.090)]
# The same four levels as the game's camera sees them since v3.16: metres from the car's middle, metres above the ground.
CAMERA = [(5.75, 2.25), (8.25, 2.25), (13.0, 2.25), (26.0, 2.25)]
def stand_back(length, height):
    """long and tall vehicles are looked at from farther back (the chase camera does the same)"""
    return max(length - 4.8, 0) / 2 + max(height - 1.5, 0) * 1.5


CAR_ANGLES = (64, 64, 32, 32)
SRC_PPM, CELL_W, CELL_H, PIV_X, PIV_Y = 28.0, 256, 160, 128.0, 113.0

# game car slot (names kept for the game code) -> fleet vehicle id
SLOTS = [('CAR_COUPE_BLUE', 32), ('CAR_COUPE_BLACK', 14), ('CAR_MUSCLE_ORANGE', 17), ('CAR_MUSCLE_SILVER', 10),
         ('CAR_HATCH_LIME', 31), ('CAR_HATCH_WHITE', 35), ('CAR_SUPER_RED', 23), ('CAR_SUPER_YELLOW', 22),
         ('CAR_SEDAN_SILVER', 33), ('CAR_SEDAN_BLUE', 34), ('CAR_TAXI', 36), ('CAR_SUV_BLACK', 37),
         ('CAR_SUV_WHITE', 38), ('CAR_POLICE', 1), ('CAR_HATCH5_RED', 27), ('CAR_HATCH5_GREEN', 29),
         ('CAR_PICKUP_WHITE', 39), ('CAR_PICKUP_BLUE', 11), ('CAR_VAN_WHITE', 9), ('CAR_WAGON_BROWN', 21),
         ('CAR_TUNER_GREEN', 25), ('CAR_LUXURY_BLACK', 15), ('CAR_MINIVAN_SILVER', 8), ('CAR_BOXTRUCK_WHITE', 4),
         ('CAR_YACHT_MAROON', 12), ('CAR_AMBULANCE', 5), ('CAR_SEDAN00', 13), ('CAR_SUV00', 16),
         ('CAR_PICKUP00', 18), ('CAR_WAGON00', 19), ('CAR_TAXI90', 7), ('CAR_SUV90', 20),
         ('CAR_MINIVAN90', 26), ('CAR_SEDAN80', 30), ('CAR_WEDGE80', 28), ('CAR_VAN80', 6),
         ('CAR_CLASSIC_PICKUP', 24), ('CAR_LIMO', 3), ('CAR_POLICE_SUV', 2)]

def headings():
    """(level, stored index i, our yaw, atlas heading j) for every stored frame of a car set, in order.
    Our yaw 0 shows the rear and yaw 90 degrees has the nose to the left; atlas heading 0 is the front
    and 16 the side with the nose to the left."""
    out = []
    for lv, na in enumerate(CAR_ANGLES):
        for i in range(na // 2 + 1):
            out.append((lv, i, i * 2 * math.pi / na, (32 - i * 64 // na) % 64))
    return out

def resample(cell, s):
    """cell: 160x256x4 uint8 RGBA. Returns (rgb float, alpha float, px, py) at s metres per pixel,
    with the atlas ground pivot exactly at output pixel (px, py)."""
    from PIL import Image
    P = 8
    a = np.zeros((CELL_H + 2 * P, CELL_W + 2 * P, 4), np.float32)
    a[P:P + CELL_H, P:P + CELL_W] = cell / 255.0
    k = (1.0 / s) / SRC_PPM
    cx, cy = PIV_X + P, PIV_Y + P
    px, py = int(math.floor(cx * k)), int(math.floor(cy * k))
    W = int(math.floor(px + (a.shape[1] - cx) * k)); H = int(math.floor(py + (a.shape[0] - cy) * k))
    box = (cx - px / k, cy - py / k, cx + (W - px) / k, cy + (H - py) / k)
    al = a[..., 3]
    chans = [a[..., c] * al for c in range(3)] + [al]
    out = [np.asarray(Image.fromarray(ch, 'F').resize((W, H), Image.LANCZOS, box=box)) for ch in chans]
    alpha = np.clip(out[3], 0, 1)
    rgb = np.stack([np.clip(out[c] / np.maximum(out[3], 1e-4), 0, 1) for c in range(3)], -1)
    return rgb, alpha, px, py

def prep(out_dir, src_dirs):
    from PIL import Image
    man = {}
    paths = {}
    for d in src_dirs:
        m = json.load(open(os.path.join(d, 'Fleet-Manifest.json')))
        vl = [v for v in m.values() if isinstance(v, list)][0]
        for v in vl:
            man[v['id']] = v
            paths[v['id']] = {a['elevation_deg']: os.path.join(d, a['file']) for a in v['atlases']}
    os.makedirs(out_dir, exist_ok=True)
    meta = {'slots': [], 'elev': ELEV, 'angles': CAR_ANGLES}
    for name, vid in SLOTS:
        v = man[vid]
        W_m, H_m, L_m = v['dimensions_m']
        base = os.path.splitext(os.path.basename(v['model']))[0]
        atl = {e: np.asarray(Image.open(p).convert('RGBA')) for e, p in paths[vid].items()}
        frames = []
        for lv, i, yaw, j in headings():
            e, s = ELEV[lv]
            cell = atl[e][(j // 8) * CELL_H:(j // 8 + 1) * CELL_H, (j % 8) * CELL_W:(j % 8 + 1) * CELL_W]
            rgb, al, px, py = resample(cell, s)
            m = al >= 0.5
            if not m.any(): m[py, px] = True
            ys, xs = np.nonzero(m)
            y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
            frames.append((rgb[y0:y1, x0:x1], m[y0:y1, x0:x1], int(x0 - px), int(y0 - py)))
        # shelf-pack the frames into one sheet
        SW = 512; x = y = rh = 0; rects = []
        for rgb, m, ox, oy in frames:
            h, w = m.shape
            if x + w > SW: x, y, rh = 0, y + rh + 1, 0
            rects.append((x, y, w, h, ox, oy)); x += w + 1; rh = max(rh, h)
        SH = y + rh
        sheet = np.zeros((SH, SW, 3), np.float32); msk = np.zeros((SH, SW), bool)
        for (x, y, w, h, ox, oy), (rgb, m, _, _) in zip(rects, frames):
            sheet[y:y + h, x:x + w][m] = rgb[m]; msk[y:y + h, x:x + w] |= m
        # indexed PNG: 255 colours per vehicle (the game's shared palette has far fewer), index 0 = clear
        im = Image.fromarray((sheet * 255 + 0.5).astype(np.uint8), 'RGB')
        q = im.quantize(255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        idx = np.asarray(q).astype(np.uint8) + 1
        idx[~msk] = 0
        pal = [0, 0, 0] + q.getpalette()[:255 * 3]
        out = Image.fromarray(idx, 'P'); out.putpalette(pal + [0] * (768 - len(pal)))
        fn = '%02d-%s.png' % (vid, base.split('-', 1)[1] if base[:2].isdigit() else base)
        out.save(os.path.join(out_dir, fn), optimize=True, transparency=0)
        meta['slots'].append({'slot': name, 'id': vid, 'vehicle': v['vehicle'], 'category': v.get('category', ''),
                              'dims_m': [W_m, H_m, L_m], 'sheet': fn, 'rects': rects})
        print(name, vid, v['vehicle'], 'sheet', SW, 'x', SH, flush=True)
    json.dump(meta, open(os.path.join(out_dir, 'fleet.json'), 'w'), indent=0)

_RM = None
def _render_one(a):
    from frame_render import render_frame
    lv, i, yaw = a
    e, sc = ELEV[lv]
    m = _RM
    L, Wd, H = float(m.half[0] * 2), float(m.half[1] * 2), float(m.half[2] * 2)
    w = int(math.ceil(math.hypot(L, Wd) * 1.05 / sc)) + 8
    up = int(math.ceil((H + 0.5 * L * math.sin(math.radians(e))) / sc)) + 6
    dn = int(math.ceil(0.5 * math.hypot(L, Wd) * math.sin(math.radians(e)) / sc)) + 6
    rgb, msk, sm, ox, oy, upx = render_frame(m, yaw, math.radians(e), sc, w, up, dn, shadow=False, ss=4)
    return rgb, msk, ox, oy

def render(out_dir, src_dir, only=None):
    """Re-render every fleet vehicle from its GLB/glTF model (tools/fleet_mesh.py) with the game's
    lighting, into the same sheets and fleet.json that prep() writes (marked 'rendered')."""
    global _RM
    import glob, multiprocessing as mp
    from PIL import Image
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import fleet_mesh
    old = load(out_dir) if os.path.exists(os.path.join(out_dir, 'fleet.json')) else {'slots': []}
    olds = {sl['slot']: sl for sl in old['slots']}
    meta = {'slots': [], 'elev': ELEV, 'angles': CAR_ANGLES, 'rendered': True}
    for name, vid in SLOTS:
        v = olds[name]                      # names, sizes and sheet file from the prepared fleet.json
        if only and vid not in only and name in olds:
            meta['slots'].append(olds[name]); continue
        path = sorted(glob.glob(os.path.join(src_dir, 'models', '%02d-*' % vid, '*.gl*')))[0]
        _RM = fleet_mesh.FleetMesh(path, vid)
        with mp.Pool(int(os.environ.get('JOBS', os.cpu_count() or 4))) as pool:
            frames = pool.map(_render_one, [(lv, i, yaw) for lv, i, yaw, j in headings()], chunksize=1)
        SW = 512; x = y = rh = 0; rects = []
        for rgb, m, ox, oy in frames:
            h, w = m.shape
            if x + w > SW: x, y, rh = 0, y + rh + 1, 0
            rects.append((x, y, w, h, ox, oy)); x += w + 1; rh = max(rh, h)
        SH = y + rh
        sheet = np.zeros((SH, SW, 3), np.float32); msk = np.zeros((SH, SW), bool)
        for (x, y, w, h, ox, oy), (rgb, m, _, _) in zip(rects, frames):
            sheet[y:y + h, x:x + w][m] = rgb[m]; msk[y:y + h, x:x + w] |= m
        im = Image.fromarray((np.clip(sheet, 0, 1) * 255 + 0.5).astype(np.uint8), 'RGB')
        q = im.quantize(255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        idx = np.asarray(q).astype(np.uint8) + 1; idx[~msk] = 0
        pal = [0, 0, 0] + q.getpalette()[:255 * 3]
        out = Image.fromarray(idx, 'P'); out.putpalette(pal + [0] * (768 - len(pal)))
        fn = v['sheet']
        out.save(os.path.join(out_dir, fn), optimize=True, transparency=0)
        meta['slots'].append({'slot': name, 'id': vid, 'vehicle': v['vehicle'], 'category': v.get('category', ''),
                              'dims_m': v['dims_m'], 'sheet': fn, 'rects': rects})
        print(name, vid, v['vehicle'], len(_RM.tris), 'tris, sheet', SW, 'x', SH, flush=True)
        json.dump(meta, open(os.path.join(out_dir, 'fleet.json.part'), 'w'), indent=0)
    json.dump(meta, open(os.path.join(out_dir, 'fleet.json'), 'w'), indent=0)
    if os.path.exists(os.path.join(out_dir, 'fleet.json.part')): os.remove(os.path.join(out_dir, 'fleet.json.part'))

RENDERED = {}
REND_SAT = float(os.environ.get('FLEET_SAT', '1.6'))
def load(art_dir):
    m = json.load(open(os.path.join(art_dir, 'fleet.json')))
    RENDERED[art_dir] = bool(m.get('rendered'))     # sheets from render(): already lit like the game, no grade
    return m

def body_w(slot):
    return slot['dims_m'][0] * 0.92              # the listed width includes the mirrors

def shadow(w, h, ox, oy, s, e_deg, yaw, L, Wb):
    """ground shadow masks under the car (no sun direction: a soft dithered rim round a solid core)"""
    yy, xx = np.mgrid[0:h, 0:w]
    sx = (xx + ox + 0.5) * s
    depth = -(yy + oy + 0.5) * s / math.sin(math.radians(e_deg))
    f = -sx * math.sin(yaw) + depth * math.cos(yaw)
    l = sx * math.cos(yaw) + depth * math.sin(yaw)
    def box(gl, gw, r):
        qx = np.maximum(np.abs(f) - (gl / 2 - r), 0); qy = np.maximum(np.abs(l) - (gw / 2 - r), 0)
        return qx * qx + qy * qy <= r * r
    core = box(L - 0.30, Wb - 0.25, 0.35)
    soft = box(L + 0.25, Wb + 0.30, 0.5)
    return core, soft

# colour grade so the studio-lit renders sit with the game's punchy photo-textured streets (owner: the cars
# looked bland): more saturation and contrast, a touch warmer. Applied to each vehicle's 255-colour palette.
GRADE_SAT, GRADE_CON, GRADE_PIVOT, GRADE_WARM = 1.45, 1.06, 0.42, 0.03
KNEE, ROLL = 0.55, 0.22        # highlight shoulder (owner: softer highlights): brightness 1.0 ends at about 0.74, the buildings' top

# Unpainted renders in the source fleet (flat grey, clay-like): give them paint, by slot name
PAINT = {'CAR_HATCH_WHITE': ((0.46, 0.62, 0.78), 0.15, 1.0, 0.30, 0.55),     # paint, max saturation repainted,
         'CAR_TUNER_GREEN': ((0.16, 0.34, 0.74), 0.40, 1.45, 0.05, 0.25)}     # gamma, light range painted
LSD_T = 0.25                   # shading contrast every car is brought up to (brightness std. dev.)

def even(pal, counts, slot):
    """Make the fleet look homogeneous: paint the clay-grey renders, and raise the shading
    contrast of flat-looking cars to LSD_T (cars already above it are left alone)."""
    c = np.asarray(pal, np.float32).copy()
    W = np.array((0.30, 0.59, 0.11), np.float32)
    w = counts.astype(np.float32); w[0] = 0; w /= max(w.sum(), 1)
    L = c @ W
    if slot in PAINT:
        P, smax, gam, lo, hi = PAINT[slot]; P = np.array(P, np.float32); Lp = float(P @ W)
        sat = c.max(1) - c.min(1)
        if gam != 1.0:                       # deepen a washed-out render: darker glass and shade
            Lg = L ** gam / max(L.max(), 1e-3) ** (gam - 1)
            c = c * (Lg / np.maximum(L, 1e-4))[:, None]; L = Lg
        a = np.clip((L - lo) / (hi - lo), 0, 1) * np.clip(1 - sat / smax, 0, 1)
        tgt = np.clip(P[None, :] * (L / Lp)[:, None], 0, 1)
        c = c + (tgt - c) * a[:, None]
        L = c @ W
    mu = float((L * w).sum()); sd = float(np.sqrt(((L - mu) ** 2 * w).sum()))
    k = min(max(LSD_T / max(sd, 1e-3), 1.0), 1.4)
    Ln = np.clip(mu + (L - mu) * k, 0.02, 1.2)
    return np.clip(c * (Ln / np.maximum(L, 1e-4))[:, None], 0, 1.2)

# Glass and paint from the part maps (tools/fleet_mask.py), then one grade toward the game palette
GLASS = np.array((0.075, 0.095, 0.115), np.float32)    # every car's windows: one dark blue-grey tint
GLASS_REFL = np.array((0.50, 0.57, 0.65), np.float32)  # ... with the Codex reflections kept, cooled and softened
P_SAT, P_WARM = 1.12, 0.02
PAINT_FROM_MODEL = os.environ.get('FLEET_MODEL_PAINT', '0') == '1'   # 0: the Codex paint stays as rendered (owner: model colours looked flat)
# fun colours that sit with the game's palette (sRGB paint at the median brightness), by fleet id.
# Kept as rendered: the emergency vehicles, the taxis, the story's white van (9) and black car (15),
# and a few cars already in a strong colour; some everyday cars stay white or dark so traffic looks real.
PALETTE = {'red': (0.74, 0.15, 0.12), 'yellow': (0.96, 0.78, 0.12), 'green': (0.16, 0.54, 0.22),
           'lime': (0.50, 0.76, 0.18), 'blue': (0.13, 0.34, 0.82), 'sky': (0.42, 0.68, 0.92),
           'orange': (0.97, 0.46, 0.09), 'purple': (0.48, 0.22, 0.66), 'teal': (0.08, 0.58, 0.60)}
PAL_SAT = float(os.environ.get('FLEET_PAL_SAT', '0.70'))
RECOLOR = {} if os.environ.get('FLEET_RECOLOR', '1') == '0' else {
    28: ('green', 0.42, 0.27), 10: 'blue', 31: 'blue', 35: 'yellow', 33: 'red', 27: 'red', 29: 'green',
    25: 'orange', 16: 'green', 18: 'red', 19: 'red', 24: 'blue', 12: 'yellow', 14: 'red'}
# v2.2 (owner: compare every car with its real counterpart): the Countach in its classic red, the Civic
# Type R in a real Type R blue (it was yellow), the Hellcat in red (its faded salmon came out rust brown)
# a repaint's brightness at the median, per hue: yellow and orange are light colours (the native yellow
# Chevelle reads 0.71, the orange Charger 0.45); at RECOL_L they came out mustard and brown
RECOL_LH = {'yellow': 0.62, 'orange': 0.46}
KEEP_PAINT = {1, 2, 3, 4, 5, 7, 11, 36, 37}   # 5 ambulance livery, 7 the VW bus's white top (the tone pass tinted both toward the body colour)          # the owner's favourites (SWAT van, taxi, off-roader) and the police cars (two-tone: the tone pass greyed the white): paint exactly as Codex drew it
IMG_GLASS = set()                  # windows taken from the render itself (unsaturated pixels near the model's glass), where a model's glass is offset
HUE = {11: 'blue'}                 # keep the render's shading and stripes, palette hue (the pony coupe was purple-blue)
HUE_SAT = 0.80
TONE_SD = float(os.environ.get('FLEET_TONE_SD', '0.42'))     # shading spread flat cars are brought up to (the taxi has 0.45)
TONE_KMAX = 2.6
TONE_H = float(os.environ.get('FLEET_TONE_H', '0.40'))       # highlights roll off toward 1.4x the body's median brightness
RECOL_L = float(os.environ.get('FLEET_RECOL_L', '0.34'))     # a repaint's brightness at the median (the taxi's yellow reads at about this depth)
PUNCH = float(os.environ.get('FLEET_PUNCH', '1.3'))
PUNCH_SAT = float(os.environ.get('FLEET_PUNCH_SAT', '1.08'))
CC_SAT = float(os.environ.get('FLEET_CC_SAT', '0.35'))
CC_TINT = float(os.environ.get('FLEET_CC_TINT', '0.65'))
CC_ENV_MAX = float(os.environ.get('FLEET_CC_ENV_MAX', '0.85'))   # the sky is no brighter than white paint in the mirror
CC_AMAX = float(os.environ.get('FLEET_CC_AMAX', '0.2'))
CC_MIN = float(os.environ.get('FLEET_CC_MIN', '0.08'))
CC_K = float(os.environ.get('FLEET_CC_K', '0.8'))
CC_GAIN = float(os.environ.get('FLEET_CC_GAIN', '0.8'))
MISMATCH = float(os.environ.get('FLEET_MISMATCH', '0.20'))   # paint colour farther than this from the render keeps the render's colour
SHADE_SD = 0.30                                        # spread of paint shading, the same on every car

def restyle(rgb, msk, parts, alb, refl=None, recol=None, keep=False, img_glass=False, hue=None):
    """parts: 0 empty, else renderer material id + 1 (1 paint, 2 glass, ...); alb: the model's sRGB albedo.
    Paint keeps the Codex shading (brightness relative to the car's median paint brightness) on the
    model's own paint colour; glass gets one shared tint; then highlights roll off (KNEE/ROLL),
    saturation and warmth are nudged toward the buildings' palette."""
    Wl = np.array((0.30, 0.59, 0.11), np.float32)
    L = rgb @ Wl
    out = rgb.copy()
    paint = msk & (parts == 1) & ((alb.max(-1) > 0) | (not PAINT_FROM_MODEL))
    if paint.sum() > 50 and PAINT_FROM_MODEL:
        shade = L / max(float(np.median(L[paint])), 1e-3)
        # the same light on every car: smooth the grain out of the Codex shading (3x3, paint only),
        # then bring its spread to one target (flat renders get more form, harsh ones less)
        pm = paint.astype(np.float32); sp = shade * pm
        box = lambda a: sum(np.roll(np.roll(a, dy, 0), dx, 1) for dy in (-1, 0, 1) for dx in (-1, 0, 1))
        sm = box(sp) / np.maximum(box(pm), 1e-6)
        sd = float(np.std(sm[paint]))
        k = min(max(SHADE_SD / max(sd, 1e-3), 0.6), 1.8)
        sm = 1 + (sm - 1) * k
        # the model's paint colour, 3x3 median over paint pixels: weathering specks and stray texels go
        st = np.stack([np.roll(np.roll(np.where(paint[..., None], alb, np.nan), dy, 0), dx, 1) for dy in (-1, 0, 1) for dx in (-1, 0, 1)])
        with np.errstate(all='ignore'):
            am = np.nanmedian(st, 0)
        am = np.where(np.isfinite(am), am, alb)
        new = am * np.clip(sm, 0.15, 2.0)[..., None]
        # where the model's colour disagrees with the Codex render (liveries, stripes, UV mix-ups, dirty
        # textures), the render wins: compare both colours with the shading taken out, each scaled to its median
        raw = box(shade * pm) / np.maximum(box(pm), 1e-6)
        est = rgb / np.maximum(raw, 0.05)[..., None]
        e1 = est / max(float(np.median(est[paint] @ Wl)), 1e-3)
        e2 = am / max(float(np.median(am[paint] @ Wl)), 1e-3)
        bad = np.linalg.norm(e1 - e2, axis=-1) > MISMATCH
        new = np.where(bad[..., None], rgb, new)
        out[paint] = new[paint]
    if paint.sum() > 50 and not PAINT_FROM_MODEL and not keep:
        # one tone curve for the paint, toward the cars the owner liked best (the textured SWAT van, taxi
        # and off-roader): flat renders get deeper shade, bright panels roll off so no roof or door goes
        # white; a repaint takes the curve's shading on its own colour (stripes and black parts stay)
        med = max(float(np.median(L[paint])), 1e-3)
        sr = L / med
        body = paint & (sr > 0.25)
        sd = float(np.std(sr[body])) if body.any() else TONE_SD
        k = min(max(TONE_SD / max(sd, 1e-3), 1.0), TONE_KMAX)
        lo = np.maximum(1 - (1 - sr) * k, sr * 0.35)
        hi = 1 + TONE_H * np.tanh((sr - 1) * k / TONE_H)
        st = np.where(sr < 1, lo, hi)
        if recol is not None:
            name, ps, rl = recol if isinstance(recol, tuple) else (recol, PAL_SAT, RECOL_LH.get(recol, RECOL_L))
            T = np.array(PALETTE[name], np.float32)
            T = float(T @ Wl) + (T - float(T @ Wl)) * ps
            T = T * (rl / max(float(T @ Wl), 1e-3))
            new = T[None, None] * st[..., None]
            w = np.clip((sr - 0.15) / 0.15, 0, 1)[..., None]
            cp = rgb * (st / np.maximum(sr, 1e-3))[..., None] * (1 - w) + new * w
        else:
            cp = rgb * (st / np.maximum(sr, 1e-3))[..., None]
            # grey glare on a coloured car takes on its paint colour (the green classic's grey patches)
            sat_ = cp.max(-1) - cp.min(-1)
            bs = body & (sat_ > 0.10)
            if bs.sum() > 0.3 * max(body.sum(), 1):
                B = np.median(cp[bs], 0); Bl = max(float(B @ Wl), 1e-3)
                lc = (cp @ Wl)[..., None]
                tgt = np.clip(B[None, None] * (lc / Bl), 0, 1.2)
                a_ = (np.clip((sr - 0.9) / 0.4, 0, 1) * np.clip(1 - sat_ / 0.12, 0, 1))[..., None] * 0.85
                cp = cp + (tgt - cp) * a_
        out[paint] = cp[paint]
    glass = msk & (parts == 2)
    if img_glass:
        # the model's windows don't line up with this car's render: take the window shapes from the render
        # itself, the unsaturated pixels on or within 2 px of the model's glass (saturated ones are body)
        reg = glass.copy()
        for _ in range(2):
            reg = reg | np.roll(reg, 1, 0) | np.roll(reg, -1, 0) | np.roll(reg, 1, 1) | np.roll(reg, -1, 1)
        sat0 = rgb.max(-1) - rgb.min(-1)
        glass = msk & reg & (parts != 3) & (parts != 4) & (sat0 < 0.14)
    if hue is not None:
        # keep the render's shading and stripes, turn its paint hue to one of the palette's (same brightness
        # and colour strength): chroma direction replaced, magnitude kept
        T = np.array(PALETTE[hue], np.float32); d = T - float(T @ Wl); d = d / max(float(np.linalg.norm(d)), 1e-3)
        Lp = out @ Wl; ch = out - Lp[..., None]; mag = np.linalg.norm(ch, axis=-1)
        sel = msk & ~glass & (mag > 0.08) & ((parts == 1) | (parts == 2))
        m0 = float(np.median(mag[sel])) if sel.any() else 0.0
        # every paint pixel brighter than the dark stripes: palette hue, and colour strength at least a
        # share of the body's that grows with brightness (sky glare on the roof and boot lid turns blue,
        # not white); the brightest panels are pulled down
        stripe = (alb @ Wl < 0.12) & (alb.max(-1) > 0) & (alb.max(-1) - alb.min(-1) < 0.08)   # the model's own colours: black (grey, not blue) stripes
        pp = msk & ~glass & ~stripe & ((parts == 1) | (parts == 2)) & ((mag > 0.08) | (Lp > 0.25))
        sp_ = msk & stripe & (parts == 1)
        out[sp_] = (np.minimum(Lp, 0.30)[..., None] * np.ones(3, np.float32))[sp_]   # stripes stay dark grey, whatever the glare
        Ln = np.where(Lp > 0.38, 0.38 + (Lp - 0.38) * 0.40, Lp)
        mn = np.maximum(mag * HUE_SAT, m0 * HUE_SAT * 0.85 * np.clip((Lp - 0.25) / 0.25, 0, 1))
        out[pp] = (Ln[..., None] + d[None, None] * mn[..., None])[pp]
    if glass.any():
        # Use the baked environment reflection to separate the sky-facing
        # panes from the dark trim. Preserve contrast from the source render.
        value = np.clip(L[glass] - float(np.median(L[glass])), -0.05, 0.45)
        if refl is not None:
            value += np.clip((refl[glass,:3] @ Wl) * .42, 0, .30)
        out[glass] = GLASS + value[:,None] * GLASS_REFL
    Lo = out @ Wl
    Ln = np.where(Lo > KNEE, KNEE + ROLL * (1 - np.exp(-(Lo - KNEE) / ROLL)), Lo)
    out = out * (Ln / np.maximum(Lo, 1e-4))[..., None]
    lum = (out @ Wl)[..., None]
    out = lum + (out - lum) * P_SAT
    out = out * np.array((1 + P_WARM, 1.0, 1 - P_WARM), np.float32)
    return np.clip(out, 0, 1)

def tame(pal, counts):
    """Calm the atlas renders' glare (owner: too many highlights, the cars end up looking white).
    The white sky reflections on a coloured car take on its paint colour, then every colour's
    brightness rolls off smoothly above KNEE (buildings top out near 0.74)."""
    c = np.asarray(pal, np.float32).copy()
    W = np.array((0.30, 0.59, 0.11), np.float32)
    L = c @ W
    sat = c.max(1) - c.min(1)
    w = counts.astype(np.float32); w[0] = 0
    body = (sat > 0.15) & (L > 0.12) & (L < 0.8)
    if w[body].sum() > 0.25 * w.sum():                    # a coloured car: its paint colour
        B = (c[body] * w[body, None]).sum(0) / w[body].sum()
        Lb = float(B @ W)
        tgt = np.clip(B[None, :] * (L / max(Lb, 1e-3))[:, None], 0, 1)
        a = 0.5 * np.clip((L - 0.6) / 0.3, 0, 1) * np.clip(1 - sat / 0.12, 0, 1)
        c = c + (tgt - c) * a[:, None]
        L = c @ W
    Ln = np.where(L > KNEE, KNEE + ROLL * (1 - np.exp(-(L - KNEE) / ROLL)), L)
    c = c * (Ln / np.maximum(L, 1e-4))[:, None]
    return np.clip(c, 0, 1)
def grade(c):
    c = np.asarray(c, np.float32)
    lum = (c * np.array((0.30, 0.59, 0.11), np.float32)).sum(-1, keepdims=True)
    c = lum + (c - lum) * GRADE_SAT
    c = GRADE_PIVOT + (c - GRADE_PIVOT) * GRADE_CON
    c = c * np.array((1 + GRADE_WARM, 1.0, 1 - GRADE_WARM), np.float32)
    return np.clip(c, 0, 1)

def keep_attached(m):
    """drop loose specks the atlas renders left beside a car (pieces more than 2 px from the body)"""
    h, w = m.shape
    if not m.any(): return m
    seed = np.zeros_like(m); seed[h // 4:h - h // 4, w // 4:w - w // 4] = True
    cur = m & seed
    if not cur.any(): return m
    while True:
        g = cur.copy()
        for dy in (-2, -1, 0, 1, 2):
            for dx in (-2, -1, 0, 1, 2):
                g |= np.roll(np.roll(cur, dy, 0), dx, 1)
        g &= m
        if (g == cur).all(): return cur
        cur = g

# The source materials for these cars share one ID for lamps and windows.
# Lens centres in metres above ground, inset from bumper, lateral distance,
# half width and half height. Project using the same axes as shadow().
LENSES = {
    #       rear                          front
    32: ((.68,.10,.54,.24,.10), (.66,.24,.61,.19,.14)),
    24: ((.76,.15,.69,.26,.10), (.57,.25,.70,.29,.14)),
    39: ((.96,.10,.85,.16,.27), (.98,.18,.81,.23,.21)),
}

def finish_car(rgb, parts, slot, ox, oy, s, e, yaw):
    """Separate low lamp lenses from cabin glass in the three problem models."""
    h, w = parts.shape
    yy, xx = np.mgrid[:h,:w]
    sx, sy = (xx+ox+.5)*s, -(yy+oy+.5)*s
    sn, cs = math.sin(yaw), math.cos(yaw)
    se, ce = math.sin(math.radians(e)), math.cos(math.radians(e))
    rear = cs > 0
    z, inset, lateral, hw, hh = LENSES[slot['id']][0 if rear else 1]
    forward = (slot['dims_m'][2]/2 - inset) * (-1 if rear else 1)
    glass = parts == 2
    if slot['id'] == 32:
        # Reflect a strip of sky across the upper cabin. Project in metres
        # so the highlight scales with the different elevation sheets.
        pane = glass & (sy > .91*ce - .75*se)
        band = sx + .65*sy
        shine = np.clip(1 - abs(band - .55)/.19, 0, 1)
        sky = np.clip((sy - .84*ce + .7*se)*.48, 0, .22)
        rgb[pane] = np.clip(rgb[pane] + (sky + .16*shine)[pane,None] *
                            np.array([.53, .81, 1.0]), 0, 1)
    if slot['id'] == 39 and sn > .3:
        # The pickup labels both the rubber and the alloy hubs as tyre.
        # Bring out existing spokes inside the projected rim, leaving the
        # tread and arch trim dark at all four camera elevations.
        for axle in (-1.56, 1.68):
            lat = -.94
            x = (sx - (lat*cs - axle*sn)) / sn
            y = (sy - (.42*ce + (axle*cs + lat*sn)*se) + x*cs*se) / ce
            hub = (parts == 3) & (x*x + y*y < .255**2)
            rgb[hub] = np.minimum(.74, rgb[hub]*2.4+.045)
    for lat in (-lateral,lateral):
        if abs(cs) < .15 or (lat*sn > 0 and abs(cs) < .70):
            continue
        dx = sx - (lat*cs - forward*sn)
        dy = sy - (z*ce + (forward*cs + lat*sn)*se)
        lens = glass & (abs(dx) <= hw) & (abs(dy) <= hh)
        rgb[lens] = (.74,.055,.055) if rear else (.68,.78,.87)
        rgb[lens & (dy > .015)] = (1,.21,.10) if rear else (.96,.96,.88)

def detail_scale(level, heading):
    """Finer grid around the chase view and approaching traffic."""
    scale = ELEV[level][1]
    if level < 2 and (heading <= 5 or heading >= 30):
        return (.035, .040)[level]
    return scale

def detail_body(rgb, mask, ox, oy, ratio):
    """Reconstruct on the new grid around the axle origin. Premultiply to
    avoid dark fringes, then lift local contrast on trim and lamp edges."""
    from PIL import Image
    h, w = mask.shape
    x0, y0 = math.floor(ox*ratio), math.floor(oy*ratio)
    size = (math.ceil((ox+w)*ratio)-x0, math.ceil((oy+h)*ratio)-y0)
    matrix = (1/ratio, 0, x0/ratio-ox, 0, 1/ratio, y0/ratio-oy)
    def sample(a):
        return np.asarray(Image.fromarray(a.astype(np.float32)).transform(
            size, Image.Transform.AFFINE, matrix, Image.Resampling.BICUBIC))
    alpha = sample(mask)
    body = np.stack([sample(c*mask) for c in rgb.transpose(2,0,1)], axis=-1)
    body /= np.maximum(.35, alpha)[...,None]
    padded = np.pad(body, ((1,1),(1,1),(0,0)), mode='edge')
    blur = (padded[1:-1,:-2] + padded[1:-1,2:] + padded[:-2,1:-1] + padded[2:,1:-1])*.25
    body += np.clip((body-blur)*.36, -.055, .055) * (alpha > .95)[...,None]
    return body.clip(0,1), alpha >= .5, x0, y0

def frames(art_dir, slot):
    """(rgb, mask, smask, ox, oy, upx) for every stored frame of one car set, in the game's order"""
    from PIL import Image
    im = Image.open(os.path.join(art_dir, slot['sheet']))
    idx = np.asarray(im)
    pal = np.array(im.getpalette()[:768], np.float32).reshape(-1, 3) / 255.0
    if RENDERED.get(art_dir) and os.environ.get('FLEET_GRADE', '1') != '0':
        lum = (pal * np.array((0.30, 0.59, 0.11), np.float32)).sum(-1, keepdims=True)
        pal = np.clip(lum + (pal - lum) * REND_SAT, 0, 1)      # one saturation lift for every rendered car
    elif os.environ.get('FLEET_GRADE', '1') != '0' and not slot.get('parts'):
        cnt = np.bincount(idx.ravel(), minlength=len(pal))[:len(pal)]
        pal = grade(tame(even(pal, cnt, slot['slot']), cnt))
    sheet = pal[idx]
    use_parts = slot.get('parts') and os.environ.get('FLEET_GRADE', '1') != '0'
    if use_parts:
        parts = np.asarray(Image.open(os.path.join(art_dir, slot['parts'])))
        alb = np.asarray(Image.open(os.path.join(art_dir, slot['alb'])).convert('RGB'), np.float32) / 255.0
        refl = None
        if slot.get('refl') and os.path.exists(os.path.join(art_dir, slot['refl'])):
            refl = np.asarray(Image.open(os.path.join(art_dir, slot['refl'])).convert('RGBA'), np.float32) / 255.0
        sheet = restyle(sheet, idx > 0, parts, alb, refl, RECOLOR.get(slot['id']), slot['id'] in KEEP_PAINT, slot['id'] in IMG_GLASS, HUE.get(slot['id']))
        if slot['id'] in LENSES and refl is not None:
            # Retain the base paint hue in shade. Mix in the panorama only
            # where the panel normal reflects bright sky towards the camera.
            paint = parts == 1
            sky = np.clip((refl[paint,1:2] - .27) * 1.35, 0, .32)
            sheet[paint] += sky * (np.array([.72,.83,.96]) - sheet[paint])
            if slot['id'] == 24:
                rims = parts == 4
                sheet[rims] = np.minimum(sheet[rims]*1.65, .80)
    W_m, H_m, L_m = slot['dims_m']
    out = []
    for (lv, i, yaw, j), (x, y, w, h, ox, oy) in zip(headings(), slot['rects']):
        e, s = ELEV[lv]
        ix = idx[y:y + h, x:x + w]
        m = keep_attached(ix > 0)
        ix = np.where(m, ix, 0)
        rgb = sheet[y:y + h, x:x + w]
        if use_parts and slot['id'] in LENSES:
            finish_car(rgb, parts[y:y+h, x:x+w], slot, ox, oy, s, e, yaw)
        scale = detail_scale(lv, i)
        if scale != s:
            rgb, m, ox, oy = detail_body(rgb, m, ox, oy, s/scale)
            h, w = m.shape
            s = scale
        # grow the box so the shadow fits round the body
        g = int(math.ceil(0.6 / s)) + 2
        H2, W2 = h + 2 * g, w + 2 * g
        rgb2 = np.zeros((H2, W2, 3), np.float32); rgb2[g:g + h, g:g + w] = rgb
        m2 = np.zeros((H2, W2), bool); m2[g:g + h, g:g + w] = m
        core, soft = shadow(W2, H2, ox - g, oy - g, s, e, yaw, L_m, body_w(slot))
        yy, xx = np.mgrid[0:H2, 0:W2]
        smask = ((soft & (((xx + yy) & 1) == 0)) | core) & ~m2
        any_ = m2 | smask
        ys, xs = np.nonzero(any_)
        y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        out.append((rgb2[y0:y1, x0:x1], m2[y0:y1, x0:x1], smask[y0:y1, x0:x1],
                    int(ox - g + x0), int(oy - g + y0), int(round(s * 16 * 256))))
    return out

def dims(slot):
    """(half length, half width) in 1/16 m, as make_assets.py writes car_dims"""
    W_m, H_m, L_m = slot['dims_m']
    return (int(round((L_m / 2 - 0.05) * 16)), int(round(body_w(slot) / 2 * 16)))

def lamps(slot):
    """front lamp height, rear lamp height, front and rear half spacing, roof height (1/16 m)"""
    W_m, H_m, L_m = slot['dims_m']
    Wb = body_w(slot)
    fh = min(1.0, 0.33 * H_m + 0.15)
    q = lambda v: int(round(v * 16))
    if slot['id'] in LENSES:
        back, front = LENSES[slot['id']]
        return [q(front[0]), q(back[0]), q(front[2]), q(back[2]), q(H_m)]
    return [q(fh), q(min(fh + 0.10, 1.15)), q(0.36 * Wb), q(0.37 * Wb), q(H_m)]

if __name__ == '__main__':
    if len(sys.argv) >= 4 and sys.argv[1] == 'prep':
        prep(sys.argv[2], sys.argv[3:])
    elif len(sys.argv) >= 4 and sys.argv[1] == 'render':          # render out_dir models_dir [vehicle ids]
        render(sys.argv[2], sys.argv[3], set(int(a) for a in sys.argv[4:]) or None)
    else:
        print(__doc__ or 'usage: fleet.py prep out_dir atlas_dir...')
