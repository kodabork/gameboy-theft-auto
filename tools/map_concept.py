# New-map concept (Driv3r style: island, rivers, bridges, shoreline highways, districts with their own street patterns). Usage: python3 tools/map_concept.py out.png
# districts with their own street patterns) for New York. Concept image only, for the owner's approval.
import math, random, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

MW = 3000.0                       # metres per side
PX = 0.40                         # output pixels per metre
SS = 2                            # supersampling
S = PX * SS
N = int(MW * S)
FB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'; FR = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
rng = random.Random(7)

def P(p): return (p[0] * S, p[1] * S)

def chaikin(pts, it=3, closed=True):
    pts = [tuple(map(float, p)) for p in pts]
    for _ in range(it):
        out = []
        n = len(pts); m = n if closed else n - 1
        if not closed: out.append(pts[0])
        for i in range(m):
            a, b = pts[i], pts[(i + 1) % n]
            out += [(a[0] * .75 + b[0] * .25, a[1] * .75 + b[1] * .25), (a[0] * .25 + b[0] * .75, a[1] * .25 + b[1] * .75)]
        if not closed: out.append(pts[-1])
        pts = out
    return pts

def wobble(pts, amp, seed, step=40):
    """add small natural irregularity along a closed outline"""
    r = random.Random(seed); out = []
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        L = math.hypot(b[0] - a[0], b[1] - a[1]); k = max(1, int(L / step))
        nx, ny = (b[1] - a[1]) / max(L, 1e-9), -(b[0] - a[0]) / max(L, 1e-9)
        for j in range(k):
            t = j / k; e = r.uniform(-amp, amp)
            out.append((a[0] + (b[0] - a[0]) * t + nx * e, a[1] + (b[1] - a[1]) * t + ny * e))
    return out

def mask_poly(pts):
    im = Image.new('L', (N, N), 0); ImageDraw.Draw(im).polygon([P(p) for p in pts], fill=255)
    return np.asarray(im) > 127

def ellipse_pts(cx, cy, rx, ry, rot=0, n=48, seed=0, amp=0.0):
    r = random.Random(seed); out = []
    for i in range(n):
        t = 2 * math.pi * i / n; k = 1 + r.uniform(-amp, amp)
        x, y = rx * math.cos(t) * k, ry * math.sin(t) * k
        c, s = math.cos(rot), math.sin(rot)
        out.append((cx + x * c - y * s, cy + x * s + y * c))
    return out

# ------------------------------------------------------------------ land
MAINLAND = [(110, 110), (330, 70), (560, 80), (600, 250), (585, 520), (615, 820), (565, 1100), (525, 1380), (430, 1630), (260, 1760), (110, 1740), (70, 1350), (110, 950), (70, 520)]
ISLAND = [(1060, 60), (1300, 95), (1385, 300), (1425, 600), (1475, 900), (1505, 1200), (1475, 1500), (1405, 1800), (1300, 2060), (1150, 2300),
          (1025, 2385), (935, 2305), (885, 2055), (852, 1750), (832, 1450), (822, 1150), (842, 850), (882, 550), (952, 250)]
EAST = [(1680, 90), (2300, 60), (2860, 80), (2930, 420), (2895, 900), (2940, 1500), (2900, 2100), (2925, 2560), (2700, 2690), (2400, 2650), (2100, 2670), (1860, 2590), (1715, 2460), (1665, 2260), (1712, 2000),
        (1662, 1750), (1712, 1450), (1650, 1150), (1690, 850), (1632, 550), (1672, 250)]
GULL = ellipse_pts(470, 2430, 350, 255, rot=-0.15, n=40, seed=3, amp=0.07)
CREEK = [(1640, 1105), (1800, 1090), (1950, 1130), (2100, 1110), (2260, 1150), (2330, 1185), (2320, 1215), (2250, 1185), (2100, 1145), (1950, 1165), (1800, 1125), (1640, 1145)]

