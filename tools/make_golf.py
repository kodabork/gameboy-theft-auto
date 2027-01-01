# Gull Island Golf Links: the 9-hole course layout (owner's request: 9 holes first).
# The course lives inside the map's 'golf' park (gen_map.PARKS) but is laid out in its own playing
# space, MAP_SCALE larger than the map draws it (the park is about 500 x 360 m; nine real holes need
# about twice that). Course frame: metres, u along the park's long axis (east), v across it (south),
# origin at the park's centre.
# Usage: python3 tools/make_golf.py build/golf [src/golf_course.h]   (preview.png and course.json; the game's course data)
import math, json, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

MAP_SCALE = 0.6               # map metres per course metre
PARK_C = (468.0, 2472.0)      # map position of the course origin (fitted inside the park's ring road)
PARK_ROT = -0.2

# per hole: par, tee, the fairway's centre line (tee to green, with dogleg points), green centre and
# radius, bunkers (centre, rx, ry), water (polygon). Course metres.
HOLES = [
    dict(par=4, line=[(285, -70), (60, -120), (-125, -160)], green=11,
         bunkers=[((-108, -140), 7, 4), ((-140, -175), 6, 4), ((70, -100), 9, 5)]),
    dict(par=3, line=[(-170, -185), (-295, -60)], green=10,
         bunkers=[((-280, -80), 7, 4), ((-305, -45), 5, 4)]),
    dict(par=4, line=[(-315, 5), (-250, 135), (-85, 190)], green=11,
         bunkers=[((-235, 160), 10, 5), ((-70, 210), 6, 4)]),
    dict(par=3, line=[(-35, 205), (115, 165)], green=10,
         bunkers=[((100, 185), 6, 4)]),
    dict(par=5, line=[(170, 155), (50, 80), (-130, 60), (-235, -5)], green=12,
         bunkers=[((-35, 85), 12, 5), ((-250, 15), 7, 4), ((-215, -25), 6, 4)]),
    dict(par=3, line=[(-210, -60), (-85, -60)], green=10,
         bunkers=[((-75, -40), 6, 4), ((-98, -78), 5, 3)]),
    dict(par=4, line=[(-40, -30), (130, -30), (235, 15)], green=11,
         bunkers=[((120, -48), 9, 4), ((250, 0), 6, 4)]),
    dict(par=3, line=[(255, 60), (250, 160)], green=10,
         bunkers=[((232, 160), 5, 4)]),
    dict(par=4, line=[(205, 200), (330, 140), (335, 20)], green=11,
         bunkers=[((350, 40), 6, 4), ((310, 110), 8, 4)]),
]
WATER = [   # ponds in play: (centre, rx, ry, angle)
    ((-130, -62), 17, 13, 0.0),         # in front of the 6th green: a carry from the tee
    ((252, 112), 17, 12, 0.1),          # across the 8th, short of the green
    ((-212, 112), 20, 11, 0.5),         # inside the 3rd's dogleg: cut the corner over it
]
FAIRWAY_W = 30
CLUBHOUSE = (330, -40)

def to_map(u, v):
    c, s = math.cos(PARK_ROT), math.sin(PARK_ROT)
    return PARK_C[0] + (u * c - v * s) * MAP_SCALE, PARK_C[1] + (u * s + v * c) * MAP_SCALE

def to_course(x, y):
    c, s = math.cos(-PARK_ROT), math.sin(-PARK_ROT)
    dx, dy = x - PARK_C[0], y - PARK_C[1]
    return (dx * c - dy * s) / MAP_SCALE, (dx * s + dy * c) / MAP_SCALE

def park_poly(mp=None):
    """the park's outline in course metres (mp: the map outline; gen_map passes its own, since importing
    gen_map from inside its own run would start it again)"""
    if mp is None:
        sys.path.insert(0, os.path.dirname(__file__))
        import gen_map
        mp = gen_map.PARKS['golf']
    c, s = math.cos(-PARK_ROT), math.sin(-PARK_ROT)
    out = []
    for x, y in mp:
        dx, dy = x - PARK_C[0], y - PARK_C[1]
        out.append(((dx * c - dy * s) / MAP_SCALE, (dx * s + dy * c) / MAP_SCALE))
    return out

def seg_dist(P, a, b):
    a, b = np.array(a, float), np.array(b, float)
    d = b - a; t = np.clip(((P - a) @ d) / max(d @ d, 1e-9), 0, 1)
    return np.linalg.norm(P - (a + t[..., None] * d), axis=-1)

