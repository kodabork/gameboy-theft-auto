# Gull Island Golf Links: the 9-hole course layout (owner's request: 9 holes first).
# The course lives inside the map's 'golf' park (gen_map.PARKS) but is laid out in its own playing
# space, MAP_SCALE larger than the map draws it (the park is about 500 x 360 m; nine real holes need
# about twice that). Course frame: metres, u along the park's long axis (east), v across it (south),
# origin at the park's centre.
# Usage: python3 tools/make_golf.py build/golf      (writes preview.png and course.json)
import math, json, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

MAP_SCALE = 0.7               # map metres per course metre
PARK_C = (440 + 36.0, 2435 + 36.0)     # gen_map: ellipse centre + OFS
PARK_ROT = -0.15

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

def park_poly():
    sys.path.insert(0, os.path.dirname(__file__))
    import gen_map                       # only the park's outline is used
    c, s = math.cos(-PARK_ROT), math.sin(-PARK_ROT)
    out = []
    for x, y in gen_map.PARKS['golf']:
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

def build(px=0.5):
    poly = park_poly()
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
    for h in HOLES:
        line = h['line']
        d = np.min([seg_dist(Q, a, b) for a, b in zip(line[:-1], line[1:])], 0)
        near = np.minimum(near, d)
        # fairway from about 1/3 of the way (par 3: none) to the green, a little wobble in width
        if h['par'] > 3:
            L = length(line); start = 0.28 * L if h['par'] == 4 else 0.22 * L
            along = np.zeros((H, W)); acc = 0; best = np.full((H, W), 1e9)
            for a, b in zip(line[:-1], line[1:]):
                ds = seg_dist(Q, a, b); dd = np.array(b) - np.array(a); sl = math.hypot(*dd)
                t = np.clip(((Q - np.array(a)) @ dd) / max(sl * sl, 1e-9), 0, 1)
                m = ds < best; best = np.where(m, ds, best); along = np.where(m, acc + t * sl, along); acc += sl
            w = FAIRWAY_W / 2 * (1 + 0.12 * np.sin(along / 23.0))
            S[inpark & (best < w) & (along > start)] = FAIR
        g = line[-1]
        S[np.hypot(uu - g[0], vv - g[1]) < h['green'] + 6] = FAIR        # apron
        t = line[0]; tx, ty = np.array(line[1]) - np.array(t); tl = math.hypot(tx, ty); tx, ty = tx / tl, ty / tl
        lu = (uu - t[0]) * tx + (vv - t[1]) * ty; lv = -(uu - t[0]) * ty + (vv - t[1]) * tx
        S[(np.abs(lu) < 7) & (np.abs(lv) < 5)] = TEE
    for h in HOLES:
        g = h['line'][-1]
        S[np.hypot((uu - g[0]) / 1.0, (vv - g[1]) / 0.85) < h['green']] = GREEN
        for (cu, cv), rx, ry in h['bunkers']:
            S[((uu - cu) / rx) ** 2 + ((vv - cv) / ry) ** 2 < 1] = SAND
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
    return poly, S, (u0, v0, px), trees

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

if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'build/golf')