LANDS = {k: chaikin(wobble(v, 9, i), 3) for i, (k, v) in enumerate((('main', MAINLAND), ('island', ISLAND), ('east', EAST), ('gull', GULL)))}
land = np.zeros((N, N), bool)
for v in LANDS.values(): land |= mask_poly(v)
creek = mask_poly(chaikin(CREEK, 3))
land &= ~creek

# district masks (land ∩ region)
def region(pts): return mask_poly(pts) & land
def erode(m, metres):
    k = int(metres * S) | 1
    im = Image.fromarray((m * 255).astype(np.uint8))
    while k > 1:                                     # MinFilter sizes are limited: erode in steps
        st = min(k, 25) | 1; im = im.filter(ImageFilter.MinFilter(st)); k -= st - 1
    return np.asarray(im) > 127
isl = mask_poly(LANDS['island']) & land
east = mask_poly(LANDS['east']) & land
main = mask_poly(LANDS['main']) & land
gull = mask_poly(LANDS['gull']) & land
yy, xx = np.mgrid[0:N, 0:N] / S                       # metres
heights = isl & (yy < 640)
oldtown = isl & (yy > 1760)
industrial = east & (yy < 1120)
brook = east & (yy >= 1120) & (yy < 2430)
seaside = east & (yy >= 2430)