def length(line):
    return sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(line[:-1], line[1:]))

# surface codes
OUT, ROUGH, FAIR, GREEN, TEE, SAND, WATER_, TREE, HOUSE = range(9)
COL = {OUT: (70, 110, 60), ROUGH: (64, 128, 52), FAIR: (104, 172, 70), GREEN: (128, 200, 92), TEE: (118, 186, 80),
       SAND: (226, 210, 150), WATER_: (60, 120, 190), TREE: (34, 80, 34), HOUSE: (150, 110, 80)}

def build(px=0.5, mp=None, owners=False):
    poly = park_poly(mp)
    P = np.array(poly)
    u0, v0 = P.min(0) - 10; u1, v1 = P.max(0) + 10
    W, H = int((u1 - u0) / px), int((v1 - v0) / px)
    uu, vv = np.meshgrid(u0 + (np.arange(W) + 0.5) * px, v0 + (np.arange(H) + 0.5) * px)
    Q = np.stack([uu, vv], -1)
    mk = Image.new('L', (W, H), 0)
    ImageDraw.Draw(mk).polygon([((u - u0) / px, (v - v0) / px) for u, v in poly], fill=1)
    inpark = np.asarray(mk) > 0
    S = np.full((H, W), OUT, np.uint8); S[inpark] = ROUGH
    rng = np.random.default_rng(7)
    near = np.full((H, W), 1e9)
    owner = np.zeros_like(S)
    def paint(mask, material):
        S[mask] = material
        owner[mask] = number
    for number, h in enumerate(HOLES, 1):
        line = h['line']
        d = np.min([seg_dist(Q, a, b) for a, b in zip(line[:-1], line[1:])], 0)
        near = np.minimum(near, d)
        # Leave a short collar of rough beyond the tee, then open into the landing area.
        if owners or h['par'] > 3:
            L = length(line); start = 0.28 * L if h['par'] == 4 else 0.22 * L
            along = np.zeros((H, W)); acc = 0; best = np.full((H, W), 1e9)
            for a, b in zip(line[:-1], line[1:]):
                ds = seg_dist(Q, a, b); dd = np.array(b) - np.array(a); sl = math.hypot(*dd)
                t = np.clip(((Q - np.array(a)) @ dd) / max(sl * sl, 1e-9), 0, 1)
                m = ds < best; best = np.where(m, ds, best); along = np.where(m, acc + t * sl, along); acc += sl
            w = FAIRWAY_W / 2 * (1 + 0.12 * np.sin(along / 23.0))
            if owners:
                start = 8
                w *= np.clip(0.50 + along / 110, 0.55, 1)
                if h['par'] == 3: w *= 0.78
            paint(inpark & (best < w) & (along > start), FAIR)
        g = line[-1]
        paint(np.hypot(uu - g[0], vv - g[1]) < h['green'] + 6, FAIR)        # apron
        t = line[0]; tx, ty = np.array(line[1]) - np.array(t); tl = math.hypot(tx, ty); tx, ty = tx / tl, ty / tl
        lu = (uu - t[0]) * tx + (vv - t[1]) * ty; lv = -(uu - t[0]) * ty + (vv - t[1]) * tx
        paint((np.abs(lu) < 7) & (np.abs(lv) < 5), TEE)
    for number, h in enumerate(HOLES, 1):
        g = h['line'][-1]
        paint(np.hypot((uu - g[0]) / 1.0, (vv - g[1]) / 0.85) < h['green'], GREEN)
        for (cu, cv), rx, ry in h['bunkers']:
            paint(((uu - cu) / rx) ** 2 + ((vv - cv) / ry) ** 2 < 1, SAND)
    for (cu, cv), rx, ry, a in WATER:
        c, s = math.cos(a), math.sin(a); du, dv = uu - cu, vv - cv
        S[((du * c + dv * s) / rx) ** 2 + ((-du * s + dv * c) / ry) ** 2 < 1] = WATER_
    # clubhouse
    S[(np.abs(uu - CLUBHOUSE[0]) < 22) & (np.abs(vv - CLUBHOUSE[1]) < 14)] = HOUSE
    # trees: clumps in the rough away from play (at least 22 m from any hole's line)
    trees = []
    cand = rng.uniform([u0, v0], [u1, v1], (9000, 2))
    for cu, cv in cand:
        i, j = int((cv - v0) / px), int((cu - u0) / px)
        if not (0 <= i < H and 0 <= j < W) or S[i, j] != ROUGH: continue
        if near[i, j] < 24: continue
        if any(math.hypot(cu - a, cv - b) < 9 for a, b in trees[-60:]): continue
        trees.append((round(cu, 1), round(cv, 1)))
    result = poly, S, (u0, v0, px), trees
    return result + (owner,) if owners else result