# ------------------------------------------------------------------ layers
RGB = np.zeros((N, N, 3), np.float32)
WATER = np.array((72, 128, 186)) / 255.; WATER2 = np.array((96, 152, 204)) / 255.
LAND = np.array((222, 212, 190)) / 255.
RGB[:] = WATER
# shallow-water band near shores
blur = Image.fromarray((land * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(28 * S))
sh = np.asarray(blur) / 255.
RGB = RGB * (1 - sh[..., None] * 0.9) + WATER2 * (sh[..., None] * 0.9)
RGB[land] = LAND
# district tints
def tint(m, c, a=0.35): RGB[m] = RGB[m] * (1 - a) + np.array(c) / 255. * a
tint(heights, (176, 150, 120), 0.30); tint(main, (186, 170, 140), 0.30); tint(oldtown, (214, 180, 150), 0.35)
tint(industrial, (190, 186, 178), 0.40); tint(brook, (210, 188, 170), 0.30); tint(gull, (150, 190, 120), 0.35)

img = Image.fromarray((RGB * 255).astype(np.uint8))
d = ImageDraw.Draw(img, 'RGBA')

def line(pts, w, col, closed=False):
    pts = [P(p) for p in pts]
    if closed: pts = pts + [pts[0]]
    d.line(pts, fill=col, width=max(1, int(w * S)), joint='curve')
    for p in (pts if not closed else []):
        pass

ROAD = (96, 96, 102, 255)

def road_layer(draw_fn, m):
    """draw roads on a separate layer, keep them only inside mask m"""
    lay = Image.new('L', (N, N), 0); ld = ImageDraw.Draw(lay)
    draw_fn(ld)
    a = (np.asarray(lay) > 127) & m
    arr = np.asarray(img).copy()
    arr[a] = ROAD[:3]
    return Image.fromarray(arr)

def grid_fn(ox, oy, ang, sx, sy, wa, ws, extent=3500, broken=0.0, seed=0):
    r = random.Random(seed)
    def f(ld):
        c, s = math.cos(ang), math.sin(ang)
        def W(u, v): return ((ox + u * c - v * s) * S, (oy + u * s + v * c) * S)
        k = int(extent / sx)
        for i in range(-k, k + 1):
            u = i * sx
            ld.line([W(u, -extent), W(u, extent)], fill=255, width=max(1, int(wa * S)))
        k = int(extent / sy)
        for j in range(-k, k + 1):
            v = j * sy
            if broken and r.random() < broken:
                # a street that stops after a few blocks (T junctions, not a perfect grid)
                u0 = r.choice(range(-k, k)) * sx; ld.line([W(-extent, v), W(u0, v)], fill=255, width=max(1, int(ws * S)))
            else:
                ld.line([W(-extent, v), W(extent, v)], fill=255, width=max(1, int(ws * S)))
    return f

def organic_fn(x0, y0, x1, y1, sp, jit, drop, w, seed, m=None):
    r = random.Random(seed)
    deep = erode(m, 30) if m is not None else np.ones((N, N), bool)
    def f(ld):
        nx, ny = int((x1 - x0) / sp) + 1, int((y1 - y0) / sp) + 1
        Pn = {(i, j): (x0 + i * sp + r.uniform(-jit, jit), y0 + j * sp + r.uniform(-jit, jit)) for i in range(nx) for j in range(ny)}
        E = []
        for (i, j), p in Pn.items():
            for di, dj in ((1, 0), (0, 1), (1, 1) if r.random() < 0.18 else (0, 0)):
                q = Pn.get((i + di, j + dj))
                if q is None or (di, dj) == (0, 0) or r.random() < drop: continue
                E.append(((i, j), (i + di, j + dj), r.uniform(-jit, jit) * 0.5, r.uniform(-jit, jit) * 0.5))
        def inner(k):                                 # well inside the district: a lane ending here would be a dead end
            x, y = Pn[k]; ix, iy = int(x * S), int(y * S)
            return 0 <= ix < N and 0 <= iy < N and deep[iy, ix]
        while True:                                   # drop lanes that end inside the district, until none are left
            deg = {}
            for a, b, *_ in E: deg[a] = deg.get(a, 0) + 1; deg[b] = deg.get(b, 0) + 1
            E2 = [e for e in E if not ((deg[e[0]] == 1 and inner(e[0])) or (deg[e[1]] == 1 and inner(e[1])))]
            if len(E2) == len(E): break
            E = E2
        deg = {}
        for a, b, *_ in E: deg[a] = deg.get(a, 0) + 1; deg[b] = deg.get(b, 0) + 1
        for a, b, *_ in E:                            # a lane ending near the district edge runs on to the edge street
            for leaf, other in ((a, b), (b, a)):
                if deg[leaf] == 1:
                    p, q = Pn[leaf], Pn[other]; L = math.hypot(p[0] - q[0], p[1] - q[1])
                    e = (p[0] + (p[0] - q[0]) / L * 90, p[1] + (p[1] - q[1]) / L * 90)
                    ld.line([P(p), P(e)], fill=255, width=max(1, int(w * S)))
        for a, b, ox_, oy_ in E:
            p, q = Pn[a], Pn[b]
            mid = ((p[0] + q[0]) / 2 + ox_, (p[1] + q[1]) / 2 + oy_)
            ld.line([P(p), P(mid), P(q)], fill=255, width=max(1, int(w * S)), joint='curve')
    return f

def hill_fn(cx, cy, radii, spokes, w, seed, sq=1.0):
    r = random.Random(seed)
    def f(ld):
        for k, R in enumerate(radii):
            ph = r.uniform(0, 6.28); pts = []
            for i in range(73):
                t = 2 * math.pi * i / 72
                rr = R * (1 + 0.16 * math.sin(3 * t + ph) + 0.08 * math.sin(5 * t + ph * 2))
                pts.append(P((cx + rr * math.cos(t), cy + rr * math.sin(t) * sq)))
            ld.line(pts, fill=255, width=max(1, int(w * S)), joint='curve')
        for a in spokes:                               # roads climbing the hill, bending as they go
            pts = []
            for i in range(30):
                t = i / 29; R = radii[0] * 0.15 + (radii[-1] * 3.0) * t
                aa = a + 0.5 * math.sin(t * 6 + a)
                pts.append(P((cx + R * math.cos(aa), cy + R * math.sin(aa) * sq)))
            ld.line(pts, fill=255, width=max(1, int(w * S)), joint='curve')
    return f

# --- island axis frame (the grid follows the island)
AX = math.atan2(-180, 2270)                           # island leans a few degrees
dt_mask = isl & ~heights & ~oldtown
img = road_layer(grid_fn(1160, 1200, AX, 150, 62, 13, 9), dt_mask)       # long Manhattan-style blocks
img = road_layer(hill_fn(1150, 380, [80, 150, 230, 320], [0.3, 1.9, 3.4, 4.6], 9, 11), heights)
img = road_layer(grid_fn(1160, 1200, AX, 150, 62, 11, 8, broken=0.5, seed=4), heights & (yy > 520))
img = road_layer(organic_fn(860, 1700, 1500, 2420, 52, 17, 0.22, 8, 5, oldtown), oldtown)
# east borough: two grids meeting at different angles, broken by the creek and the rail yard
img = road_layer(grid_fn(2200, 600, math.radians(12), 120, 92, 12, 10, broken=0.25, seed=8), industrial)
img = road_layer(grid_fn(2200, 1800, math.radians(-9), 78, 78, 11, 8, broken=0.15, seed=9), brook)
img = road_layer(grid_fn(2300, 2560, math.radians(-2), 140, 60, 11, 8), seaside)
# mainland cliffs: winding residential streets on the slope
img = road_layer(hill_fn(260, 700, [110, 200, 300, 400, 500], [0.2, 1.3, 2.6, 3.9, 5.2], 8, 21, sq=1.4), main)
img = road_layer(organic_fn(0, 1150, 560, 1800, 70, 22, 0.35, 8, 23, main & (yy > 1250)), main & (yy > 1250))
# Gull Island: a ring road and the village by the ferry
img = road_layer(hill_fn(470, 2430, [255], [], 9, 31, sq=0.72), gull)
img = road_layer(organic_fn(650, 2300, 830, 2560, 45, 12, 0.3, 7, 33, gull & (xx > 700)), gull & (xx > 700))
for dm in (heights, dt_mask, oldtown, industrial, brook, seaside, main, gull):
    ring = dm & ~erode(dm, 9)
    arr = np.asarray(img).copy(); arr[ring] = ROAD[:3]; img = Image.fromarray(arr)
d = ImageDraw.Draw(img, 'RGBA')

# ------------------------------------------------------------------ parks, beach, special areas
def poly_fill(pts, col): d.polygon([P(p) for p in pts], fill=col)
def rot_rect(cx, cy, w, h, ang):
    c, s = math.cos(ang), math.sin(ang)
    return [(cx + u * c - v * s, cy + u * s + v * c) for u, v in ((-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2))]
GREEN = (118, 170, 92, 255); GREEN2 = (96, 150, 76, 255)
park = rot_rect(1155, 925, 300, 460, AX)
d.polygon([P(p) for p in park], fill=GREEN, outline=ROAD, width=int(9 * S))
poly_fill(ellipse_pts(1170, 1040, 70, 45, AX, seed=2, amp=0.15), (84, 140, 196, 255))       # lake
d.line([P(p) for p in chaikin(ellipse_pts(1155, 925, 115, 200, AX, n=10, seed=5, amp=0.12), 3)] + [P(chaikin(ellipse_pts(1155, 925, 115, 200, AX, n=10, seed=5, amp=0.12), 3)[0])], fill=ROAD, width=int(9 * S), joint='curve')
for p in ((1080, 760), (1230, 820), (1100, 1080), (1230, 1080)):                            # trees
    for k in range(9):
        q = (p[0] + rng.uniform(-40, 40), p[1] + rng.uniform(-40, 40)); r_ = rng.uniform(6, 11) * S
        d.ellipse([P(q)[0] - r_, P(q)[1] - r_, P(q)[0] + r_, P(q)[1] + r_], fill=GREEN2)
prospect = ellipse_pts(2300, 1750, 170, 150, 0.3, n=14, seed=8, amp=0.1)
d.polygon([P(p) for p in chaikin(prospect, 3)], fill=GREEN, outline=ROAD, width=int(9 * S))
d.line([P(p) for p in chaikin(ellipse_pts(2300, 1750, 110, 95, 0.3, n=9, seed=4, amp=0.15), 3)] + [P(chaikin(ellipse_pts(2300, 1750, 110, 95, 0.3, n=9, seed=4, amp=0.15), 3)[0])], fill=ROAD, width=int(8 * S), joint='curve')
d.polygon([P(p) for p in chaikin(ellipse_pts(260, 700, 70, 90, 0, n=10, seed=6, amp=0.2), 3)], fill=GREEN, outline=ROAD, width=int(8 * S))      # hilltop park on the cliffs
# beach + boardwalk along the south shore
coast = [p for p in LANDS['east'] if p[1] > 2440 and 1800 < p[0] < 2860]
coast.sort()
beach = [(x, y - 4) for x, y in coast] + [(x, y - 70) for x, y in coast[::-1]]
poly_fill(beach, (238, 222, 170, 255))
front = [coast[0]] + [(x, y - 76) for x, y in coast] + [coast[-1]]          # beachfront street, joining the shore road at both ends
d.line([P(q) for q in front], fill=ROAD, width=int(9 * S), joint='curve')
d.line([P((x, y - 62)) for x, y in coast[1:-1]], fill=(150, 110, 70, 255), width=int(5 * S))   # boardwalk on the sand
poly_fill(rot_rect(2350, 2700, 26, 160, 0), (150, 110, 70, 255))                              # pier
d.ellipse([P((2470, 2560))[0] - 14 * S, P((2470, 2560))[1] - 14 * S, P((2470, 2560))[0] + 14 * S, P((2470, 2560))[1] + 14 * S], outline=(200, 60, 60, 255), width=int(4 * S))   # wheel
# rail yard
for k in range(9):
    y0 = 560 + k * 9
    d.line([P((1950, y0)), P((2380, y0 + 40))], fill=(120, 96, 80, 255), width=max(1, int(2.4 * S)))
# container docks + finger piers (west side of the island and the east borough's river front)
for y0 in range(1180, 1760, 55):
    x0 = 822 + (y0 - 1150) * 0.04
    poly_fill([(x0 - 70, y0), (x0 + 5, y0), (x0 + 5, y0 + 20), (x0 - 70, y0 + 20)], (170, 166, 160, 255))
for y0 in range(1220, 1700, 70):
    x0 = 1690
    poly_fill([(x0 - 60, y0), (x0 + 10, y0), (x0 + 10, y0 + 34), (x0 - 60, y0 + 34)], (186, 150, 120, 255))
    for c in range(5): poly_fill(rot_rect(x0 - 45 + c * 11, y0 + 17, 8, 22, 0), [(200, 70, 60, 255), (60, 110, 170, 255), (220, 160, 50, 255)][c % 3])
# marina on the mainland
for k in range(6):
    x0 = 330 + k * 35
    d.line([P((x0, 1700 + k * 6)), P((x0 + 10, 1790 + k * 4))], fill=(200, 200, 200, 255), width=int(3 * S))
def spline(pts, n=10):
    out = []
    pts = [pts[0]] + list(pts) + [pts[-1]]
    for i in range(1, len(pts) - 2):
        p0, p1, p2, p3 = map(np.array, pts[i - 1:i + 3])
        for t in np.linspace(0, 1, n, endpoint=False):
            out.append(tuple(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (-p0 + 3 * p1 - 3 * p2 + p3) * t ** 3)))
    out.append(pts[-2]); return out

# ------------------------------------------------------------------ golf course on Gull Island
GOLF = (140, 196, 104, 255); FAIR = (160, 214, 120, 255); GRN = (186, 232, 140, 255); SAND = (236, 220, 160, 255)
poly_fill(chaikin(ellipse_pts(440, 2435, 255, 185, -0.15, n=16, seed=12, amp=0.06), 3), GOLF)
holes = []
def gp(t, r):                                   # point on the course: angle t, relative radius r
    return (440 + 238 * r * math.cos(t), 2435 + 168 * r * math.sin(t))
for k in range(18):
    if k < 9:
        t0 = 0.25 + k * 0.70; t1 = t0 + 0.58; r0 = 0.88 if k % 2 == 0 else 0.62; r1 = 0.62 if k % 2 == 0 else 0.90
    else:
        j = k - 9; t0 = 6.0 - j * 0.70; t1 = t0 - 0.55; r0 = 0.42 if j % 2 == 0 else 0.20; r1 = 0.22 if j % 2 == 0 else 0.45
    a, b = gp(t0, r0), gp(t1, r1)
    m = gp((t0 + t1) / 2, (r0 + r1) / 2 + (0.10 if k % 3 == 0 else -0.06))
    holes.append((a, m, b))
for k, (a, m, b) in enumerate(holes):
    d.line([P(q) for q in spline([a, m, b], 8)], fill=FAIR, width=int(13 * S), joint='curve')
    d.rectangle([P(a)[0] - 3 * S, P(a)[1] - 3 * S, P(a)[0] + 3 * S, P(a)[1] + 3 * S], fill=(120, 170, 90, 255))
    d.ellipse([P(b)[0] - 9 * S, P(b)[1] - 9 * S, P(b)[0] + 9 * S, P(b)[1] + 9 * S], fill=GRN)
    if k % 2 == 0:
        q = (b[0] + 11, b[1] - 6); d.ellipse([P(q)[0] - 5 * S, P(q)[1] - 3.5 * S, P(q)[0] + 5 * S, P(q)[1] + 3.5 * S], fill=SAND)
    d.ellipse([P(b)[0] - 1.6 * S, P(b)[1] - 1.6 * S, P(b)[0] + 1.6 * S, P(b)[1] + 1.6 * S], fill=(200, 40, 40, 255))