def main(out):
    os.makedirs(out, exist_ok=True)
    poly, S, (u0, v0, px), trees = build()
    H, W = S.shape
    img = np.zeros((H, W, 3), np.uint8)
    for k, c in COL.items(): img[S == k] = c
    im = Image.fromarray(img)
    d = ImageDraw.Draw(im)
    P = lambda u, v: ((u - u0) / px, (v - v0) / px)
    for u, v in trees:
        x, y = P(u, v); r = 4 / px
        d.ellipse((x - r, y - r, x + r, y + r), fill=COL[TREE], outline=(20, 50, 20))
    try: font = ImageFont.truetype('DejaVuSans-Bold.ttf', 22)
    except OSError: font = ImageFont.load_default()
    info = []
    for n, h in enumerate(HOLES, 1):
        line = h['line']; L = length(line)
        for a, b in zip(line[:-1], line[1:]):
            d.line([P(*a), P(*b)], fill=(255, 255, 255), width=1)
        gx, gy = P(*line[-1]); d.line([(gx, gy), (gx, gy - 22)], fill=(250, 250, 250), width=2)
        d.polygon([(gx, gy - 22), (gx + 12, gy - 18), (gx, gy - 14)], fill=(220, 40, 40))
        tx, ty = P(*line[0]); d.ellipse((tx - 13, ty - 13, tx + 13, ty + 13), fill=(30, 30, 30))
        d.text((tx - 6, ty - 12), str(n), fill=(255, 255, 255), font=font)
        yd = round(L * 1.0936)
        info.append(dict(hole=n, par=h['par'], yards=yd, line=line, green=h['green'], bunkers=h['bunkers']))
    cx, cy = P(*CLUBHOUSE); d.text((cx - 50, cy - 10), 'CLUBHOUSE', fill=(255, 255, 255), font=ImageFont.truetype('DejaVuSans-Bold.ttf', 14) if font != ImageFont.load_default() else font)
    # scorecard strip
    card = Image.new('RGB', (im.width, 70), (245, 240, 225)); cd = ImageDraw.Draw(card)
    f2 = ImageFont.truetype('DejaVuSans-Bold.ttf', 16)
    cd.text((10, 8), 'HOLE', fill=(0, 0, 0), font=f2); cd.text((10, 28), 'PAR', fill=(0, 0, 0), font=f2); cd.text((10, 48), 'YARDS', fill=(0, 0, 0), font=f2)
    cw = (im.width - 100) // 10
    for i, h in enumerate(info):
        x = 90 + i * cw
        cd.text((x, 8), str(h['hole']), fill=(0, 0, 0), font=f2); cd.text((x, 28), str(h['par']), fill=(0, 0, 0), font=f2); cd.text((x, 48), str(h['yards']), fill=(0, 0, 0), font=f2)
    x = 90 + 9 * cw
    cd.text((x, 8), 'OUT', fill=(150, 0, 0), font=f2); cd.text((x, 28), str(sum(h['par'] for h in info)), fill=(150, 0, 0), font=f2)
    cd.text((x, 48), str(sum(h['yards'] for h in info)), fill=(150, 0, 0), font=f2)
    full = Image.new('RGB', (im.width, im.height + 70)); full.paste(im, (0, 0)); full.paste(card, (0, im.height))
    full.save(os.path.join(out, 'preview.png'))
    json.dump(dict(map_scale=MAP_SCALE, park_centre=PARK_C, park_rot=PARK_ROT, holes=info, water=WATER,
                   trees=trees, clubhouse=CLUBHOUSE), open(os.path.join(out, 'course.json'), 'w'))
    for h in info: print('hole %d  par %d  %d yd' % (h['hole'], h['par'], h['yards']))
    print('par', sum(h['par'] for h in info), 'yards', sum(h['yards'] for h in info), 'trees', len(trees))