GOLF_HOLES = holes
poly_fill(chaikin(ellipse_pts(440, 2440, 32, 18, 0, n=8, seed=1, amp=0.2), 2), (84, 140, 196, 255))   # pond
poly_fill(rot_rect(720, 2390, 34, 22, -0.15), (170, 70, 60, 255))                                     # clubhouse
d.ellipse([P((170, 2520))[0] - 7 * S, P((170, 2520))[1] - 7 * S, P((170, 2520))[0] + 7 * S, P((170, 2520))[1] + 7 * S], fill=(250, 250, 250, 255), outline=(200, 40, 40, 255), width=int(3 * S))  # lighthouse

# ------------------------------------------------------------------ highways and avenues (drawn last, over the street grid)
def highway(pts, w=22, col=(70, 70, 78, 255), edge=(245, 245, 240, 255), center=(232, 196, 60, 255)):
    sp = [P(p) for p in spline(pts)]
    d.line(sp, fill=edge, width=int((w + 5) * S), joint='curve')
    d.line(sp, fill=col, width=int(w * S), joint='curve')
    d.line(sp, fill=center, width=max(1, int(1.6 * S)), joint='curve')

def bridge(a, b, w=20, kind='suspension'):
    d.line([P(a), P(b)], fill=(40, 40, 46, 255), width=int((w + 8) * S))
    d.line([P(a), P(b)], fill=(70, 70, 78, 255), width=int(w * S))
    d.line([P(a), P(b)], fill=(232, 196, 60, 255), width=max(1, int(1.6 * S)))
    if kind == 'suspension':
        for t in (0.25, 0.75):
            q = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
            d.rectangle([P(q)[0] - 6 * S, P(q)[1] - 6 * S, P(q)[0] + 6 * S, P(q)[1] + 6 * S], fill=(150, 60, 50, 255))

AVE = (88, 88, 96, 255)
d.line([P(p) for p in spline([(1320, 640), (1255, 950), (1135, 1300), (1010, 1640), (975, 1800), (1000, 2000), (1050, 2200), (1045, 2335)])], fill=AVE, width=int(14 * S), joint='curve')   # Broadway
d.line([P(p) for p in spline([(1712, 2010), (1950, 2150), (2250, 2300), (2650, 2420), (2845, 2440)])], fill=AVE, width=int(14 * S), joint='curve')                            # diagonal avenue in Brookside
highway([(912, 380), (915, 560), (873, 850), (856, 1150), (866, 1450), (887, 1750), (917, 2050), (968, 2285), (1030, 2340)])                                      # west side highway
highway([(1330, 200), (1375, 380), (1400, 600), (1437, 900), (1468, 1200), (1438, 1500), (1370, 1800), (1268, 2050), (1125, 2290), (1030, 2340)])                              # east side drive
highway([(1742, 2010), (1900, 1900), (2050, 1600), (2010, 1300), (1900, 1000), (1850, 700), (1800, 420), (1760, 200), (1700, 185)])                               # expressway
highway([(1760, 2500), (2000, 2565), (2400, 2545), (2700, 2560), (2840, 2420), (2850, 1900), (2810, 1300), (2830, 700), (2790, 230), (2500, 150), (2100, 150), (1760, 200)])   # loop round the east borough                                                                                  # shore parkway
highway([(470, 160), (455, 560), (505, 880), (470, 1150), (380, 1420), (250, 1620), (150, 1610), (130, 1200), (165, 800), (140, 420), (250, 175), (470, 160), (455, 560)], w=16)   # loop round Cliffside                                   # cliff road
bridge((560, 380), (912, 380))                                    # river bridge to the Heights
bridge((1440, 520), (1640, 520), kind='girder')
bridge((1495, 1300), (1680, 1300))
bridge((1365, 1980), (1690, 1990))                                # old bridge into Old Town
bridge((1330, 200), (1665, 180), kind='girder')
bridge((1750, 2505), (780, 2465))                                 # long bridge to Gull Island
for x in (1840, 2050, 2250):                                      # small bridges over the creek
    d.line([P((x, 1080)), P((x, 1200))], fill=(70, 70, 78, 255), width=int(11 * S))