# ------------------------------------------------------------------ the game's course data
GPX = 0.5                               # raster cell (m)
TILE = 8                                # raster tiles of 8 x 8 cells, identical tiles stored once
def emit(path):
    """src/golf_course.h: the raster (codes 0 out of bounds, 1 rough, 2 fairway, 3 green, 4 tee, 5 sand,
    6 water) in deduplicated 8 x 8 tiles of tagged cells, the holes, the green slopes and the trees.
    Out of bounds: outside the park, or past the ring road round the course (the road and beyond)."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import gen_map
    poly, S, (u0, v0, px), trees, owner = build(GPX, gen_map.PARKS['golf'], owners=True)
    H, W = S.shape
    code = np.zeros((H, W), np.uint8)
    for k, c in ((ROUGH, 1), (FAIR, 2), (GREEN, 3), (TEE, 4), (SAND, 5), (WATER_, 6)): code[S == k] = c
    # the ring road: cells within a road's asphalt and sidewalk are out of bounds, then keep only the
    # region round the course's middle (flood fill)
    uu, vv = np.meshgrid(u0 + (np.arange(W) + 0.5) * px, v0 + (np.arange(H) + 0.5) * px)
    c_, s_ = math.cos(PARK_ROT), math.sin(PARK_ROT)
    mx = PARK_C[0] + (uu * c_ - vv * s_) * MAP_SCALE; my = PARK_C[1] + (uu * s_ + vv * c_) * MAP_SCALE
    x0, x1, y0, y1 = mx.min() - 20, mx.max() + 20, my.min() - 20, my.max() + 20
    road = np.zeros((H, W), bool)
    for pts, cls in gen_map.roads:
        w = gen_map.W[cls] / 2 + 3.5
        for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
            if max(ax, bx) < x0 or min(ax, bx) > x1 or max(ay, by) < y0 or min(ay, by) > y1: continue
            L = math.hypot(bx - ax, by - ay)
            if L < 1e-6: continue
            tx, ty = (bx - ax) / L, (by - ay) / L
            qx, qy = mx - ax, my - ay
            t = np.clip(qx * tx + qy * ty, 0, L)
            road |= np.hypot(qx - t * tx, qy - t * ty) < w
    code[road] = 0
    mk = Image.fromarray(np.where(code > 0, 128, 0).astype(np.uint8)).copy()
    sj, si = int((0 - u0) / px), int((0 - v0) / px)
    while code[si, sj] == 0: sj += 1
    ImageDraw.floodfill(mk, (sj, si), 255)
    code[np.asarray(mk) != 255] = 0
    # tiles
    TH, TW = (H + TILE - 1) // TILE, (W + TILE - 1) // TILE
    pad = np.zeros((TH * TILE, TW * TILE), np.uint8); pad[:H, :W] = code
    # Adjacent holes can share a tile. Store the owner of each play
    # surface in its high nibble. Water, rough and OB stay shared.
    pad[:H, :W] |= np.where((code >= FAIR) & (code <= SAND), owner << 4, 0).astype(np.uint8)
    tiles, index, tmap = [], {}, []
    for tj in range(TH):
        for ti in range(TW):
            t = pad[tj * TILE:(tj + 1) * TILE, ti * TILE:(ti + 1) * TILE]
            k = t.tobytes()
            if k not in index: index[k] = len(tiles); tiles.append(t)
            tmap.append(index[k])
    U8 = 8                                                   # positions in 1/8 m from the raster's corner
    P = lambda u, v: (int(round((u - u0) * U8)), int(round((v - v0) * U8)))
    rng = np.random.default_rng(5)
    holes = []
    for n, h in enumerate(HOLES):
        line = h['line']; g = line[-1]
        a = rng.uniform(0, 2 * math.pi); off = h['green'] * 0.35
        pin = (g[0] + math.cos(a) * off, g[1] + math.sin(a) * off)
        sl = rng.uniform(8, 22); sa = rng.uniform(0, 2 * math.pi)          # green slope: mm per m
        crown = int(rng.uniform(0, 3))                                       # mm per m^2 (domed greens)
        aim = line[1]
        def clear(q):                                        # no out of bounds within 18 m of q
            for r in (6, 12, 18):
                for k in range(24):
                    x, y = q[0] + r * math.cos(k * math.pi / 12), q[1] + r * math.sin(k * math.pi / 12)
                    i, j = int((y - v0) / px), int((x - u0) / px)
                    if not (0 <= i < code.shape[0] and 0 <= j < code.shape[1]) or code[i, j] == 0: return False
            return True
        if len(line) > 2 and not clear(aim):                 # move the tee shot's aim point away from trouble
            cand = [(aim[0] + dx, aim[1] + dy) for dx in range(-24, 25, 2) for dy in range(-24, 25, 2)]
            ok = [q for q in cand if clear(q)]
            if ok: aim = min(ok, key=lambda q: math.hypot(q[0] - aim[0], q[1] - aim[1]))
        holes.append((h['par'], P(*line[0]), P(*aim), P(*g), P(*pin), int(h['green'] * U8),
                      int(round(sl * math.cos(sa))), int(round(sl * math.sin(sa))), crown, round(length(line) * 1.0936)))
    tr = [P(u, v) for u, v in trees if code[int((v - v0) / px), int((u - u0) / px)] == 1]
    tr.sort(key=lambda t: (t[1] // 256, t[0] // 256, t))
    L = ['/* generated by tools/make_golf.py: Gull Island Golf Links (9 holes) */',
         '#define GC_PX_M 2           /* raster cells per metre */',
         '#define GC_W %d' % W, '#define GC_H %d' % H, '#define GC_TW %d' % TW, '#define GC_TH %d' % TH,
         '#define GC_NTILES %d' % len(tiles), '#define GC_NHOLES %d' % len(holes), '#define GC_NTREES %d' % len(tr)]
    # v3.15: what repeats is kept once. Tiles are made of bits 2 wide and 4 high, the map of blocks of 4 x 4 tiles.
    bits = np.array(tiles, np.uint8).reshape(-1, 2, 4, 4, 2).transpose(0, 1, 3, 2, 4).reshape(-1, 8); bu, bi = np.unique(bits, axis=0, return_inverse=True)
    m = np.pad(np.array(tmap[:TH * TW]).reshape(TH, TW), ((0, -TH % 4), (0, -TW % 4)), mode='edge'); BW = m.shape[1] // 4
    m = m.reshape(-1, 4, BW, 4).transpose(0, 2, 1, 3).reshape(-1, 16); mu, mi = np.unique(m, axis=0, return_inverse=True)
    L.append('#define GC_BW %d' % BW)
    def put(kind, name, v): L.append('static const %s %s[%d] = {' % (kind, name, len(v))); L.extend(','.join(map(str, v[k:k + 40])) + ',' for k in range(0, len(v), 40)); L.append('};')
    put('u8', 'gc_bits', bu.ravel().tolist()); put('u16', 'gc_tiles', bi.ravel().tolist()); put('u16', 'gc_quad', mu.ravel().tolist()); put('u16', 'gc_map', mi.ravel().tolist())
    L.append('/* par, tee, aim point (the first bend), green centre, pin (1/8 m); green radius (1/8 m); slope x, y (mm/m); crown; yards */')
    L.append('typedef struct { u8 par; u16 tx, ty, ax, ay, gx, gy, px, py, gr; s8 sx, sy; u8 crown; u16 yards; } GolfHole;')
    L.append('static const GolfHole gc_holes[GC_NHOLES] = {')
    for (par, t, a, g, pn, gr, sx, sy, cr, yd) in holes:
        L.append('{%d, %d,%d, %d,%d, %d,%d, %d,%d, %d, %d,%d, %d, %d},' % (par, *t, *a, *g, *pn, gr, sx, sy, cr, yd))
    L.append('};')
    L.append('/* trees (1/8 m), sorted by 32 m row then column */')
    L.append('static const u16 gc_trees[GC_NTREES][2] = {')
    for k in range(0, len(tr), 12): L.append(','.join('{%d,%d}' % t for t in tr[k:k + 12]) + ',')
    L.append('};')
    open(path, 'w').write('\n'.join(L) + '\n')
    print('golf raster %dx%d, %d tiles of %d, %d trees -> %s' % (W, H, len(tiles), TW * TH, len(tr), path))
    Image.fromarray((np.array([(30, 30, 30), (64, 128, 52), (104, 172, 70), (128, 200, 92), (118, 186, 80), (226, 210, 150), (60, 120, 190)], np.uint8))[code]).save(
        os.path.join(os.path.dirname(path) if False else 'build/golf', 'code.png'))

if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'build/golf')
    if len(sys.argv) > 2: emit(sys.argv[2])