# ferry
d.line([P((1000, 2370)), P((700, 2360))], fill=(255, 255, 255, 160), width=int(2 * S))
for t in np.linspace(0, 1, 12):
    q = (1000 + (700 - 1000) * t, 2370 + (2360 - 2370) * t)
    d.ellipse([P(q)[0] - 2 * S, P(q)[1] - 2 * S, P(q)[0] + 2 * S, P(q)[1] + 2 * S], fill=(255, 255, 255, 220))
# cliff hatching along the mainland's river edge
for k in range(0, 1300, 18):
    p = min(LANDS['main'], key=lambda q: abs(q[1] - k) + (0 if q[0] > 300 else 9999))
    d.line([P((p[0] - 4, p[1])), P((p[0] - 26, p[1] + 6))], fill=(120, 96, 70, 200), width=int(2 * S))
# airfield (open ground for stunts)
d.polygon([P(p) for p in rot_rect(2620, 330, 480, 230, math.radians(12))], fill=(196, 200, 180, 255), outline=ROAD, width=int(10 * S))
poly_fill(rot_rect(2620, 330, 420, 34, math.radians(12)), (80, 80, 86, 255))
poly_fill(rot_rect(2560, 380, 30, 210, math.radians(12) + 1.1), (80, 80, 86, 255))

# ------------------------------------------------------------------ labels and legend
img = img.resize((int(MW * PX), int(MW * PX)), Image.LANCZOS)
d = ImageDraw.Draw(img, 'RGBA')
F = ImageFont.truetype(FB, 15); Fs = ImageFont.truetype(FR, 11); Fn = ImageFont.truetype(FB, 9); Fi = ImageFont.truetype(FR, 10)
def label(t, x, y, f=F, c=(25, 25, 30), bg=(255, 255, 255, 185)):
    x *= PX; y *= PX; w = d.textlength(t, font=f); h = f.size
    d.rounded_rectangle([x - w / 2 - 4, y - h / 2 - 3, x + w / 2 + 4, y + h / 2 + 3], 4, fill=bg); d.text((x - w / 2, y - h / 2 - 1), t, fill=c, font=f)
label('THE HEIGHTS', 1150, 260); label('hill streets', 1150, 300, Fs)
label('DOWNTOWN', 1020, 1450); label('long blocks, avenues', 1020, 1490, Fs)
label('HARBOR PARK', 1155, 925, F, (20, 60, 20))
label('OLD TOWN & DOCKS', 1130, 2110); label('Act One: old crooked lanes', 1130, 2150, Fs)
label('INDUSTRIAL', 2250, 850); label('rail yard, warehouses', 2250, 890, Fs)
label('BROOKSIDE', 2050, 1450); label('brownstones, own grid', 2050, 1490, Fs)
label('PROSPECT PARK', 2300, 1750, Fs, (20, 60, 20))
label('SEASIDE', 2150, 2470); label('beach, boardwalk, pier', 2150, 2505, Fs)
label('CLIFFSIDE', 270, 980); label('winding cliff-top roads', 270, 1020, Fs)
label('GULL ISLAND GOLF LINKS', 440, 2140); label('18 holes + clubhouse', 440, 2180, Fs)
label('AIRFIELD', 2620, 490, Fs)
for k, (a, m, b) in enumerate(GOLF_HOLES):
    d.text((a[0] * PX - 3, a[1] * PX - 12), str(k + 1), fill=(20, 50, 15), font=Fn)
label('North River', 715, 1200, Fi, (240, 248, 255), (40, 80, 130, 160)); label('East River', 1570, 760, Fi, (240, 248, 255), (40, 80, 130, 160))
label('The Harbor', 1250, 2560, Fi, (240, 248, 255), (40, 80, 130, 160)); label('Ferry', 850, 2330, Fi, (240, 248, 255), (40, 80, 130, 160))
label('Broadway', 1150, 1150, Fi)
label('creek', 2150, 1210, Fi, (240, 248, 255), (40, 80, 130, 160))
# legend
lx, ly = 470, 1052
d.rounded_rectangle([lx - 8, ly - 8, lx + 236, ly + 6 * 19 + 28], 6, fill=(255, 255, 255, 215))
d.text((lx, ly - 3), 'New map concept: about 3x today\'s land', fill=(20, 20, 20), font=Fn)
items = [((70, 70, 78), 'highways and bridges (fast, curving)'), ((88, 88, 96), 'avenues and streets'), ((118, 170, 92), 'parks'),
         ((160, 214, 120), 'golf fairways (18-hole minigame)'), ((238, 222, 170), 'beach'), ((120, 96, 70), 'cliffs / rail')]
for k, (c, t) in enumerate(items):
    y = ly + 16 + k * 19
    d.rectangle([lx, y, lx + 22, y + 10], fill=c); d.text((lx + 30, y - 2), t, fill=(20, 20, 20), font=Fs)
# scale bar
sx0, sy0 = 760, int(MW * PX) - 26
d.rectangle([sx0 - 8, sy0 - 16, sx0 + 200, sy0 + 14], fill=(255, 255, 255, 200))
d.line([(sx0, sy0), (sx0 + 500 * PX, sy0)], fill=(20, 20, 20), width=3); d.text((sx0, sy0 - 14), '500 m (today\'s whole city: 1.4 km)', fill=(20, 20, 20), font=Fi)
img.save(sys.argv[1])
print('land km2', land.sum() / S / S / 1e6)
