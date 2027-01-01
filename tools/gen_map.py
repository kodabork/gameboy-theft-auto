# New map compiler (NEWMAP): turns the approved concept (tools/map_concept.py) into game data.
#   * a vector road graph (polylines with a width class), built so every street ends on another street
#   * 1 m terrain cells (material + lateral lane coordinate, the terrain_m / terrain_r codes of gen_terrain.py)
#   * buildings as quads facing their street, trees, the radar map
# World frame: metres, map MW x MW, origin at the north-west corner; the game puts its origin at the map
# centre so coordinates fit in s16 units (1/16 m).
# Usage: python3 tools/gen_map.py build/newmap  (writes preview.png, stats, and the binary tables)
import math, bisect, random, sys, os, json
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

MW = 3072
GRASS_, WATER, SAND, GRASS, DIRT, ROAD, ROADC, ROADE, PATH, GRAVEL = range(10)
LOT, SIDEWALK, PARK = 10, 11, 12            # new codes (lot surface, sidewalk, park lawn)
GGREEN = 13                                 # golf green and tee (GRASS is the fairway)

# ------------------------------------------------------------------ geometry helpers
def chaikin(pts, it=3, closed=True):
    pts = [tuple(map(float, p)) for p in pts]
    for _ in range(it):
        out = []; n = len(pts); m = n if closed else n - 1
        if not closed: out.append(pts[0])
        for i in range(m):
            a, b = pts[i], pts[(i + 1) % n]
            out += [(a[0] * .75 + b[0] * .25, a[1] * .75 + b[1] * .25), (a[0] * .25 + b[0] * .75, a[1] * .25 + b[1] * .75)]
        if not closed: out.append(pts[-1])
        pts = out
    return pts

def wobble(pts, amp, seed, step=40):
    r = random.Random(seed); out = []
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        L = math.hypot(b[0] - a[0], b[1] - a[1]); k = max(1, int(L / step))
        nx, ny = (b[1] - a[1]) / max(L, 1e-9), -(b[0] - a[0]) / max(L, 1e-9)
        for j in range(k):
            t = j / k; e = r.uniform(-amp, amp)
            out.append((a[0] + (b[0] - a[0]) * t + nx * e, a[1] + (b[1] - a[1]) * t + ny * e))
    return out

def ellipse_pts(cx, cy, rx, ry, rot=0, n=48, seed=0, amp=0.0):
    r = random.Random(seed); out = []
    for i in range(n):
        t = 2 * math.pi * i / n; k = 1 + r.uniform(-amp, amp)
        x, y = rx * math.cos(t) * k, ry * math.sin(t) * k
        c, s = math.cos(rot), math.sin(rot)
        out.append((cx + x * c - y * s, cy + x * s + y * c))
    return out

def spline(pts, n=10):
    out = []; pts = [pts[0]] + list(pts) + [pts[-1]]
    for i in range(1, len(pts) - 2):
        p0, p1, p2, p3 = map(np.array, pts[i - 1:i + 3])
        for t in np.linspace(0, 1, n, endpoint=False):
            out.append(tuple(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (-p0 + 3 * p1 - 3 * p2 + p3) * t ** 3)))
    out.append(pts[-2]); return out

def area(poly):
    return 0.5 * sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))

def inside(poly, x, y):
    c = False; n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]; x2, y2 = poly[(i + 1) % n]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1: c = not c
    return c

def clip_halfplane(poly, a, b, c):
    """keep a*x + b*y + c >= 0 (Sutherland-Hodgman, any simple polygon)"""
    out = []; n = len(poly)
    for i in range(n):
        p, q = poly[i], poly[(i + 1) % n]
        fp, fq = a * p[0] + b * p[1] + c, a * q[0] + b * q[1] + c
        if fp >= 0: out.append(p)
        if (fp >= 0) != (fq >= 0):
            t = fp / (fp - fq); out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return out

def inset(poly, d):
    """offset a smooth closed polygon inward by d (vertex normals; fine for gentle curves)"""
    if area(poly) < 0: poly = poly[::-1]                   # make counter-clockwise in a y-down frame... normalise
    n = len(poly); out = []
    sg = 1 if area(poly) > 0 else -1
    for i in range(n):
        a, b, c = poly[i - 1], poly[i], poly[(i + 1) % n]
        t = (c[0] - a[0], c[1] - a[1]); L = math.hypot(*t) or 1
        nx, ny = -t[1] / L * sg, t[0] / L * sg               # inward for this orientation
        out.append((b[0] + nx * d, b[1] + ny * d))
    # check direction: the inset must have a smaller area; if not, flip
    if abs(area(out)) > abs(area(poly)):
        out = [(2 * b[0] - o[0], 2 * b[1] - o[1]) for b, o in zip(poly, out)]
    return out

def seg_poly_hits(p, q, poly):
    """parameters t in [0,1] where segment p-q crosses the polygon outline"""
    ts = []; n = len(poly); dx, dy = q[0] - p[0], q[1] - p[1]
    for i in range(n):
        a, b = poly[i], poly[(i + 1) % n]
        ex, ey = b[0] - a[0], b[1] - a[1]
        den = dx * ey - dy * ex
        if abs(den) < 1e-12: continue
        t = ((a[0] - p[0]) * ey - (a[1] - p[1]) * ex) / den
        u = ((a[0] - p[0]) * dy - (a[1] - p[1]) * dx) / den
        if 0 <= t <= 1 and 0 <= u <= 1: ts.append(t)
    return sorted(ts)

def clip_line(p, q, poly):
    """the pieces of segment p-q inside poly"""
    ts = [0.0] + seg_poly_hits(p, q, poly) + [1.0]
    out = []
    for a, b in zip(ts[:-1], ts[1:]):
        if b - a < 1e-6: continue
        m = (a + b) / 2
        if inside(poly, p[0] + (q[0] - p[0]) * m, p[1] + (q[1] - p[1]) * m):
            out.append(((p[0] + (q[0] - p[0]) * a, p[1] + (q[1] - p[1]) * a), (p[0] + (q[0] - p[0]) * b, p[1] + (q[1] - p[1]) * b)))
    return out

def clip_polyline(pts, poly):
    out, cur = [], []
    for p, q in zip(pts[:-1], pts[1:]):
        pieces = clip_line(p, q, poly)
        for a, b in pieces:
            if cur and math.hypot(cur[-1][0] - a[0], cur[-1][1] - a[1]) < 1e-6: cur.append(b)
            else:
                if len(cur) > 1: out.append(cur)
                cur = [a, b]
    if len(cur) > 1: out.append(cur)
    return out

# ------------------------------------------------------------------ the land (same shapes as the concept, shifted to the 3072 m frame)
OFS = 36.0
def sh(pts): return [(x + OFS, y + OFS) for x, y in pts]
MAINLAND = [(110, 110), (330, 70), (560, 80), (600, 250), (585, 520), (615, 820), (565, 1100), (525, 1380), (430, 1630), (260, 1760), (110, 1740), (70, 1350), (110, 950), (70, 520)]
ISLAND = [(1060, 60), (1300, 95), (1385, 300), (1425, 600), (1475, 900), (1505, 1200), (1475, 1500), (1405, 1800), (1300, 2060), (1150, 2300),
          (1025, 2385), (935, 2305), (885, 2055), (852, 1750), (832, 1450), (822, 1150), (842, 850), (882, 550), (952, 250)]
EAST = [(1680, 90), (2300, 60), (2860, 80), (2930, 420), (2895, 900), (2940, 1500), (2900, 2100), (2925, 2560), (2700, 2690),
        (2400, 2650), (2100, 2670), (1860, 2590), (1715, 2460), (1665, 2260), (1712, 2000), (1662, 1750), (1712, 1450), (1650, 1150), (1690, 850), (1632, 550), (1672, 250)]
GULL = ellipse_pts(470, 2430, 350, 255, rot=-0.15, n=40, seed=3, amp=0.07)
CREEK_Y = 1120

def land_poly(name, pts, seed): return chaikin(wobble(sh(pts), 9, seed), 3)
LAND = {'main': land_poly('main', MAINLAND, 0), 'island': land_poly('island', ISLAND, 1), 'east': land_poly('east', EAST, 2), 'gull': land_poly('gull', GULL, 3)}

def band(poly, y0, y1):
    p = poly
    if y0 is not None: p = clip_halfplane(p, 0, 1, -(y0 + OFS))
    if y1 is not None: p = clip_halfplane(p, 0, -1, (y1 + OFS))
    return p

# districts: (name, polygon, street pattern)
AX = math.atan2(-180, 2270)
DIST = {
    'heights':    band(LAND['island'], None, 640),
    'downtown':   band(LAND['island'], 640, 1760),
    'oldtown':    band(LAND['island'], 1760, None),
    'industrial': band(LAND['east'], None, CREEK_Y - 22),
    'brookside':  band(LAND['east'], CREEK_Y + 22, 2430),
    'seaside':    band(LAND['east'], 2430, None),
    'cliffside':  LAND['main'],
    'gull':       LAND['gull'],
}
# the creek: the east borough is cut in two east of x = 2330 only by a street (the creek ends there)
CREEK_END = 2330 + OFS

EDGE_IN = 7.0               # edge street centre line, metres inside the district outline
W = {'lane': 7.0, 'street': 10.0, 'avenue': 14.0, 'edge': 10.0, 'highway': 16.0}
roads = []                  # (polyline [(x, y)...], class)
def add_road(pts, cls):
    if len(pts) >= 2: roads.append(([tuple(map(float, p)) for p in pts], cls))

# Districts that share a land border (the island's three bands, Brookside and Seaside) are split by ONE
# street on the border line, not two edge streets 14 m apart: their street patterns are clipped to a ring
# that reaches the border line (the polygon is grown by EDGE_IN across the border before the inset).
SHARED = {'heights': ('island', None, 640), 'downtown': ('island', 640, 1760), 'oldtown': ('island', 1760, None),
          'brookside': ('east', CREEK_Y + 22, 2430), 'seaside': ('east', 2430, None)}
SHARED_LINES = [('island', 640), ('island', 1760), ('east', 2430)]
def _clip_ring(dname):
    if dname not in SHARED: return inset(DIST[dname], EDGE_IN)
    land, y0, y1 = SHARED[dname]
    grow = lambda y, sg: None if y is None else (y if (land, y) not in SHARED_LINES else y + sg * EDGE_IN)
    return inset(band(LAND[land], grow(y0, -1), grow(y1, 1)), EDGE_IN)
CLIP_RING = {d: _clip_ring(d) for d in DIST}
def edge_ring(dname):
    return CLIP_RING[dname]

def grid_district(dname, ox, oy, ang, sx, sy, cls_a='avenue', cls_s='street', broken=0.0, seed=0, ring=None):
    """streets in a (rotated) grid, clipped to the district's edge street so each one ends on it"""
    ring = ring or edge_ring(dname)
    r = random.Random(seed)
    c, s = math.cos(ang), math.sin(ang)
    def Wp(u, v): return (ox + u * c - v * s, oy + u * s + v * c)
    E = 2600
    for i in range(-int(E / sx), int(E / sx) + 1):
        for a, b in clip_line(Wp(i * sx, -E), Wp(i * sx, E), ring): add_road([a, b], cls_a)
    for j in range(-int(E / sy), int(E / sy) + 1):
        v = j * sy
        if broken and r.random() < broken:
            # stops at an avenue a few blocks in (a T junction on an avenue, never a dead end)
            u0 = r.randrange(-int(E / sx), int(E / sx)) * sx
            for a, b in clip_line(Wp(-E, v), Wp(u0, v), ring): add_road([a, b], cls_s)
        else:
            for a, b in clip_line(Wp(-E, v), Wp(E, v), ring): add_road([a, b], cls_s)

DIAG = 0.0                  # diagonal lanes made 5- and 6-way junctions (owner: junctions must make sense)
def organic_district(dname, x0, y0, x1, y1, sp, jit, drop, seed, ring=None, cls='lane'):
    """crooked old lanes: a jittered lattice with some links dropped; lanes that would dead-end inside the
    district are removed, lanes ending near the edge run on to the edge street"""
    ring = ring or edge_ring(dname)
    r = random.Random(seed)
    nx, ny = int((x1 - x0) / sp) + 1, int((y1 - y0) / sp) + 1
    P = {(i, j): (x0 + OFS + i * sp + r.uniform(-jit, jit), y0 + OFS + j * sp + r.uniform(-jit, jit)) for i in range(nx) for j in range(ny)}
    P = {k: p for k, p in P.items() if inside(ring, *p)}
    E = []
    for (i, j), p in P.items():
        for di, dj in ((1, 0), (0, 1), (1, 1) if r.random() < DIAG else (0, 0)):
            if (di, dj) == (0, 0) or (i + di, j + dj) not in P or r.random() < drop: continue
            E.append(((i, j), (i + di, j + dj), r.uniform(-jit, jit) * 0.5, r.uniform(-jit, jit) * 0.5))
    def dist_edge(p):
        best = 1e9
        for k in range(len(ring)):
            a, b = ring[k], ring[(k + 1) % len(ring)]
            ex, ey = b[0] - a[0], b[1] - a[1]; L2 = ex * ex + ey * ey or 1
            t = max(0, min(1, ((p[0] - a[0]) * ex + (p[1] - a[1]) * ey) / L2))
            best = min(best, math.hypot(p[0] - a[0] - ex * t, p[1] - a[1] - ey * t))
        return best
    near = {k: dist_edge(p) < sp * 0.9 for k, p in P.items()}
    while True:
        deg = {}
        for a, b, *_ in E: deg[a] = deg.get(a, 0) + 1; deg[b] = deg.get(b, 0) + 1
        E2 = [e for e in E if not ((deg[e[0]] == 1 and not near[e[0]]) or (deg[e[1]] == 1 and not near[e[1]]))]
        if len(E2) == len(E): break
        E = E2
    deg = {}
    for a, b, *_ in E: deg[a] = deg.get(a, 0) + 1; deg[b] = deg.get(b, 0) + 1
    for a, b, ox_, oy_ in E:
        p, q = P[a], P[b]
        mid = ((p[0] + q[0]) / 2 + ox_, (p[1] + q[1]) / 2 + oy_)
        for piece in clip_polyline(chaikin([p, mid, q], 2, closed=False), ring): add_road(piece, cls)
        for leaf, other in ((a, b), (b, a)):
            if deg[leaf] == 1:                                # run on to the edge street
                p0, q0 = P[leaf], P[other]; L = math.hypot(p0[0] - q0[0], p0[1] - q0[1]) or 1
                e = (p0[0] + (p0[0] - q0[0]) / L * 400, p0[1] + (p0[1] - q0[1]) / L * 400)
                for piece in clip_line(p0, e, ring)[:1]: add_road(list(piece), cls)
    # a node with all its lanes dropped never got a road: fine

def hill_district(dname, cx, cy, radii, spokes, seed, sq=1.0, ring=None, cls='street'):
    ring = ring or edge_ring(dname)
    r = random.Random(seed); cx += OFS; cy += OFS
    for R in radii:
        ph = r.uniform(0, 6.28); pts = []
        for i in range(97):
            t = 2 * math.pi * i / 96
            rr = R * (1 + 0.16 * math.sin(3 * t + ph) + 0.08 * math.sin(5 * t + ph * 2))
            pts.append((cx + rr * math.cos(t), cy + rr * math.sin(t) * sq))
        for piece in clip_polyline(pts, ring): add_road(piece, cls)
    if spokes:                                            # a small roundabout where the hill roads meet
        rr = 18.0
        add_road([(cx + rr * math.cos(t), cy + rr * math.sin(t) * sq) for t in np.linspace(0, 2 * math.pi, 25)], cls)
    for a in spokes:
        pts = []
        for i in range(60):
            t = i / 59; R = 18.0 + 2400 * t
            aa = a + 0.5 * math.sin(min(t * 6 * 3000 / 2400, 6) + a)
            pts.append((cx + R * math.cos(aa), cy + R * math.sin(aa) * sq))
        pieces = clip_polyline(pts, ring)
        if pieces: add_road(pieces[0], cls)

# ------------------------------------------------------------------ the street network
# Edge streets: one ring round each piece of land (the east borough's two halves each get their own, along
# the creek), plus one street on each shared district border. Stretches of a ring that run beside a planned
# highway route become the highway (the old at-grade highways ran 20-40 m inside the shore streets).
EDGE_RINGS = [inset(LAND['island'], EDGE_IN), inset(LAND['main'], EDGE_IN), inset(LAND['gull'], EDGE_IN),
              CLIP_RING['industrial'], inset(band(LAND['east'], CREEK_Y + 22, None), EDGE_IN)]
grid_district('downtown', 1160 + OFS, 1200 + OFS, AX, 150, 62)
hill_district('heights', 1150, 380, [80, 150, 230, 320], [0.3, 1.9, 3.4, 4.6], 11)
grid_district('industrial', 2200 + OFS, 600 + OFS, math.radians(12), 120, 92, broken=0.25, seed=8)
grid_district('brookside', 2200 + OFS, 1800 + OFS, math.radians(-9), 78, 78, broken=0.15, seed=9)
grid_district('seaside', 2300 + OFS, 2560 + OFS, math.radians(-2), 140, 60)
organic_district('oldtown', 860, 1700, 1500, 2420, 52, 17, 0.22, 5)
hill_district('cliffside', 260, 700, [110, 200, 300, 400, 500], [0.2, 1.3, 2.6, 3.9, 5.2], 21, sq=1.4)
organic_district('gull', 650, 2300, 830, 2560, 45, 12, 0.3, 33)
hill_district('gull', 470, 2430, [255], [], 31, sq=0.72)
# Broadway and the Brookside diagonal (avenues), highways and bridges
def P_(pts): return [(x + OFS, y + OFS) for x, y in pts]
# (Broadway across the downtown grid and the Brookside diagonal were dropped: crossing a grid at a slant,
# they made 6-way junctions and sliver corners. Old Town keeps its avenue.)
for piece in clip_polyline(spline(P_([(975, 1790), (1000, 2000), (1050, 2200), (1045, 2335)])), edge_ring('oldtown')): add_road(piece, 'avenue')
HIGHWAYS = [
    [(912, 380), (915, 560), (873, 850), (856, 1150), (866, 1450), (887, 1750), (917, 2050), (968, 2285), (1030, 2340)],
    [(1330, 200), (1375, 380), (1400, 600), (1437, 900), (1468, 1200), (1438, 1500), (1370, 1800), (1268, 2050), (1125, 2290), (1030, 2340)],
    [(1742, 2010), (1900, 1900), (2050, 1600), (2010, 1300), (1900, 1000), (1850, 700), (1800, 420), (1760, 200), (1700, 185)],
    [(1760, 2500), (2000, 2565), (2400, 2545), (2700, 2560), (2840, 2420), (2850, 1900), (2810, 1300), (2830, 700), (2790, 230), (2500, 150), (2100, 150), (1760, 200)],
    [(470, 160), (455, 560), (505, 880), (470, 1150), (380, 1420), (250, 1620), (150, 1610), (130, 1200), (165, 800), (140, 420), (250, 175), (470, 160), (455, 560)],
]
HW_NEAR = 60.0
_hwp = np.array([p for h in HIGHWAYS for p in spline(P_(h))])
def _dist_poly(poly, x, y):
    best = 1e9
    for i in range(len(poly)):
        a, b = poly[i], poly[(i + 1) % len(poly)]
        ex, ey = b[0] - a[0], b[1] - a[1]; L2 = ex * ex + ey * ey or 1e-9
        t = max(0.0, min(1.0, ((x - a[0]) * ex + (y - a[1]) * ey) / L2))
        best = min(best, math.hypot(x - a[0] - ex * t, y - a[1] - ey * t))
    return best
for ring in EDGE_RINGS:
    # densify, classify each point, then cut the closed ring into runs of one class
    pts = []
    for a, b in zip(ring, ring[1:] + ring[:1]):
        n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) / 8))
        pts += [(a[0] + (b[0] - a[0]) * t / n, a[1] + (b[1] - a[1]) * t / n) for t in range(n)]
    hw = [bool(np.min(np.hypot(_hwp[:, 0] - x, _hwp[:, 1] - y)) < HW_NEAR) and min(_dist_poly(LAND[k], x, y) for k in LAND) < EDGE_IN + 4 for x, y in pts]
    # runs shorter than 160 m take their neighbours' class
    n = len(pts)
    for _ in range(3):
        k = 0
        while k < n:
            j = k
            while j < n and hw[j] == hw[k]: j += 1
            if (j - k) * 8 < 160 and not (k == 0 and j == n):
                for q in range(k, j): hw[q] = not hw[q]
            k = j
    if all(hw) or not any(hw):
        add_road(pts + [pts[0]], 'highway' if hw[0] else 'edge'); continue
    s0 = next(i for i in range(n) if hw[i] != hw[i - 1])          # start at a class change
    run = [pts[s0]]; cur = hw[s0]
    for q in range(1, n + 1):
        i = (s0 + q) % n
        run.append(pts[i])
        if q == n or hw[i] != cur:
            add_road(run, 'highway' if cur else 'edge'); run = [pts[i]]; cur = hw[i]
for land, y in SHARED_LINES:                                     # one street on each shared border
    for a, b in clip_line((0, y + OFS), (MW, y + OFS), inset(LAND[land], EDGE_IN)): add_road([a, b], 'edge')
BRIDGES = [((560, 380), (912, 380)), ((1440, 520), (1640, 520)), ((1495, 1300), (1680, 1300)), ((1365, 1980), (1690, 1990)), ((1330, 200), (1665, 180)), ((1750, 2505), (780, 2465))]
for a, b in BRIDGES: add_road(P_([a, b]), 'highway')
for x in (1840, 2050, 2250): add_road(P_([(x, CREEK_Y - 40), (x, CREEK_Y + 40)]), 'street')     # over the creek
def rot_rect(cx, cy, w, h, ang):
    c, s_ = math.cos(ang), math.sin(ang)
    return [(cx + u * c - v * s_, cy + u * s_ + v * c) for u, v in ((-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2))]
PARKS = {
    'harbor': rot_rect(1155 + OFS, 925 + OFS, 300, 460, AX),
    'prospect': chaikin(ellipse_pts(2300 + OFS, 1750 + OFS, 170, 150, 0.3, n=14, seed=8, amp=0.1), 3),
    'cliffpark': chaikin(ellipse_pts(260 + OFS, 700 + OFS, 70, 90, 0, n=10, seed=6, amp=0.2), 3),
    'golf': chaikin(ellipse_pts(440 + OFS, 2435 + OFS, 255, 185, -0.15, n=16, seed=12, amp=0.06), 3),
}
def clip_outside(pts, poly):
    """the parts of a polyline outside a polygon"""
    out, cur = [], []
    for a, b in zip(pts[:-1], pts[1:]):
        ts = [0.0, 1.0]
        for i in range(len(poly)):
            p, q = poly[i], poly[(i + 1) % len(poly)]
            d = (b[0] - a[0]) * (q[1] - p[1]) - (b[1] - a[1]) * (q[0] - p[0])
            if abs(d) < 1e-12: continue
            t = ((p[0] - a[0]) * (q[1] - p[1]) - (p[1] - a[1]) * (q[0] - p[0])) / d
            u = ((p[0] - a[0]) * (b[1] - a[1]) - (p[1] - a[1]) * (b[0] - a[0])) / d
            if 0 < t < 1 and 0 <= u <= 1: ts.append(t)
        ts.sort()
        for t0, t1 in zip(ts[:-1], ts[1:]):
            P0 = (a[0] + (b[0] - a[0]) * t0, a[1] + (b[1] - a[1]) * t0)
            P1 = (a[0] + (b[0] - a[0]) * t1, a[1] + (b[1] - a[1]) * t1)
            tm = (t0 + t1) / 2
            if not inside(poly, a[0] + (b[0] - a[0]) * tm, a[1] + (b[1] - a[1]) * tm):
                if not cur: cur = [P0]
                cur.append(P1)
            elif cur:
                out.append(cur); cur = []
    if cur: out.append(cur)
    return out

def pl_len(pts): return sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts[:-1], pts[1:]))
# streets stop at the big parks (they end on the street round the park)
_kept = []
for pts, cls in roads:
    pieces = [pts]
    for k in ('harbor', 'prospect'):
        pieces = [q for pc in pieces for q in clip_outside(pc, PARKS[k])]
    _kept += [(pc, cls) for pc in pieces if pl_len(pc) > 12 or (pc == pts)]
roads[:] = _kept
for k, pp in PARKS.items():
    if k != 'golf': add_road(pp + [pp[0]], 'edge')            # a street round each park
def nearest_on(poly, x, y):
    best = None
    for i in range(len(poly)):
        p, q = poly[i], poly[(i + 1) % len(poly)]
        dx, dy = q[0] - p[0], q[1] - p[1]; L2 = dx * dx + dy * dy
        t = 0 if L2 == 0 else max(0, min(1, ((x - p[0]) * dx + (y - p[1]) * dy) / L2))
        c = (p[0] + dx * t, p[1] + dy * t); d = math.hypot(c[0] - x, c[1] - y)
        if best is None or d < best[0]: best = (d, c)
    return best[1]
for park, (cx, cy, rx, ry, rot, sd) in (('harbor', (1155, 925, 115, 200, AX, 5)), ('prospect', (2300, 1750, 110, 95, 0.3, 4))):
    loop = chaikin(ellipse_pts(cx + OFS, cy + OFS, rx, ry, rot, n=10, seed=sd, amp=0.12), 3)
    add_road(loop + [loop[0]], 'lane')                        # a loop drive inside the park
    # two drives join it to the street round the park, at the ends of its long axis
    i0 = max(range(len(loop)), key=lambda i: (loop[i][0] - cx - OFS) * math.cos(rot + (math.pi / 2 if ry > rx else 0)) + (loop[i][1] - cy - OFS) * math.sin(rot + (math.pi / 2 if ry > rx else 0)))
    i1 = min(range(len(loop)), key=lambda i: (loop[i][0] - cx - OFS) * math.cos(rot + (math.pi / 2 if ry > rx else 0)) + (loop[i][1] - cy - OFS) * math.sin(rot + (math.pi / 2 if ry > rx else 0)))
    for i in (i0, i1):
        add_road([loop[i], nearest_on(PARKS[park], *loop[i])], 'lane')

# streets only end at other streets: an end that stops short of a road within 40 m runs on to it; an end
# that overshoots the last road it crosses by less than 20 m is cut back to that crossing
def _seg_x(a, b, c, d):
    den = (b[0] - a[0]) * (d[1] - c[1]) - (b[1] - a[1]) * (d[0] - c[0])
    if abs(den) < 1e-9: return None
    t = ((c[0] - a[0]) * (d[1] - c[1]) - (c[1] - a[1]) * (d[0] - c[0])) / den
    u = ((c[0] - a[0]) * (b[1] - a[1]) - (c[1] - a[1]) * (b[0] - a[0])) / den
    return t if 0 <= t <= 1 and 0 <= u <= 1 else None
def _near_road(px, py, skip):
    best = None
    for ri, (pts, cls) in enumerate(roads):
        if ri == skip: continue
        for a, b in zip(pts[:-1], pts[1:]):
            ex, ey = b[0] - a[0], b[1] - a[1]; L2 = ex * ex + ey * ey or 1e-9
            t = max(0.0, min(1.0, ((px - a[0]) * ex + (py - a[1]) * ey) / L2))
            X, Y = a[0] + ex * t, a[1] + ey * t; dd = math.hypot(px - X, py - Y)
            if best is None or dd < best[0]: best = (dd, (X, Y))
    return best
def fix_road_ends():
    nfix = 0
    for ri in range(len(roads)):
        pts, cls = roads[ri]
        if math.hypot(pts[0][0] - pts[-1][0], pts[0][1] - pts[-1][1]) < 0.5: continue
        for end in (0, 1):
            P = pts if end else pts[::-1]                 # walk back from this end
            E = P[-1]
            nb = _near_road(E[0], E[1], ri)
            if nb and nb[0] < 3.0: continue               # already ends on a road
            # overshoot: the last crossing within 20 m of the end
            cut = None; acc = 0.0
            for i in range(len(P) - 1, 0, -1):
                a, b = P[i - 1], P[i]
                best_t = None
                for rj, (q, _) in enumerate(roads):
                    if rj == ri: continue
                    for c, d in zip(q[:-1], q[1:]):
                        if max(c[0], d[0]) < min(a[0], b[0]) - 1 or min(c[0], d[0]) > max(a[0], b[0]) + 1: continue
                        if max(c[1], d[1]) < min(a[1], b[1]) - 1 or min(c[1], d[1]) > max(a[1], b[1]) + 1: continue
                        t = _seg_x(a, b, c, d)
                        if t is not None and (best_t is None or t > best_t): best_t = t
                L = math.hypot(b[0] - a[0], b[1] - a[1])
                if best_t is not None:
                    if acc + L * (1 - best_t) < 20.0:
                        cut = (i, (a[0] + (b[0] - a[0]) * best_t, a[1] + (b[1] - a[1]) * best_t))
                    break
                acc += L
                if acc > 20.0: break
            if cut:
                i, X = cut; P = P[:i] + [X]
            elif nb and nb[0] < 40.0:
                P = P + [nb[1]]
            else:
                continue
            pts = P if end else P[::-1]
            nfix += 1
        roads[ri] = (pts, cls)
    return nfix
print('road ends fixed', fix_road_ends())

# ------------------------------------------------------------------ rasterise: 1 m cells
def build_cells():
    N = MW
    land = Image.new('L', (N, N), 0); dl = ImageDraw.Draw(land)
    for v in LAND.values(): dl.polygon(v, fill=255)
    creek = chaikin(P_([(1640, 1105), (1800, 1090), (1950, 1130), (2100, 1110), (2260, 1150), (2330, 1185), (2320, 1215), (2250, 1185), (2100, 1145), (1950, 1165), (1800, 1125), (1640, 1145)]), 3)
    dl.polygon(creek, fill=0)
    landm = np.asarray(land) > 127
    M = np.where(landm, LOT, WATER).astype(np.uint8)
    pk = Image.new('L', (N, N), 0); dp = ImageDraw.Draw(pk)
    for v in PARKS.values(): dp.polygon(v, fill=255)
    M[(np.asarray(pk) > 127) & landm] = PARK
    # the beach along Seaside's south shore: the land between the beachfront street and the sea
    bm = Image.new('L', (N, N), 0); db = ImageDraw.Draw(bm)
    db.polygon(band(LAND['east'], 2475, None), fill=255)
    M[(np.asarray(bm) > 127) & landm] = SAND
    R = np.zeros((N, N), np.uint8)
    best = np.full((N, N), 99.0, np.float32)          # distance to the nearest road centre (for lane coordinates)
    nroads = np.zeros((N, N), np.uint8)               # how many roads cover the cell (junctions: no lane lines)
    for pts, cls in roads:
        w = W[cls] / 2
        for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
            L = math.hypot(bx - ax, by - ay)
            if L < 1e-6: continue
            tx, ty = (bx - ax) / L, (by - ay) / L
            m = w + 3.5
            x0, x1 = int(max(0, min(ax, bx) - m)), int(min(N - 1, max(ax, bx) + m)) + 1
            y0, y1 = int(max(0, min(ay, by) - m)), int(min(N - 1, max(ay, by) + m)) + 1
            if x1 <= x0 or y1 <= y0: continue
            yy, xx = np.mgrid[y0:y1, x0:x1] + 0.5
            px, py = xx - ax, yy - ay
            lon = px * tx + py * ty; lat = -px * ty + py * tx
            on = (lon >= -0.5) & (lon <= L + 0.5)
            al = np.abs(lat)
            sub = M[y0:y1, x0:x1]; bsub = best[y0:y1, x0:x1]; rsub = R[y0:y1, x0:x1]; nsub = nroads[y0:y1, x0:x1]
            road = on & (al <= w)
            walk = on & (al > w) & (al <= w + 3.0) & (sub != WATER) & ~np.isin(sub, [ROAD, ROADC, ROADE])
            if cls != 'highway': sub[walk] = SIDEWALK
            nsub[road & (al < w - 0.6)] += 1
            closer = road & (al < bsub)
            sub[road] = ROAD
            bsub[closer] = al[closer]
            rv = np.clip(np.round(lat * 8) + 64, 1, 127).astype(np.uint8)
            dash = ((lon % 9.0) < 4.5).astype(np.uint8) << 7
            rsub[closer] = rv[closer] | dash[closer]
    junction = nroads >= 2
    R[junction] = 0
    road = M == ROAD
    lat = (R.astype(np.int16) & 127) - 64
    edge_ok = (R > 0)
    # lines: dashed centre (2-lane roads), solid edge lines just inside the kerb
    M[road & edge_ok & (np.abs(lat) <= 3) & ((R & 128) > 0)] = ROADC
    paint_golf(M)
    return M, R, landm

# ------------------------------------------------------------------ Gull Island Golf Links (tools/make_golf.py)
GOLF = {}
def golf_course():
    if not GOLF:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import make_golf
        poly, S, org, trees = make_golf.build(mp=PARKS['golf'])
        GOLF.update(mod=make_golf, S=S, org=org, trees=trees)
    return GOLF

def paint_golf(M):
    """the course's surfaces on the park lawn (roads and sidewalks keep theirs): rough stays park lawn,
    fairway GRASS (mowing stripes), green and tee GGREEN, bunkers SAND, ponds WATER"""
    g = golf_course(); G = g['mod']; S = g['S']; u0, v0, px = g['org']
    pts = np.array(PARKS['golf']); x0, y0 = pts.min(0).astype(int) - 2; x1, y1 = pts.max(0).astype(int) + 3
    yy, xx = np.mgrid[y0:y1, x0:x1] + 0.5
    c, s_ = math.cos(-G.PARK_ROT), math.sin(-G.PARK_ROT)
    dx, dy = xx - G.PARK_C[0], yy - G.PARK_C[1]
    u = (dx * c - dy * s_) / G.MAP_SCALE; v = (dx * s_ + dy * c) / G.MAP_SCALE
    j = ((u - u0) / px).astype(int); i = ((v - v0) / px).astype(int)
    ok = (i >= 0) & (i < S.shape[0]) & (j >= 0) & (j < S.shape[1])
    k = np.full(u.shape, G.OUT, np.uint8); k[ok] = S[i[ok], j[ok]]
    sub = M[y0:y1, x0:x1]; lawn = sub == PARK
    for kk, mm in ((G.FAIR, GRASS), (G.GREEN, GGREEN), (G.TEE, GGREEN), (G.SAND, SAND), (G.WATER_, WATER)):
        sub[lawn & (k == kk)] = mm
    GOLF['box'] = (x0, y0, x1, y1)

def point_in(x, y, poly):
    inside = False
    for (ax, ay), (bx, by) in zip(poly, poly[1:] + poly[:1]):
        if (ay > y) != (by > y) and x < ax + (y - ay) * (bx - ax) / (by - ay): inside = not inside
    return inside

def golf_trees():
    """the course's trees on the map (m), scaled like the course"""
    g = golf_course(); G = g['mod']
    return [G.to_map(u, v) for u, v in g['trees']]

CLUB_W, CLUB_D, CLUB_H = 24.0, 14.0, 7.5
def place_clubhouse(M, occ):
    """the clubhouse: a two-storey building on the park side of the ring road nearest the course's
    CLUBHOUSE spot, its front on the sidewalk; returns the building and its door (x, y, ex, ey)"""
    G = golf_course()['mod']
    cx, cy = G.to_map(*G.CLUBHOUSE)
    best = None
    for pts, cls in roads:
        if cls == 'highway': continue
        P = np.array(pts, float); sl = np.hypot(*(P[1:] - P[:-1]).T); cum = np.concatenate([[0], np.cumsum(sl)])
        if cum[-1] < CLUB_W + 6: continue
        for i in range(len(sl)):
            if sl[i] < 1e-6: continue
            t = min(max(((cx - P[i][0]) * (P[i + 1][0] - P[i][0]) + (cy - P[i][1]) * (P[i + 1][1] - P[i][1])) / sl[i] ** 2, 0), 1)
            q = P[i] + (P[i + 1] - P[i]) * t; d = math.hypot(cx - q[0], cy - q[1])
            if best is None or d < best[0]: best = (d, P, cum, cum[i] + t * sl[i], W[cls] / 2)
    d, P, cum, s0, w = best
    s0 = min(max(s0, CLUB_W / 2 + 1), cum[-1] - CLUB_W / 2 - 1)
    def at(sv):
        i = min(max(np.searchsorted(cum, sv) - 1, 0), len(cum) - 2)
        return P[i] + (P[i + 1] - P[i]) * ((sv - cum[i]) / max(cum[i + 1] - cum[i], 1e-6))
    A, B = at(s0 - CLUB_W / 2), at(s0 + CLUB_W / 2)
    tx, ty = (B - A) / np.hypot(*(B - A)); mx, my = (A + B) / 2
    nx, ny = -ty, tx
    if (cx - mx) * nx + (cy - my) * ny < 0: nx, ny = -nx, -ny          # toward the course
    def edge(q):                                          # distance from q along n to the first cell past the sidewalk
        f = 0.0
        while M[int(q[1] + ny * f), int(q[0] + nx * f)] in (ROAD, ROADC, ROADE, SIDEWALK): f += 0.25
        return f + ((q[0] - mx) * nx + (q[1] - my) * ny)
    f0 = max(edge(at(s0 + CLUB_W * k)) for k in (-0.5, -0.25, 0, 0.25, 0.5)) + 0.3
    fm = edge(at(s0)) - 0.3                               # the sidewalk's edge in front of the door
    cs = [(mx + nx * b_ + tx * a_, my + ny * b_ + ty * a_) for a_, b_ in
          ((-CLUB_W / 2, f0), (CLUB_W / 2, f0), (CLUB_W / 2, f0 + CLUB_D), (-CLUB_W / 2, f0 + CLUB_D))]
    xs = [c[0] for c in cs]; ys = [c[1] for c in cs]
    x0, x1, y0, y1 = int(min(xs)) - 1, int(max(xs)) + 2, int(min(ys)) - 1, int(max(ys)) + 2
    yy, xx = np.mgrid[y0:y1, x0:x1] + 0.5
    lo = (xx - mx) * tx + (yy - my) * ty; la = (xx - mx) * nx + (yy - my) * ny
    under = (np.abs(lo) <= CLUB_W / 2 + 1.5) & (la >= f0 - 0.4) & (la <= f0 + CLUB_D + 1.5)
    sub = M[y0:y1, x0:x1]
    keep = np.isin(sub, [ROAD, ROADC, ROADE, SIDEWALK, WATER])
    sub[under & ~keep] = LOT
    walk = (np.abs(lo) <= 2.0) & (la >= fm - 0.5) & (la < f0 + 0.5)    # a paved path from the street to the door
    sub[walk & ~keep] = SIDEWALK
    occ[y0:y1, x0:x1][under] = True
    door = (float(mx + nx * (f0 - 0.8)), float(my + ny * (f0 - 0.8)), float(-nx * 1.8), float(-ny * 1.8))
    b = dict(c=cs, h=CLUB_H, d='gull', row=0, cls='edge', fw=CLUB_W, fn=(-nx, -ny), club=True)
    print("clubhouse at", round(mx, 1), round(my, 1), "A", A.round(1), "B", B.round(1), "f0", round(f0, 1), "fm", round(fm, 1), 'door', [round(v, 1) for v in door], 'from the course spot', round(d, 1), 'm')
    return b, door

# ------------------------------------------------------------------ vector ground: 2 m cells naming their road segment
# Each 64 m chunk holds 32 x 32 cells of 2 m. A cell byte is either a background material (bit 7 set:
# lot, park, sand, water...) or the index of a road segment in the chunk's list (0..126), or 127 =
# junction asphalt (no markings). The renderer works out kerb, lane lines and the far side's surface from the
# segment's exact centre line, so edges stay sharp at any angle and the ROM holds ~1 KB per chunk.
CELL = 2.0
JUNCTION = 127
SEG_MAX = 96.0       # longer pieces are split: the renderer measures from a segment's midpoint in s32
_SEGS = None; SEG_ARC = []; SEG_ROAD = []
END_PIECE = 16.0     # a road piece ending at a junction gets a short end segment of its own (it had the crosswalk, dropped in v2.3)
def segments():
    """ground segments: road pieces split at SEG_MAX. A piece that ends at a real junction (three or more
    arms, another road among them, no highway) has its last END_PIECE metres split off: building shadows are
    worked out per segment, so they are finer there."""
    global _SEGS
    if _SEGS is not None: return _SEGS
    ends = {}
    for ri, (pts, cls) in enumerate(roads):
        for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
            if math.hypot(bx - ax, by - ay) <= 1e-3: continue
            for x, y in ((ax, ay), (bx, by)): ends.setdefault((round(x, 1), round(y, 1)), []).append((ri, cls))
    def junction(x, y):
        arms = []
        for dx in (-0.1, 0, 0.1):
            for dy in (-0.1, 0, 0.1):
                arms += ends.get((round(x + dx, 1), round(y + dy, 1)), [])
        return len(arms) >= 3 and len(set(r for r, _ in arms)) >= 2 and all(c != 'highway' for _, c in arms)
    out = []
    for ri, (pts, cls) in enumerate(roads):
        arc = 0.0
        for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
            L = math.hypot(bx - ax, by - ay)
            if L <= 1e-3: continue
            ja = cls != 'highway' and junction(ax, ay); jb = cls != 'highway' and junction(bx, by)
            cuts = []                                   # (t0, t1)
            lo, hi = 0.0, 1.0
            if L < END_PIECE * 2 - 4 and (ja or jb):
                cuts = [(0.0, 1.0)]
            else:
                if ja: cuts.append((0.0, END_PIECE / L)); lo = END_PIECE / L
                if jb: hi = 1 - END_PIECE / L
                k = max(1, int(math.ceil((hi - lo) * L / SEG_MAX)))
                for j in range(k): cuts.append((lo + (hi - lo) * j / k, lo + (hi - lo) * (j + 1) / k))
                if jb: cuts.append((hi, 1.0))
            for t0, t1 in cuts:
                out.append((ax + (bx - ax) * t0, ay + (by - ay) * t0, ax + (bx - ax) * t1, ay + (by - ay) * t1, W[cls] / 2, cls))
                SEG_ARC.append(arc + L * (t0 + t1) / 2); SEG_ROAD.append(ri)
            arc += L
    _SEGS = out
    return out

# ------------------------------------------------------------------ water only where there is a waterway (v3.10)
def fill_slivers(M):
    """strips of water under 7 m wide and puddles left between roads become the ground beside them: you fell into them in
    the middle of a street. The golf ponds stay. Runs after the buildings are placed, so those stay where they are."""
    N = MW; R = 3
    wet = M == WATER
    def spread(a, pad):                       # true where any cell within R is true
        for ax in (0, 1):
            b = np.pad(a, [(R, R) if k == ax else (0, 0) for k in (0, 1)], constant_values=pad)
            a = np.logical_or.reduce([b[k:k + N] if ax == 0 else b[:, k:k + N] for k in range(2 * R + 1)])
        return a
    wide = spread(~spread(~wet, False), True) & wet
    gm = Image.new('L', (N, N), 0); ImageDraw.Draw(gm).polygon(PARKS['golf'], fill=255)
    thin = wet & ~wide & (np.asarray(gm) == 0)
    todo = set(map(tuple, np.argwhere(thin))); fill = []
    while todo:
        c = todo.pop(); comp = [c]; st = [c]; shore = False
        while st:
            y, x = st.pop()
            for q in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
                if q in todo: todo.remove(q); comp.append(q); st.append(q)
                elif 0 <= q[0] < N and 0 <= q[1] < N and wide[q]: shore = True
        if len(comp) >= 8 or not shore: fill += comp          # (a cell or two along a real shore is only its rounding)
    # what is left of a waterway between two roads, too small to be a pond
    seen = np.zeros((N, N), bool); seen[:] = ~wide | (np.asarray(gm) > 0)
    for y0, x0 in np.argwhere(~seen & ~np.pad(wide, 1)[1:-1, :-2] & ~np.pad(wide, 1)[:-2, 1:-1]):
        if seen[y0, x0]: continue
        comp = [(int(y0), int(x0))]; seen[y0, x0] = True
        for y, x in comp:                     # (grows while it is walked; big water is given up on early)
            if len(comp) > 200: break
            for q in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
                if 0 <= q[0] < N and 0 <= q[1] < N and wide[q] and not seen[q]: seen[q] = True; comp.append(q)
        if len(comp) <= 200:
            edge = any(wide[q] and q not in set(comp) for y, x in comp for q in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)) if 0 <= q[0] < N and 0 <= q[1] < N)
            if not edge: fill += comp
    n = len(fill); ground = (LOT, PARK, SAND, GRASS)
    for c in fill: M[c] = 255
    while fill:
        put = []
        for y, x in fill:
            near = [int(M[q]) for q in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)) if 0 <= q[0] < N and 0 <= q[1] < N and int(M[q]) in ground]
            if near: put.append(((y, x), max(set(near), key=near.count)))
        if not put: put = [(c, LOT) for c in fill]
        for c, m in put: M[c] = m
        fill = [c for c in fill if M[c] == 255]
    return n

def split_at_shores(M1):
    """a ground segment has one surface beyond each sidewalk, so it is cut where water starts or stops beside it. (A whole
    piece took what lay beside its middle: water ran on along streets over dry land, and land over water.) The new
    pieces go at the end of the list: the others keep their numbers."""
    segs = segments(); n0 = len(segs)
    def wet(x, y): return not (0 <= x < MW and 0 <= y < MW) or M1[int(y), int(x)] == WATER
    for k in range(n0):
        ax, ay, bx, by, w, cls = segs[k]
        L = math.hypot(bx - ax, by - ay)
        if L < 8: continue
        tx, ty = (bx - ax) / L, (by - ay) / L; n = int(L)
        st = [tuple(wet(ax + tx * s - ty * sg * (w + 4.5), ay + ty * s + tx * sg * (w + 4.5)) for sg in (-1, 1)) for s in ((i + 0.5) * L / n for i in range(n))]
        runs = []
        for i, v in enumerate(st):
            if runs and runs[-1][0] == v: runs[-1][2] = i + 1
            else: runs.append([v, i, i + 1])
        while len(runs) > 1:                  # runs under 4 m join the longer neighbour
            i = min(range(len(runs)), key=lambda j: runs[j][2] - runs[j][1])
            if runs[i][2] - runs[i][1] >= 4: break
            j = i + 1 if i == 0 or (i + 1 < len(runs) and runs[i + 1][2] - runs[i + 1][1] > runs[i - 1][2] - runs[i - 1][1]) else i - 1
            runs[min(i, j)] = [runs[j][0], runs[min(i, j)][1], runs[max(i, j)][2]]; del runs[max(i, j)]
            i = 0
            while i + 1 < len(runs):
                if runs[i][0] == runs[i + 1][0]: runs[i][2] = runs[i + 1][2]; del runs[i + 1]
                else: i += 1
        if len(runs) < 2: continue
        mid = SEG_ARC[k]
        for q, (_, i0, i1) in enumerate(runs):
            t0, t1 = i0 / n, i1 / n
            sg = (ax + (bx - ax) * t0, ay + (by - ay) * t0, ax + (bx - ax) * t1, ay + (by - ay) * t1, w, cls)
            arc = mid + L * ((t0 + t1) / 2 - 0.5)
            if q == 0: segs[k] = sg; SEG_ARC[k] = arc
            else: segs.append(sg); SEG_ARC.append(arc); SEG_ROAD.append(SEG_ROAD[k])
    return len(segs) - n0

def build_vector(landm, M1):
    N = MW // 2
    print('water slivers filled', fill_slivers(M1), 'm2, road pieces added at shores', split_at_shores(M1))
    segs = segments()
    best = np.full((N, N), 1e9, np.float32)          # signed distance to the nearest asphalt (negative inside)
    sid = np.full((N, N), -1, np.int32)
    inside_n = np.zeros((N, N), np.uint8)
    for k, (ax, ay, bx, by, w, cls) in enumerate(segs):
        L = math.hypot(bx - ax, by - ay); tx, ty = (bx - ax) / L, (by - ay) / L
        m = w + 3.0 + CELL * 1.5
        x0, x1 = int(max(0, (min(ax, bx) - m) / CELL)), int(min(N - 1, (max(ax, bx) + m) / CELL)) + 1
        y0, y1 = int(max(0, (min(ay, by) - m) / CELL)), int(min(N - 1, (max(ay, by) + m) / CELL)) + 1
        if x1 <= x0 or y1 <= y0: continue
        yy, xx = (np.mgrid[y0:y1, x0:x1] + 0.5) * CELL
        px, py = xx - ax, yy - ay
        lon = px * tx + py * ty; lat = np.abs(-px * ty + py * tx)
        # distance from the cell centre to this segment's asphalt, measured past the segment's ends too
        over = np.maximum(np.maximum(-lon, lon - L), 0)
        dist = np.where(over > 0, np.hypot(over, np.maximum(lat - w, 0)) + 0.01, lat - w)
        reach = (dist < 3.0 + CELL) & (over < CELL * 1.2)
        b = best[y0:y1, x0:x1]; sd = sid[y0:y1, x0:x1]; inn = inside_n[y0:y1, x0:x1]
        inn[(dist < -0.3) & (over == 0)] += 1
        better = reach & (dist < b)
        b[better] = dist[better]; sd[better] = k
    cell = np.zeros((N, N), np.uint8)
    # background: sample the 1 m material map at the cell centre
    bg = M1[1::2, 1::2]
    BGCODE = {LOT: 0x80, WATER: 0x81, PARK: 0x82, SAND: 0x83, GRASS: 0x84, SIDEWALK: 0x85, GGREEN: 0x86}
    for k_, v in BGCODE.items(): cell[bg == k_] = v
    cell[(bg == ROAD) | (bg == ROADC) | (bg == ROADE)] = 0x80
    side = []                                         # surface beyond each side's sidewalk: sampled from the 1 m map
    for (ax, ay, bx, by, w, cls) in segs:
        L = math.hypot(bx - ax, by - ay); nx, ny = -(by - ay) / L, (bx - ax) / L
        mx, my = (ax + bx) / 2, (ay + by) / 2
        sm = []
        for sg in (-1, 1):
            x, y = int(mx + nx * sg * (w + 4.5)), int(my + ny * sg * (w + 4.5))
            m = M1[y, x] if 0 <= x < MW and 0 <= y < MW else WATER
            sm.append(BGCODE.get(int(m), 0x80) if m not in (ROAD, ROADC, ROADE, SIDEWALK) else 0x80)
        side.append(sm)
    return segs, sid, inside_n, cell, side

def pack_chunks(segs, sid, inside_n, cell):
    """per chunk: local segment list + 32x32 cell bytes; identical chunks shared"""
    N = MW // 2; T = 32; NC = N // T
    chunks = []; table = []; index = {}
    for cj in range(NC):
        for ci in range(NC):
            sl = (slice(cj * T, cj * T + T), slice(ci * T, ci * T + T))
            s_ = sid[sl]; c_ = cell[sl].copy(); n_ = inside_n[sl]
            ids = sorted(set(int(v) for v in s_.ravel() if v >= 0))
            loc = {g: i for i, g in enumerate(ids)}
            if len(ids) > 126: raise SystemExit('chunk %d,%d has %d segments' % (ci, cj, len(ids)))
            for (y, x), g in np.ndenumerate(s_):
                if g >= 0: c_[y, x] = loc[g]
            c_[n_ >= 2] = JUNCTION
            key = (tuple(ids), c_.tobytes())
            if key not in index:
                index[key] = len(chunks); chunks.append((ids, c_))
            table.append(index[key])
    return chunks, table

BGRGB = {0x80: (196, 188, 172), 0x81: (60, 104, 150), 0x82: (92, 140, 74), 0x83: (226, 210, 160), 0x84: (100, 150, 80), 0x85: (160, 158, 152), 0x86: (118, 178, 96)}
def decode_preview(chunks, table, segs, side, x0, y0, size, ppm):
    """draw the ground the way the game will: what the renderer computes per pixel"""
    n = size * ppm; img = np.zeros((n, n, 3), np.uint8)
    NC = MW // 64
    for j in range(n):
        y = y0 + (j + 0.5) / ppm
        for i in range(n):
            x = x0 + (i + 0.5) / ppm
            ch = table[int(y // 64) * NC + int(x // 64)]
            ids, cells = chunks[ch]
            c = cells[int(y % 64 // 2), int(x % 64 // 2)]
            if c >= 0x80: img[j, i] = BGRGB.get(int(c), (255, 0, 255)); continue
            if c == JUNCTION: img[j, i] = (88, 88, 94); continue
            ax, ay, bx, by, w, cls = segs[ids[c]]
            L = math.hypot(bx - ax, by - ay); tx, ty = (bx - ax) / L, (by - ay) / L
            lon = (x - ax) * tx + (y - ay) * ty; lat = -(x - ax) * ty + (y - ay) * tx; al = abs(lat)
            if al <= w:
                col = (88, 88, 94)
                if cls == 'avenue' or cls == 'highway':
                    if al < 0.25: col = (226, 190, 60)
                    elif abs(al - w / 2) < 0.08 and (lon % 9.0) < 4.5: col = (230, 230, 230)
                elif cls != 'lane' and al < 0.08 and (lon % 9.0) < 4.5: col = (226, 190, 60)
                if w - 0.55 < al < w - 0.4 and cls in ('highway', 'avenue'): col = (230, 230, 230)
            elif al <= w + 3.0 and cls != 'highway': col = (164, 162, 156) if al > w + 0.25 else (120, 118, 114)
            else: col = BGRGB.get(side[ids[c]][1 if lat > 0 else 0], (255, 0, 255))
            img[j, i] = col
    return Image.fromarray(img)

# ------------------------------------------------------------------ buildings: quads facing their street
DSTYLE = {   # district: (frontage m, depth m, gap m, height range m, tall chance, tall range)
    'downtown':   ((14, 30), (16, 34), 0.0, (22, 44), 0.35, (44, 64)),
    'oldtown':    ((10, 20), (12, 22), 0.0, (12, 30), 0.15, (30, 44)),
    'heights':    ((10, 16), (12, 18), 0.0, (9, 15), 0.12, (18, 24)),
    'industrial': ((24, 44), (20, 40), 3.0, (8, 14), 0.12, (18, 26)),
    'brookside':  ((10, 16), (12, 18), 0.0, (9, 15), 0.10, (18, 24)),
    'seaside':    ((12, 20), (12, 20), 2.0, (6, 12), 0.10, (14, 20)),
    'cliffside':  ((10, 14), (10, 14), 6.0, (6, 9), 0.05, (10, 14)),
    'gull':       ((9, 13), (9, 13), 4.0, (6, 9), 0.0, (6, 9)),
}
_DLAB = None
def district_at(x, y):
    """district name at a map point (a label raster, first polygon in DIST wins as in the old test)"""
    global _DLAB
    if _DLAB is None:
        im = Image.new('L', (MW, MW), 0); dr = ImageDraw.Draw(im)
        names = list(DIST)
        for i in range(len(names) - 1, -1, -1): dr.polygon(DIST[names[i]], fill=i + 1)
        _DLAB = (np.asarray(im), [None] + names)
    xi, yi = int(x), int(y)
    if not (0 <= xi < MW and 0 <= yi < MW): return None
    return _DLAB[1][_DLAB[0][yi, xi]]

DIST_IDS = list(DIST)          # the game's district numbers (newmap_gen.h NM_D_*)
def district_chunks(M):
    """per 64 m chunk: the district holding most of its land, or 255 (all water); and per district
    the bounding box of its outline (m)"""
    district_at(0, 0)
    lab = _DLAB[0].astype(np.int32) - 1
    lab[M == WATER] = -1
    out = bytearray()
    for j in range(NC):
        for i in range(NC):
            t = lab[j * 64:(j + 1) * 64, i * 64:(i + 1) * 64]
            v = t[t >= 0]
            out.append(int(np.bincount(v).argmax()) if v.size else 255)
    boxes = []
    for n in DIST_IDS:
        xs = [p[0] for p in DIST[n]]; ys = [p[1] for p in DIST[n]]
        boxes.append((min(xs), min(ys), max(xs), max(ys)))
    return bytes(out), boxes

def place_buildings(M):
    """Rows of buildings along every street, walked by arc length so curved lanes get them too.
    Each building is a rectangle whose front edge is the chord between two points on the centre
    line, pushed out past the sidewalk; it is kept only if every 1 m cell under it is free lot."""
    occ = (M != LOT).copy()
    r = random.Random(77)
    out = []
    order = sorted(range(len(roads)), key=lambda i: ({'avenue': 0, 'street': 1, 'edge': 2, 'lane': 3, 'highway': 9}[roads[i][1]], i))
    DEEP = {'downtown': 2, 'oldtown': 2, 'industrial': 1}       # extra rows behind the front one
    for row in range(3):
        for ri in order:
            pts, cls = roads[ri]
            if cls == 'highway': continue
            w = W[cls] / 2
            P = np.array(pts, float)
            seg = np.hypot(*(P[1:] - P[:-1]).T); cum = np.concatenate([[0], np.cumsum(seg)])
            tot = cum[-1]
            def at(s):
                i = min(max(np.searchsorted(cum, s) - 1, 0), len(seg) - 1)
                t = (s - cum[i]) / max(seg[i], 1e-6)
                return P[i] + (P[i + 1] - P[i]) * t
            for sg in (-1, 1):
                lon = r.uniform(0, 4)
                while lon < tot - 6:
                    A = at(lon)
                    f = None
                    probe = at(min(lon + 8, tot)) - A; pl = math.hypot(*probe)
                    if pl < 1e-3: break
                    tx, ty = probe / pl; nx, ny = -ty, tx
                    d = district_at(A[0] + nx * sg * (w + 10), A[1] + ny * sg * (w + 10))
                    if d is None or row > DEEP.get(d, 0): lon += 8; continue
                    fr, dp, gap, hr, tc, th = DSTYLE[d]
                    f = min(r.uniform(*fr), tot - lon)
                    if f < 7: break
                    B = at(lon + f); ch = B - A; cl = math.hypot(*ch)
                    if cl < 6: lon += 3; continue
                    tx, ty = ch / cl; nx, ny = -ty, tx
                    # how far the centre line bulges toward this side between A and B (keep the front off the road)
                    bul = 0.0
                    for k in (0.25, 0.5, 0.75):
                        Q = at(lon + f * k) - A
                        bul = max(bul, (Q[0] * nx + Q[1] * ny) * sg)
                    f0 = w + 3.4 + bul + row * 26
                    dep = r.uniform(*dp)
                    ok = False
                    for shrink in (1.0, 0.75, 0.55):
                        dd = dep * shrink
                        if dd < 8: break
                        cs = [(A[0] + nx * sg * b_ + tx * a_, A[1] + ny * sg * b_ + ty * a_) for a_, b_ in ((0, f0), (cl, f0), (cl, f0 + dd), (0, f0 + dd))]
                        xs = [c[0] for c in cs]; ys = [c[1] for c in cs]
                        x0, x1, y0, y1 = int(min(xs)), int(max(xs)) + 1, int(min(ys)), int(max(ys)) + 1
                        if x0 < 0 or y0 < 0 or x1 >= MW or y1 >= MW: break
                        yy, xx = np.mgrid[y0:y1, x0:x1] + 0.5
                        px, py = xx - A[0], yy - A[1]
                        lo = px * tx + py * ty; la = (px * nx + py * ny) * sg
                        cov = (lo >= 0.2) & (lo <= cl - 0.2) & (la >= f0 + 0.2) & (la <= f0 + dd - 0.2)
                        # a little ring of free lot round deeper rows, so back buildings never touch the front ones' backs oddly
                        if not occ[y0:y1, x0:x1][cov].any():
                            ok = True; break
                    if not ok:
                        lon += 3; continue
                    o = occ[y0:y1, x0:x1]; o[cov] = True
                    h = r.uniform(*th) if r.random() < tc else r.uniform(*hr)
                    if d == 'downtown':                       # tallest toward the middle of downtown
                        k = math.exp(-((A[0] - 1150 - OFS) ** 2 + (A[1] - 1250 - OFS) ** 2) / (2 * 350.0 ** 2)); h = h * (0.7 + 0.5 * k)
                    out.append(dict(c=cs, h=round(h, 1), d=d, row=row, cls=cls, fw=cl, fn=(-nx * sg, -ny * sg)))
                    lon += f + gap
    return out, occ

# ------------------------------------------------------------------ shops: doors on a street frontage
SHOP_GUN, SHOP_STORE, SHOP_PAWN, SHOP_CARS, SHOP_BOWL, SHOP_POOL, SHOP_CLUB, SHOP_GOLF, SHOP_SAFE, SHOP_MOD, SHOP_CLOTHES = range(11)
# (district, type), in the game's shop order: shop 0 is a pool hall and shop 1 a bowling alley (host keys
# 0xF10 + i), the four strip clubs are shops 32-35 (DEBUG_SHOP=33)
SHOP_TAB = [('oldtown', SHOP_POOL), ('oldtown', SHOP_BOWL),
            ('downtown', SHOP_POOL), ('downtown', SHOP_BOWL), ('heights', SHOP_POOL), ('industrial', SHOP_BOWL),
            ('brookside', SHOP_POOL), ('brookside', SHOP_BOWL), ('seaside', SHOP_POOL),
            ('oldtown', SHOP_GUN), ('oldtown', SHOP_STORE), ('oldtown', SHOP_STORE), ('oldtown', SHOP_PAWN), ('oldtown', SHOP_CARS),
            ('downtown', SHOP_STORE), ('downtown', SHOP_STORE), ('downtown', SHOP_GUN), ('downtown', SHOP_PAWN), ('downtown', SHOP_CARS),
            ('industrial', SHOP_GUN), ('industrial', SHOP_STORE), ('industrial', SHOP_CARS),
            ('heights', SHOP_STORE), ('heights', SHOP_STORE), ('heights', SHOP_GUN), ('heights', SHOP_PAWN),
            ('brookside', SHOP_STORE), ('brookside', SHOP_PAWN), ('seaside', SHOP_STORE),
            ('cliffside', SHOP_STORE), ('gull', SHOP_STORE), ('gull', SHOP_GUN),
            ('oldtown', SHOP_CLUB), ('downtown', SHOP_CLUB), ('industrial', SHOP_CLUB), ('brookside', SHOP_CLUB)]

# Keep the golf clubhouse at index 36 and all existing doors in place.
OUTER_SHOPS = [('cliffside', SHOP_BOWL), ('cliffside', SHOP_POOL), ('cliffside', SHOP_CARS),
               ('industrial', SHOP_POOL), ('brookside', SHOP_CARS), ('seaside', SHOP_BOWL)]

# v3.0: every district has a home, a workshop, clothes and things to do. Safehouses come first, in the order of the
# game's district numbers (DIST): safehouse k is shop NM_SAFE0 + k. After the older shops, so none of those move.
HOME_SHOPS = [(d, SHOP_SAFE) for d in ('heights', 'downtown', 'oldtown', 'industrial', 'brookside', 'seaside', 'cliffside', 'gull')]
MORE_SHOPS = [(d, SHOP_MOD) for d in ('oldtown', 'heights', 'downtown', 'industrial', 'brookside', 'seaside', 'cliffside', 'gull')] + \
             [(d, SHOP_CLOTHES) for d in ('oldtown', 'downtown', 'brookside', 'seaside', 'cliffside', 'gull')] + \
             [('heights', SHOP_BOWL), ('industrial', SHOP_PAWN), ('brookside', SHOP_GUN), ('seaside', SHOP_GUN), ('seaside', SHOP_PAWN),
              ('cliffside', SHOP_GUN), ('cliffside', SHOP_STORE), ('gull', SHOP_POOL), ('gull', SHOP_BOWL), ('gull', SHOP_PAWN)]
# Roman's Auto and the room over it: by the start of the game
NEAR_START = {('oldtown', SHOP_SAFE), ('oldtown', SHOP_MOD)}

def place_shops(M, blds, trees, lamps, start):
    """one door per SHOP_TAB entry: the middle of a front-row building's street face, 0.8 m out on the
    sidewalk, spread out (at least 140 m from other shops where the district allows), clear of trees and lamps.
    Returns (x, y, ex, ey, type): ex, ey = the step out of the door toward the street (m)."""
    r = random.Random(61)
    props = [(x, y) for x, y, k in trees] + [(x, y) for x, y, h in lamps]
    PG = {}
    for x, y in props: PG.setdefault((int(x) // 16, int(y) // 16), []).append((x, y))
    def clear(x, y):
        for i in range(int(x) // 16 - 1, int(x) // 16 + 2):
            for j in range(int(y) // 16 - 1, int(y) // 16 + 2):
                for px, py in PG.get((i, j), ()):
                    if math.hypot(px - x, py - y) < 3.0: return False
        return True
    cand = {}
    for b in blds:
        if b.get('rail') or b.get('club') or b['row'] != 0 or b['fw'] < 10 or b['cls'] == 'highway': continue
        c = b['c']; nx, ny = b['fn']
        mx, my = (c[0][0] + c[1][0]) / 2 + nx * 0.8, (c[0][1] + c[1][1]) / 2 + ny * 0.8
        xi, yi = int(mx), int(my)
        if not (0 <= xi < MW and 0 <= yi < MW) or M[yi, xi] != SIDEWALK: continue
        # the step out lands on sidewalk too
        if M[int(my + ny * 1.8), int(mx + nx * 1.8)] != SIDEWALK or not clear(mx, my): continue
        cand.setdefault(b['d'], []).append((mx, my, nx, ny))
    for d in cand: r.shuffle(cand[d])
    out = []
    assert [d for d, _ in HOME_SHOPS] == DIST_IDS
    for d, t in SHOP_TAB + OUTER_SHOPS + HOME_SHOPS + MORE_SHOPS:
        best = None
        if (d, t) in NEAR_START:
            near = sorted(cand[d], key=lambda c: math.hypot(c[0] - start[0], c[1] - start[1]))
            best = next(c for c in near if all(math.hypot(c[0] - o[0], c[1] - o[1]) >= 16 for o in out))
            out.append((best[0], best[1], best[2] * 1.8, best[3] * 1.8, t)); continue
        for sep in (140, 90, 50, 20):
            for mx, my, nx, ny in cand.get(d, ()):
                if all(math.hypot(mx - o[0], my - o[1]) >= sep for o in out):
                    best = (mx, my, nx, ny); break
            if best: break
        if best is None: raise SystemExit('no shop spot in ' + d)
        mx, my, nx, ny = best
        out.append((mx, my, nx * 1.8, ny * 1.8, t))
    return out

# ------------------------------------------------------------------ trees, lamps
def place_trees(M, occ):
    """park trees (dense, kept off the park drives), trees in yards and on the open hillsides,
    and street trees on the residential sidewalks"""
    r = random.Random(91)
    occ = occ.copy()
    out = []
    def free(x, y, rad):
        x0, x1, y0, y1 = int(x - rad), int(x + rad) + 1, int(y - rad), int(y + rad) + 1
        if x0 < 0 or y0 < 0 or x1 >= MW or y1 >= MW: return False
        return not occ[y0:y1, x0:x1].any()
    def put(x, y, rad, kind):
        out.append((x, y, kind))
        occ[int(y - rad):int(y + rad) + 1, int(x - rad):int(x + rad) + 1] = True
    occ[M == PARK] = False                                # park lawn is open ground for trees
    park = (M == PARK)
    ys, xs = np.nonzero(park[::4, ::4])
    gx0, gy0, gx1, gy1 = GOLF['box']
    for j in r.sample(range(len(xs)), len(xs)):
        x, y = xs[j] * 4 + r.uniform(0, 4), ys[j] * 4 + r.uniform(0, 4)
        if r.random() < 0.16 and park[int(y), int(x)] and free(x, y, 4.0):
            if gx0 <= x < gx1 and gy0 <= y < gy1 and point_in(x, y, PARKS['golf']): continue    # the course has its own
            put(x, y, 4.0, 0)
    for x, y in golf_trees():                             # the course's trees, in the rough clear of play
        if park[int(y), int(x)] and free(x, y, 2.4): put(x, y, 2.4, 0)
    # yards and open land: back gardens (heights, brookside, cliffside, gull, seaside)
    lot = (M == LOT) & ~occ
    ys, xs = np.nonzero(lot[::6, ::6])
    for j in r.sample(range(len(xs)), len(xs)):
        x, y = xs[j] * 6 + r.uniform(0, 6), ys[j] * 6 + r.uniform(0, 6)
        d = district_at(x, y)
        dens = {'cliffside': 0.22, 'gull': 0.25, 'heights': 0.10, 'brookside': 0.07, 'seaside': 0.08}.get(d, 0.0)
        if r.random() < dens and free(x, y, 3.5): put(x, y, 3.5, 0)
    # street trees: on the outer edge of the sidewalk, every 14 m or so
    for pts, cls in roads:
        if cls in ('highway', 'avenue'): continue
        w = W[cls] / 2
        for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
            L = math.hypot(bx - ax, by - ay)
            if L < 20: continue
            tx, ty = (bx - ax) / L, (by - ay) / L; nx, ny = -ty, tx
            for sg in (-1, 1):
                lon = r.uniform(6, 12)
                while lon < L - 6:
                    x, y = ax + tx * lon + nx * sg * (w + 2.3), ay + ty * lon + ny * sg * (w + 2.3)
                    d = district_at(x, y)
                    if d in ('brookside', 'heights', 'seaside', 'oldtown') and r.random() < 0.7:
                        xi, yi = int(x), int(y)
                        if 0 <= xi < MW and 0 <= yi < MW and M[yi, xi] == SIDEWALK: out.append((x, y, 1))
                    lon += r.uniform(12, 17)
    return out

def place_lamps(M):
    """street lamps on the kerb, staggered on alternate sides every ~32 m; head = the angle they face"""
    out = []
    r = random.Random(23)
    for pts, cls in roads:
        w = W[cls] / 2
        P = np.array(pts, float); seg = np.hypot(*(P[1:] - P[:-1]).T); cum = np.concatenate([[0], np.cumsum(seg)])
        s_, side = r.uniform(4, 20), 1
        while s_ < cum[-1] - 4:
            i = min(np.searchsorted(cum, s_) - 1, len(seg) - 1); i = max(i, 0)
            t = (s_ - cum[i]) / max(seg[i], 1e-6)
            a = P[i] + (P[i + 1] - P[i]) * t; tx, ty = (P[i + 1] - P[i]) / max(seg[i], 1e-6); nx, ny = -ty, tx
            off = (w + 0.7) if cls != 'highway' else (w + 0.4)
            x, y = a[0] + nx * side * off, a[1] + ny * side * off
            xi, yi = int(x), int(y)
            if 0 <= xi < MW and 0 <= yi < MW and M[yi, xi] in (SIDEWALK, LOT, PARK, GRASS):
                out.append((x, y, math.atan2(-ny * side, -nx * side)))   # facing the road
            s_ += 32 if cls != 'highway' else 48
            side = -side
    return out

# street, park and beach furniture (v2.35): kinds in the order of game.c's furn_kind[]
F_SIGNAL, F_HYDRANT, F_TRASH, F_UTIL, F_BAGS, F_BENCH, F_MAIL, F_NEWS, F_PLANTER, F_BUSH, F_FLOWER, F_PICNIC, F_GUARD, F_UMB = range(14)
def place_furniture(M, trees, lamps, shops, on_asphalt):
    """(x, y, facing, kind). Pavements: kerb side (hydrants, mail and news boxes, cans) and house side (benches,
    planters, utility boxes, bags), never in a junction, a doorway or on top of a tree or a lamp. Signals where
    an avenue meets another street. Parks: benches on the paths, bushes, flowers, picnic tables. The beach:
    rows of umbrellas and lifeguard chairs. Has its own random numbers, so nothing else on the map moves."""
    r = random.Random(235); out = []; near = {}
    def mark(x, y, rad): near.setdefault((int(x) >> 3, int(y) >> 3), []).append((x, y, rad))
    for x, y, k in trees: mark(x, y, 1.1)
    for x, y, h in lamps: mark(x, y, 0.8)
    for s in shops: mark(s[0], s[1], 4.5); mark(s[0] + s[2], s[1] + s[3], 3.0)
    def mat(x, y): return int(M[int(y), int(x)]) if 0 <= x < MW and 0 <= y < MW else WATER
    def put(x, y, hd, kind, rad, on):
        i, j = int(x) >> 3, int(y) >> 3
        if mat(x, y) not in on or on_asphalt(x, y): return False
        for a in range(i - 1, i + 2):
            for b in range(j - 1, j + 2):
                for px, py, pr in near.get((a, b), ()):
                    if math.hypot(px - x, py - y) < pr + rad: return False
        mark(x, y, rad); out.append((x, y, hd, kind)); return True
    # signals
    ends = {}
    for pts, cls in roads:
        for a, b in ((pts[0], pts[1]), (pts[-1], pts[-2])): ends.setdefault((round(a[0]), round(a[1])), []).append((a, b, cls))
    for arms in ends.values():
        if len(arms) < 3 or not any(c == 'avenue' for _, _, c in arms) or any(c == 'highway' for _, _, c in arms): continue
        for a, b, cls in arms:
            if cls != 'avenue': continue                       # one for each way along the avenue
            L = math.hypot(a[0] - b[0], a[1] - b[1]); dx, dy = (a[0] - b[0]) / L, (a[1] - b[1]) / L     # the way its traffic goes
            wx = max(W[c] for _, _, c in arms if c) / 2
            for f, g in ((wx + 0.9, W[cls] / 2 + 0.9), (wx + 1.6, W[cls] / 2 + 1.6), (wx + 2.4, W[cls] / 2 + 2.2)):
                if put(a[0] + dx * f + dy * g, a[1] + dy * f - dx * g, math.atan2(dx, -dy), F_SIGNAL, 0.6, (SIDEWALK,)): break
    # pavements
    kerb = {'downtown': ((F_HYDRANT, 3), (F_TRASH, 4), (F_MAIL, 3), (F_NEWS, 5)), 'industrial': ((F_HYDRANT, 3), (F_TRASH, 3), (F_BAGS, 3)),
            'oldtown': ((F_HYDRANT, 3), (F_TRASH, 4), (F_NEWS, 2), (F_MAIL, 2), (F_BAGS, 3))}
    wall = {'downtown': ((F_PLANTER, 5), (F_BENCH, 4), (F_UTIL, 2)), 'industrial': ((F_UTIL, 4), (F_BAGS, 4), (F_TRASH, 2)),
            'oldtown': ((F_UTIL, 2), (F_BENCH, 3), (F_BAGS, 4), (F_PLANTER, 2))}
    kerb0 = ((F_HYDRANT, 4), (F_TRASH, 4), (F_MAIL, 3), (F_NEWS, 1)); wall0 = ((F_BENCH, 4), (F_PLANTER, 4), (F_UTIL, 2), (F_BUSH, 2))
    rad = {F_BENCH: 1.3, F_PLANTER: 1.2, F_PICNIC: 1.8, F_BUSH: 1.0, F_FLOWER: 1.0, F_BAGS: 0.8, F_UMB: 2.0, F_GUARD: 2.5}
    def pick(tab): return r.choices([k for k, _ in tab], [n for _, n in tab])[0]
    for pts, cls in roads:
        if cls == 'highway': continue
        w = W[cls] / 2
        for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
            L = math.hypot(bx - ax, by - ay)
            if L < 16: continue
            tx, ty = (bx - ax) / L, (by - ay) / L
            for sg in (-1, 1):
                nx, ny = -ty * sg, tx * sg; lon = r.uniform(6, 20)
                while lon < L - 6:
                    px, py = ax + tx * lon, ay + ty * lon; d = district_at(px, py)
                    if r.random() < 0.58:                             # facing the pavement's middle: people use them from there
                        k = pick(kerb.get(d, kerb0)); put(px + nx * (w + 0.75), py + ny * (w + 0.75), math.atan2(ny, nx), k, rad.get(k, 0.6), (SIDEWALK,))
                    else:
                        k = pick(wall.get(d, wall0)); put(px + nx * (w + 2.45), py + ny * (w + 2.45), math.atan2(-ny, -nx), k, rad.get(k, 0.6), (SIDEWALK,))
                    lon += r.uniform(17, 31) * (1.4 if d == 'downtown' else 1)
    # parks
    ys, xs = np.nonzero(M[::3, ::3] == PARK); gx0, gy0, gx1, gy1 = GOLF['box']
    for j in r.sample(range(len(xs)), len(xs)):
        x, y = xs[j] * 3 + r.uniform(0, 3), ys[j] * 3 + r.uniform(0, 3)
        if gx0 <= x < gx1 and gy0 <= y < gy1 and point_in(x, y, PARKS['golf']): continue
        path = [(dx, dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)) if mat(x + dx * 3, y + dy * 3) in (SIDEWALK, PATH, ROAD)]
        q = r.random()
        if path:
            if q < 0.10: put(x, y, math.atan2(path[0][1], path[0][0]), F_BENCH, 5.0, (PARK,))
            elif q < 0.22: put(x, y, 0, r.choice((F_FLOWER, F_FLOWER, F_BUSH)), 1.5, (PARK,))
        elif q < 0.025: put(x, y, r.uniform(0, 6.28), F_BUSH, 2.0, (PARK,))
        elif q < 0.045: put(x, y, r.uniform(0, 6.28), F_FLOWER, 2.0, (PARK,))
        elif q < 0.050: put(x, y, r.uniform(0, 6.28), F_PICNIC, 6.0, (PARK,))
    # beach
    ys, xs = np.nonzero(M[::4, ::4] == SAND)
    for j in r.sample(range(len(xs)), len(xs)):
        x, y = xs[j] * 4 + 2, ys[j] * 4 + 2
        if gx0 <= x < gx1 and gy0 <= y < gy1 and point_in(x, y, PARKS['golf']): continue
        if any(mat(x + dx, y + dy) != SAND for dx in (-4, 0, 4) for dy in (-4, 0, 4)): continue
        q = r.random()
        if q < 0.02: put(x, y, r.uniform(0, 6.28), F_GUARD, 18.0, (SAND,))
        elif q < 0.45: put(x + r.uniform(-1, 1), y + r.uniform(-1, 1), 0, F_UMB + r.randrange(3), 4.0, (SAND,))
    return out

RAIL_H, RAIL_T, RAIL_MAX, RAIL_STYLE = 1.0, 1.2, 48.0, 6     # guard rails: height, depth (toward the water, so fast cars can't pass through), longest piece (m)
def place_rails(M):
    """guard rails wherever a road runs beside water (bridges, quays): at the outer edge of the sidewalk
    (highways: the edge of the asphalt), in straight pieces of at most RAIL_MAX m. Each piece is a thin
    low quad drawn and collided like a building (flags bit 1); it reaches RAIL_T m out over the water."""
    out = []
    def mat(x, y):
        xi, yi = int(x), int(y)
        return int(M[yi, xi]) if 0 <= xi < MW and 0 <= yi < MW else WATER
    # other roads' asphalt and sidewalks (v3.10: a bridge's sidewalk is not in the 1 m map, which has water there: rails
    # of the road it meets ran on across it)
    near = {}
    for ri, (pts, cls) in enumerate(roads):
        r = W[cls] / 2 + (0 if cls == 'highway' else 3.0)
        for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
            for cx in range(int((min(ax, bx) - r) // 32), int((max(ax, bx) + r) // 32) + 1):
                for cy in range(int((min(ay, by) - r) // 32), int((max(ay, by) + r) // 32) + 1): near.setdefault((cx, cy), []).append((ri, ax, ay, bx, by, r))
    def paved(x, y, me):
        for ri, ax, ay, bx, by, r in near.get((int(x // 32), int(y // 32)), ()):
            if ri == me: continue
            L2 = (bx - ax) ** 2 + (by - ay) ** 2
            if L2 < 1e-6: continue
            t = ((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / L2
            if 0 <= t <= 1 and math.hypot(x - ax - (bx - ax) * t, y - ay - (by - ay) * t) < r - 0.3: return True
        return False
    for me, (pts, cls) in enumerate(roads):
        w = W[cls] / 2
        hw = cls == 'highway'
        off = w - 0.3 if hw else w + 2.7                      # a little inside the edge: no strip of water shows in front of the rail
        so = w + 0.1 if hw else w + 3.0                         # where the ground is tested for water
        P = np.array(pts, float); seg = np.hypot(*(P[1:] - P[:-1]).T); cum = np.concatenate([[0], np.cumsum(seg)])
        if cum[-1] < 8: continue
        ss = np.linspace(0.0, cum[-1], max(2, int(cum[-1] / 2) + 1))      # to the very ends (v2.33: there were gaps where two roads join)
        for side in (1, -1):
            pts_, oks = [], []
            def sample(s_):
                i = max(0, min(int(np.searchsorted(cum, s_) - 1), len(seg) - 1))
                t = (s_ - cum[i]) / max(seg[i], 1e-6)
                a = P[i] + (P[i + 1] - P[i]) * t; tx, ty = (P[i + 1] - P[i]) / max(seg[i], 1e-6)
                nx, ny = -ty * side, tx * side
                def at(d): return mat(a[0] + nx * d, a[1] + ny * d)
                ok = at(so + 1.0) == WATER and at(so + 2.0) == WATER
                if ok and not hw: ok = at(so - 1.0) in (SIDEWALK, WATER) and at(so - 2.5) in (SIDEWALK, WATER)
                if ok and paved(a[0] + nx * (off + 0.5), a[1] + ny * (off + 0.5), me): ok = None
                return (a[0] + nx * off, a[1] + ny * off, nx, ny), ok
            for s_ in ss: p_, ok = sample(s_); pts_.append(p_); oks.append(ok)
            for k in range(len(ss)):                     # up to the very corner where the other road's pavement starts
                for d in (1, -1):
                    if oks[k] is None and 0 <= k + d < len(ss) and oks[k + d]:
                        g, b_ = ss[k + d], ss[k]
                        for _ in range(4):
                            m_ = (g + b_) / 2
                            if sample(m_)[1]: g = m_
                            else: b_ = m_
                        if abs(g - ss[k + d]) > 0.2: pts_[k] = sample(g)[0]; oks[k] = 3; break
            for k in range(1, len(oks) - 1):             # one odd sample (1 m cell rounding) does not break a rail
                if oks[k] is False and oks[k - 1] and oks[k + 1]: oks[k] = 2
            run = []
            for p_, ok in zip(pts_ + [None], oks + [False]):
                if ok: run.append(p_); continue
                if len(run) >= 3: out.extend(_rail_pieces(run))
                run = []
    return out

def _rail_pieces(run):
    """split a run of rail points into straight pieces (chord within 0.25 m of every point, at most RAIL_MAX m)"""
    pieces = []; i = 0
    while i < len(run) - 1:
        j = i + 1
        while j + 1 < len(run):
            ax, ay = run[i][:2]; bx, by = run[j + 1][:2]; L = math.hypot(bx - ax, by - ay)
            if L > RAIL_MAX: break
            if any(abs((run[k][0] - ax) * (by - ay) - (run[k][1] - ay) * (bx - ax)) / max(L, 1e-6) > 0.25 for k in range(i + 1, j + 1)): break
            j += 1
        (ax, ay, nx, ny), (bx, by) = run[i], run[j][:2]
        L = math.hypot(bx - ax, by - ay)
        if L > 0.5:
            ux, uy = -(by - ay) / L, (bx - ax) / L          # chord normal, turned toward the water
            if ux * nx + uy * ny < 0: ux, uy = -ux, -uy
            T = RAIL_T
            pieces.append({'c': [(ax, ay), (bx, by), (bx + ux * T, by + uy * T), (ax + ux * T, ay + uy * T)], 'h': RAIL_H, 'd': 'rail', 'rail': True,
                           'jA': i > 0, 'jB': j < len(run) - 1})     # ends joined to the next piece: those end faces are never seen
        i = j
    return pieces

# ------------------------------------------------------------------ heights (8 m cells)
HCELL = 8
def build_heights(landm):
    """the Heights and Cliffside are hilly, Gull Island gently rolling; every other district is exactly flat.
    Heights fall to quay level (1.5 m) within ~60 m of the water."""
    N = MW // HCELL
    yy, xx = (np.mgrid[0:N, 0:N] + 0.5) * HCELL
    H = np.zeros((N, N))
    for cx, cy, R, hh in ((1150, 380, 340, 26), (1330, 560, 150, 9), (230, 700, 300, 30), (300, 1250, 300, 22), (280, 1800, 220, 14), (470, 2430, 240, 6)):
        cx += OFS; cy += OFS
        d = np.hypot(xx - cx, yy - cy) / R
        H += hh * np.where(d < 1, 0.5 * (1 + np.cos(np.pi * np.minimum(d, 1))), 0)
    lab = np.zeros((N, N), object)
    for j in range(N):
        for i in range(N): lab[j, i] = district_at(xx[j, i], yy[j, i])
    hilly = np.isin(lab, ['heights', 'cliffside', 'gull'])
    H[~hilly] = 0
    # distance to water (in cells), so slopes ease off toward the shore
    lw = landm[HCELL // 2::HCELL, HCELL // 2::HCELL][:N, :N]
    dist = np.where(lw & hilly, 99, 0).astype(float)      # cells to the nearest water or flat district
    for _ in range(12):
        d2 = dist.copy()
        d2[1:, :] = np.minimum(d2[1:, :], dist[:-1, :] + 1); d2[:-1, :] = np.minimum(d2[:-1, :], dist[1:, :] + 1)
        d2[:, 1:] = np.minimum(d2[:, 1:], dist[:, :-1] + 1); d2[:, :-1] = np.minimum(d2[:, :-1], dist[:, 1:] + 1)
        dist = d2
    H *= np.clip((dist - 1) / 9.0, 0, 1)                # eases to zero over ~80 m: no step at a district edge
    # soften the step where a hilly district meets a flat one
    for _ in range(3):
        Hs = H.copy(); Hs[1:-1, 1:-1] = (H[1:-1, 1:-1] * 4 + H[:-2, 1:-1] + H[2:, 1:-1] + H[1:-1, :-2] + H[1:-1, 2:]) / 8
        H = np.where(hilly, Hs, 0)
    # slope limit: at most 18% between neighbouring cells, measured from the flat land and the water
    H[~(hilly & lw)] = 0
    step = 0.18 * HCELL
    for _ in range(60):
        Hn = H.copy()
        Hn[1:, :] = np.minimum(Hn[1:, :], H[:-1, :] + step); Hn[:-1, :] = np.minimum(Hn[:-1, :], H[1:, :] + step)
        Hn[:, 1:] = np.minimum(Hn[:, 1:], H[:, :-1] + step); Hn[:, :-1] = np.minimum(Hn[:, :-1], H[:, 1:] + step)
        if np.array_equal(Hn, H): break
        H = Hn
    Hs = H.copy(); Hs[1:-1, 1:-1] = (H[1:-1, 1:-1] * 4 + H[:-2, 1:-1] + H[2:, 1:-1] + H[1:-1, :-2] + H[1:-1, 2:]) / 8
    H = np.where(hilly & lw, Hs, 0)
    H = H + 1.5                                           # quay level on land and water alike: views of flat districts and the sea stay flat (fast path)
    return np.clip(np.round((H + 1.0) * 4), 0, 255).astype(np.uint8)   # same code as terrain_hc: (height + 1 m) * 4

def h_at(HC, x, y):
    N = HC.shape[0]
    u, v = min(max(x / HCELL, 0), N - 1.001), min(max(y / HCELL, 0), N - 1.001)
    i, j = int(u), int(v); fx, fy = u - i, v - j
    a = HC[j, i] * (1 - fx) + HC[j, i + 1] * fx; b = HC[j + 1, i] * (1 - fx) + HC[j + 1, i + 1] * fx
    return (a * (1 - fy) + b * fy) / 4.0 - 1.0

# ------------------------------------------------------------------ radar (2 m texels, radar palette)
def build_radar(M, blds):
    """1 block, 2 road, 3 water, 10 sidewalk, 11 green, 12 sand; buildings drawn as block"""
    N = MW // 2
    m = M[0::2, 0::2]
    rd = np.full((N, N), 1, np.uint8)
    rd[(m == WATER)] = 3; rd[m == SIDEWALK] = 10; rd[(m == PARK) | (m == GRASS) | (m == GGREEN)] = 11; rd[m == SAND] = 12
    road = np.isin(M, [ROAD, ROADC, ROADE]).reshape(N, 2, N, 2).any(axis=(1, 3))
    rd[road] = 2
    return rd

# ------------------------------------------------------------------ binary output (src/newmap.h has the layout)
WALL_MATS = {   # district: (wall material choices, window material)
    'downtown':   (('CONCRETE', 'GLASS', 'SAND', 'BRICK', 'CONCRETE'), 'GLASS'),
    'oldtown':    (('BRICK', 'BROWN', 'BRICK', 'SAND', 'CONCRETE', 'BROWN'), 'GLASS'),
    'heights':    (('BRICK', 'BROWN', 'SAND', 'BROWN', 'BRICK', 'SIDEWALK'), 'GLASS'),
    'industrial': (('CONCRETE', 'BRICK', 'CONCRETE', 'BROWN', 'TRIM', 'CONCRETE'), 'TRIM'),
    'brookside':  (('BRICK', 'BROWN', 'SAND', 'BROWN', 'BRICK', 'SIDEWALK'), 'GLASS'),
    'seaside':    (('SAND', 'SIDEWALK', 'SAND', 'BRICK', 'CONCRETE'), 'GLASS'),
    'cliffside':  (('SAND', 'SIDEWALK', 'BRICK', 'SAND'), 'GLASS'),
    'gull':       (('SIDEWALK', 'SAND', 'SIDEWALK', 'BRICK'), 'GLASS'),
}
MATN = dict(ASPHALT=0, SIDEWALK=1, YELLOW=2, GRASS=3, BRICK=4, BROWN=5, CONCRETE=6, SAND=7, GLASS=8, WATER=9, SILVER=10, TRIM=11)
CLS_ID = {'lane': 0, 'street': 1, 'edge': 2, 'avenue': 3, 'highway': 4}
NC = MW // 64                                             # 48 chunks of 64 m per side
U = 16                                                    # world units per metre


# ------------------------------------------------------------------ road network for traffic and people
# Roads are polylines that cross each other. Nodes: every crossing and every place a road ends on another
# (merged within NAV_MERGE m). Edges: the pieces of each road between two nodes. Cars follow an edge's
# points in the right-hand lane (offset (-ty, tx) of the travel direction) and pick a new edge at a node.
NAV_MERGE = 5.0
def planarize(roads, merge=NAV_MERGE):
    """nodes [(x, y)], edges [(node a, node b, points, cls, road, arc0, arc1)] and per-road arc tables"""
    NAV_MERGE = merge
    # all road pieces in a 32 m spatial hash
    G = 32.0; grid = {}
    cum = []
    for ri, (pts, cls) in enumerate(roads):
        c = [0.0]
        for a, b in zip(pts[:-1], pts[1:]): c.append(c[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
        cum.append(c)
        for i, (a, b) in enumerate(zip(pts[:-1], pts[1:])):
            for gx in range(int(min(a[0], b[0]) // G), int(max(a[0], b[0]) // G) + 1):
                for gy in range(int(min(a[1], b[1]) // G), int(max(a[1], b[1]) // G) + 1):
                    grid.setdefault((gx, gy), []).append((ri, i))
    jp = [[] for _ in roads]                               # per road: (arc, x, y) junction points
    seen = set()
    for cellk, lst in grid.items():
        for x in range(len(lst)):
            ri, i = lst[x]; a, b = roads[ri][0][i], roads[ri][0][i + 1]
            for y in range(x + 1, len(lst)):
                rj, j = lst[y]
                if ri == rj and abs(i - j) <= 1: continue
                key = (ri, i, rj, j)
                if key in seen: continue
                seen.add(key)
                c, d = roads[rj][0][j], roads[rj][0][j + 1]
                den = (b[0] - a[0]) * (d[1] - c[1]) - (b[1] - a[1]) * (d[0] - c[0])
                if abs(den) < 1e-9: continue
                t = ((c[0] - a[0]) * (d[1] - c[1]) - (c[1] - a[1]) * (d[0] - c[0])) / den
                u = ((c[0] - a[0]) * (b[1] - a[1]) - (c[1] - a[1]) * (b[0] - a[0])) / den
                if 0 <= t <= 1 and 0 <= u <= 1:
                    X, Y = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
                    La = cum[ri][i + 1] - cum[ri][i]; Lc = cum[rj][j + 1] - cum[rj][j]
                    jp[ri].append((cum[ri][i] + La * t, X, Y)); jp[rj].append((cum[rj][j] + Lc * u, X, Y))
    # road ends: on another road (a T junction) or a dead end; ends always become nodes
    def nearest_road_pt(px, py, skip):
        best = None
        for gx in (int(px // G) - 1, int(px // G), int(px // G) + 1):
            for gy in (int(py // G) - 1, int(py // G), int(py // G) + 1):
                for ri, i in grid.get((gx, gy), ()):
                    if ri == skip: continue
                    a, b = roads[ri][0][i], roads[ri][0][i + 1]
                    ex, ey = b[0] - a[0], b[1] - a[1]; L2 = ex * ex + ey * ey or 1e-9
                    t = max(0.0, min(1.0, ((px - a[0]) * ex + (py - a[1]) * ey) / L2))
                    X, Y = a[0] + ex * t, a[1] + ey * t; dd = math.hypot(px - X, py - Y)
                    if best is None or dd < best[0]: best = (dd, ri, cum[ri][i] + math.sqrt(L2) * t, X, Y)
        return best
    for ri, (pts, cls) in enumerate(roads):
        closed = math.hypot(pts[0][0] - pts[-1][0], pts[0][1] - pts[-1][1]) < 0.5
        if closed: continue
        for end, arc in ((pts[0], 0.0), (pts[-1], cum[ri][-1])):
            jp[ri].append((arc, end[0], end[1]))
            nb = nearest_road_pt(end[0], end[1], ri)
            if nb and nb[0] < 3.0: jp[nb[1]].append((nb[2], end[0], end[1]))
    # nodes: each junction point joins the first node within NAV_MERGE of it, else starts a new one (no chains)
    allp = [(x, y) for l in jp for _, x, y in l]
    node_of = {}; nodes = []; acc = []; nh = {}
    for k, (x, y) in enumerate(allp):
        gx, gy = int(x // NAV_MERGE), int(y // NAV_MERGE); hit = None
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for nid in nh.get((gx + dx, gy + dy), ()):
                    if math.hypot(nodes[nid][0] - x, nodes[nid][1] - y) < NAV_MERGE: hit = nid; break
                if hit is not None: break
            if hit is not None: break
        if hit is None:
            hit = len(nodes); nodes.append((x, y)); nh.setdefault((gx, gy), []).append(hit)
        node_of[k] = hit
    # edges: split each road at its junction arcs
    edges = []                                             # (node a, node b, [points], cls, road, arc0, arc1)
    k = 0
    def pts_between(pts, c, a0, a1):
        """the polyline from arc a0 to arc a1 (a0 < a1)"""
        out = []
        def at(arc):
            i = max(0, min(len(pts) - 2, bisect.bisect_right(c, arc) - 1))
            L = c[i + 1] - c[i] or 1e-9; t = (arc - c[i]) / L
            return (pts[i][0] + (pts[i + 1][0] - pts[i][0]) * t, pts[i][1] + (pts[i + 1][1] - pts[i][1]) * t)
        out.append(at(a0))
        for i in range(len(pts)):
            if a0 + 0.3 < c[i] < a1 - 0.3: out.append(pts[i])
        out.append(at(a1))
        return out
    for ri, (pts, cls) in enumerate(roads):
        lst = sorted((arc, node_of[k + n]) for n, (arc, x, y) in enumerate(jp[ri]))
        k += len(jp[ri])
        closed = math.hypot(pts[0][0] - pts[-1][0], pts[0][1] - pts[-1][1]) < 0.5
        # one node per stretch of arcs that merged into the same node
        js = []
        for arc, nd in lst:
            if js and js[-1][1] == nd and arc - js[-1][0] < NAV_MERGE * 2: continue
            js.append((arc, nd))
        c = cum[ri]
        for (a0, n0), (a1, n1) in zip(js[:-1], js[1:]):
            if a1 - a0 < 1.0: continue
            edges.append((n0, n1, pts_between(pts, c, a0, a1), cls, ri, a0, a1))
        if closed and js:
            (a1, n1), (a0, n0) = js[0], js[-1]
            P = pts_between(pts, c, a0, c[-1]) + pts_between(pts, c, 0.0, a1)[1:]
            if c[-1] - a0 + a1 > 1.0: edges.append((n0, n1, P, cls, ri, a0, a1 + c[-1]))
    # simplify points (Douglas-Peucker, 0.3 m)
    def dp(P, tol=0.3):
        if len(P) <= 2: return P
        a, b = P[0], P[-1]; ex, ey = b[0] - a[0], b[1] - a[1]; L = math.hypot(ex, ey) or 1e-9
        dmax, im = 0, 0
        for i in range(1, len(P) - 1):
            d = abs((P[i][0] - a[0]) * ey - (P[i][1] - a[1]) * ex) / L
            if d > dmax: dmax, im = d, i
        if dmax < tol: return [a, b]
        return dp(P[:im + 1], tol)[:-1] + dp(P[im:], tol)
    edges = [(a, b, dp(P), cls, ri, a0, a1) for a, b, P, cls, ri, a0, a1 in edges]
    return nodes, edges, cum

def build_nav():
    segs = segments()
    nodes, edges, cum = planarize(roads)
    adj = [[] for _ in nodes]
    for ei, (a, b, P, cls, ri, a0, a1) in enumerate(edges):
        adj[a].append(ei * 2); adj[b].append(ei * 2 + 1)
    # each ground segment: its edge and the index of the first edge point at or past the segment's midpoint
    road_edges = {}
    for ei, e in enumerate(edges): road_edges.setdefault(e[4], []).append(ei)
    segref = []
    for si in range(len(segs)):
        ri, arc = SEG_ROAD[si], SEG_ARC[si]
        best = None
        for ei in road_edges.get(ri, ()):
            a0, a1 = edges[ei][5], edges[ei][6]
            L = cum[ri][-1]
            for off in (0.0, L):
                if a0 - 0.01 <= arc + off <= a1 + 0.01: best = (ei, arc + off - a0)
        if best is None: segref.append((0xFFFF, 0)); continue
        ei, along = best; P = edges[ei][2]; acc = 0.0; idx = len(P) - 1
        for i in range(1, len(P)):
            acc += math.hypot(P[i][0] - P[i - 1][0], P[i][1] - P[i - 1][1])
            if acc >= along: idx = i; break
        segref.append((ei, idx))
    deg = [len(a) for a in adj]
    print('nav: nodes', len(nodes), 'edges', len(edges), 'points', sum(len(e[2]) for e in edges), 'dead ends', sum(1 for d in deg if d == 1),
          'unmapped segments', sum(1 for e, _ in segref if e == 0xFFFF))
    return nodes, edges, adj, segref

# ------------------------------------------------------------------ junction clean-up (owner: "roads need to only
# connect to other roads", junctions must make sense). On the planar road graph:
#  1. junctions closer than JUNC_SEP along a road are merged into one (the short piece between them goes);
#  2. a junction keeps at most 4 arms, and no two arms leave it closer than JUNC_ANG degrees: the lowest
#     class arm of the tightest pair (or of all arms) is dropped, but only if that leaves no dead end and the
#     whole network still connected;
#  3. pieces that end nowhere are removed, and roads are re-joined through 2-way joints.
JUNC_SEP, JUNC_ANG = 22.0, 38.0
CLS_RANK = {'lane': 0, 'street': 1, 'edge': 2, 'avenue': 3, 'highway': 4}
def _arm_dir(P, n_at_start, look=12.0):
    Q = P if n_at_start else P[::-1]
    acc = 0.0; x0, y0 = Q[0]
    for a, b in zip(Q[:-1], Q[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1]); 
        if acc + L >= look:
            t = (look - acc) / (L or 1e-9); return math.atan2(a[1] + (b[1] - a[1]) * t - y0, a[0] + (b[0] - a[0]) * t - x0)
        acc += L
    return math.atan2(Q[-1][1] - y0, Q[-1][0] - x0)

def _move_end(P, at_start, nx, ny):
    """move one end of a polyline to (nx, ny), easing the shift out over the first 25 m"""
    Q = list(P) if at_start else list(P[::-1])
    dx, dy = nx - Q[0][0], ny - Q[0][1]
    Lf = min(25.0, 0.5 * pl_len(Q)) or 1.0
    acc = 0.0; out = [(nx, ny)]
    for i in range(1, len(Q)):
        acc += math.hypot(Q[i][0] - Q[i - 1][0], Q[i][1] - Q[i - 1][1])
        f = max(0.0, 1.0 - acc / Lf)
        out.append((Q[i][0] + dx * f, Q[i][1] + dy * f))
    return out if at_start else out[::-1]

def clean_roads(verbose=True):
    nodes, edges, _ = planarize(roads)
    pos = {i: tuple(p) for i, p in enumerate(nodes)}
    E = {i: [a, b, list(P), cls] for i, (a, b, P, cls, ri, a0, a1) in enumerate(edges)}
    def adjacency():
        adj = {n: [] for n in pos}
        for ei, (a, b, P, c) in E.items(): adj[a].append((ei, 0)); adj[b].append((ei, 1))
        return adj
    stats = dict(merged=0, dropped=0, pruned=0, failed=0)
    # 1. merge close junctions
    while True:
        adj = adjacency()
        short = sorted((pl_len(e[2]), ei) for ei, e in E.items() if e[0] != e[1] and pl_len(e[2]) < JUNC_SEP)
        if not short: break
        _, ei = short[0]
        a, b, P, c = E.pop(ei)
        wa, wb = len(adj[a]), len(adj[b])
        # the merged junction sits nearer the busier node, on the higher class road
        ra = max([CLS_RANK[E[x][3]] for x, _ in adj[a] if x in E] or [0]); rb = max([CLS_RANK[E[x][3]] for x, _ in adj[b] if x in E] or [0])
        t = 0.5 if ra == rb else (0.0 if ra > rb else 1.0)
        nx, ny = pos[a][0] + (pos[b][0] - pos[a][0]) * t, pos[a][1] + (pos[b][1] - pos[a][1]) * t
        for x, e in E.items():
            for end in (0, 1):
                if e[end] in (a, b):
                    e[end] = a; e[2] = _move_end(e[2], end == 0, nx, ny)
        pos[a] = (nx, ny); del pos[b]
        stats['merged'] += 1
    # tiny loops and doubled pieces left by the merge
    for ei in [ei for ei, e in E.items() if e[0] == e[1] and pl_len(e[2]) < 60]: del E[ei]
    seen = {}
    for ei in sorted(E, key=lambda x: (-CLS_RANK[E[x][3]], pl_len(E[x][2]))):
        a, b, P, c = E[ei]; k = (min(a, b), max(a, b))
        if a == b: continue
        if k in seen and pl_len(P) < 1.6 * pl_len(E[seen[k]][2]): del E[ei]; stats['dropped'] += 1
        else: seen.setdefault(k, ei)
    def side_by_side():
        """pairs of pieces whose asphalt comes within 3 m of each other away from their own junctions:
        (samples, lower piece, other piece), worst first"""
        G = 16.0; grid = {}
        for ei, (a, b, P, c) in E.items():
            for p, q in zip(P[:-1], P[1:]):
                for gx in range(int(min(p[0], q[0]) // G) - 1, int(max(p[0], q[0]) // G) + 2):
                    for gy in range(int(min(p[1], q[1]) // G) - 1, int(max(p[1], q[1]) // G) + 2):
                        grid.setdefault((gx, gy), set()).add(ei)
        def dseg(x, y, p, q):
            ex, ey = q[0] - p[0], q[1] - p[1]; L2 = ex * ex + ey * ey or 1e-9
            t = max(0, min(1, ((x - p[0]) * ex + (y - p[1]) * ey) / L2)); return math.hypot(x - p[0] - ex * t, y - p[1] - ey * t)
        cnt = {}
        for ei, (a, b, P, c) in E.items():
            for p, q in zip(P[:-1], P[1:]):
                Ls = math.hypot(q[0] - p[0], q[1] - p[1]); st = 0.0
                while st < Ls:
                    x, y = p[0] + (q[0] - p[0]) * st / Ls, p[1] + (q[1] - p[1]) * st / Ls; st += 4.0
                    for ej in grid.get((int(x // G), int(y // G)), ()):
                        if ej == ei: continue
                        a2, b2, P2, c2 = E[ej]
                        if any(math.hypot(x - pos[nn][0], y - pos[nn][1]) < 22 for nn in (a, b, a2, b2)): continue
                        lim = W[c] / 2 + W[c2] / 2 + 3
                        if min(dseg(x, y, u, v) for u, v in zip(P2[:-1], P2[1:])) < lim:
                            k = (ei, ej) if (CLS_RANK[c], pl_len(P)) <= (CLS_RANK[c2], pl_len(P2)) else (ej, ei)
                            cnt[k] = cnt.get(k, 0) + 1
        return sorted(((n, a, b) for (a, b), n in cnt.items() if n >= 2), reverse=True)
    def connected(skip):
        adj = adjacency(); start = next(n for n in pos if adj[n])
        st, vis = [start], {start}
        while st:
            n = st.pop()
            for x, end in adj[n]:
                if x == skip: continue
                m = E[x][1 - end]
                if m not in vis: vis.add(m); st.append(m)
        return vis
    base = len(connected(None))
    # side-by-side pieces: drop the lower one (keeping every junction at 2+ roads and the network whole)
    tried = set()
    while True:
        pairs = [t for t in side_by_side() if (t[1], t[2]) not in tried]
        if not pairs: break
        n_, lo, hi = pairs[0]; tried.add((lo, hi))
        adj = adjacency()
        for x in (lo, hi):
            a, b = E[x][0], E[x][1]
            if a == b or len(adj[a]) < 3 or len(adj[b]) < 3: continue
            if len(connected(x)) < base: continue
            del E[x]; stats['side'] = stats.get('side', 0) + 1; break
        else: stats['side_failed'] = stats.get('side_failed', 0) + 1
    # 2. at most 4 arms, no shallow pairs
    bad = set()
    while True:
        adj = adjacency(); work = None
        for n, arms in adj.items():
            if n in bad or len(arms) < 2: continue
            ang = sorted((_arm_dir(E[x][2], end == 0), x, end) for x, end in arms)
            gaps = [((ang[(i + 1) % len(ang)][0] - ang[i][0]) % (2 * math.pi), i) for i in range(len(ang))]
            g, i = min(gaps)
            if len(arms) > 4 or math.degrees(g) < JUNC_ANG:
                cand = [ang[i], ang[(i + 1) % len(ang)]] if math.degrees(g) < JUNC_ANG else ang
                work = (n, cand); break
        if work is None: break
        n, cand = work
        cand.sort(key=lambda t: (CLS_RANK[E[t[1]][3]], pl_len(E[t[1]][2])))
        done = False
        for _, x, end in cand:
            far = E[x][1 - end]
            if far != n and len(adj[far]) <= 2: continue                 # would leave a dead end
            if len(adj[n]) <= 2: continue
            if len(connected(x)) < base: continue                      # would cut the network
            del E[x]; stats['dropped'] += 1; done = True; break
        if not done: bad.add(n); stats['failed'] += 1
    # 3. no piece may end nowhere
    while True:
        adj = adjacency()
        dead = [x for n, arms in adj.items() if len(arms) == 1 for x, _ in arms]
        if not dead: break
        for x in set(dead): E.pop(x, None); stats['pruned'] += 1
    # rebuild the road list, joining pieces of one class through 2-way joints
    adj = adjacency(); used = set(); out = []
    for ei in sorted(E, key=lambda x: -CLS_RANK[E[x][3]]):
        if ei in used: continue
        used.add(ei); a, b, P, c = E[ei]; line = list(P)
        for direction in (1, 0):                                       # grow from the b end, then the a end
            cur_node = b if direction else a
            while len(adj[cur_node]) == 2:
                nxt = [(x, end) for x, end in adj[cur_node] if x not in used]
                if not nxt or E[nxt[0][0]][3] != c: break
                x, end = nxt[0]; used.add(x); Q = E[x][2] if end == 0 else E[x][2][::-1]
                line = line + Q[1:] if direction else Q[::-1][:-1] + line
                cur_node = E[x][1 - end]
                if cur_node == (a if direction else b): break
        out.append((line, c))
    roads[:] = out
    if verbose: print('junction clean-up', stats, 'roads', len(roads))
    return stats

def nav_routes(nb, ne, eb):
    """v2.27, police routing: for every pair of junctions, which link (its place in the first junction's list) starts
    the quickest way to the other. A row (from) is runs over the target junctions, a byte each: link << 4 | length - 1,
    link 15 = no way. Returns the rows' offsets (u16) and the runs."""
    import struct, heapq
    nodes = [struct.unpack_from('<HHHBB', nb, 8 * i) for i in range(len(nb) // 8)]
    links = struct.unpack('<%dH' % (len(ne) // 2), ne)
    edges = [struct.unpack_from('<HHIHHBBH', eb, 16 * i) for i in range(len(eb) // 16)]
    N = len(nodes); nxt = [[15] * N for _ in range(N)]
    nbr = [[] for _ in range(N)]                          # (neighbour, metres + 10 a junction, link place)
    for i, (x, y, e0, n, _) in enumerate(nodes):
        assert n < 15
        for k in range(n):
            v = links[e0 + k]; a, b = edges[v >> 1][:2]
            if a != b: nbr[i].append((a if v & 1 else b, edges[v >> 1][4] + 10, k))
    for d in range(N):                                    # from every junction back out over the network
        dist = [1e9] * N; dist[d] = 0; q = [(0, d)]
        while q:
            c, i = heapq.heappop(q)
            if c > dist[i]: continue
            for j, w, _ in nbr[i]:
                if c + w < dist[j]: dist[j] = c + w; heapq.heappush(q, (c + w, j))
        for i in range(N):
            if i != d and nbr[i]:
                w, k = min((w + dist[j], k) for j, w, k in nbr[i])
                if w < 1e9: nxt[i][d] = k
    start, runs = [], bytearray()
    for row in nxt:
        start.append(len(runs)); j = 0
        while j < N:
            n = 1
            while n < 16 and j + n < N and row[j + n] == row[j]: n += 1
            runs.append(row[j] << 4 | n - 1); j += n
    assert len(runs) < 65536
    return struct.pack('<%dH' % N, *start), bytes(runs)

def nav_pack(nodes, edges, adj, segref):
    import struct
    nb = bytearray(); ne = bytearray()
    for (x, y), a in zip(nodes, adj):
        nb += struct.pack('<HHHBB', int(round(x * U)), int(round(y * U)), len(ne) // 2, len(a), 0)
        ne += struct.pack('<%dH' % len(a), *a)
    eb = bytearray(); pb = bytearray(); npts = 0
    for a, b, P, cls, ri, a0, a1 in edges:
        eb += struct.pack('<HHIHHBBH', a, b, npts, len(P), int(round(pl_len(P))), CLS_ID[cls], int(round(W[cls] / 2 * 8)), 0)
        for x, y in P: pb += struct.pack('<HH', int(round(x * U)), int(round(y * U)))
        npts += len(P)
    sr = b''.join(struct.pack('<HH', e, i) for e, i in segref)
    nstart, nruns = nav_routes(bytes(nb), bytes(ne), bytes(eb))
    return [('nav_nodes', bytes(nb)), ('nav_nedges', bytes(ne)), ('nav_edges', bytes(eb)), ('nav_pts', bytes(pb)), ('nav_segref', sr), ('nav_nstart', nstart), ('nav_next', nruns)], \
           dict(nav_nodes=len(nodes), nav_edges=len(edges), nav_pts=npts)

def collision_grid(chunks, table, side, buildings):
    """Conservative 4 m cells. A clear bit rules out a whole class of tests."""
    import struct
    grid = np.zeros((NC * 16, NC * 16), np.uint8)
    wet = np.zeros(256, bool)
    wet[0x81] = True
    masks = []
    for ids, cells in chunks:
        for i, seg in enumerate(ids):
            wet[i] = 0x81 in side[seg]
        # Each road reference may have water on either side, even on bridges.
        mask = wet[cells].reshape(16, 2, 16, 2).any(axis=(1, 3))
        masks.append(mask)
    for pos, idx in enumerate(table):
        y, x = divmod(pos, NC)
        grid[y*16:y*16+16, x*16:x*16+16] = masks[idx]
    # Use the final integer bounds, including rails and both far edges.
    for off in range(0, len(buildings), 56):
        x0, y0, x1, y1 = struct.unpack_from('<4H', buildings, off+16)
        grid[y0//64:y1//64+1, x0//64:x1//64+1] |= 2
    # Four consecutive 2-bit flags per byte, westernmost cell in bits 0..1.
    return (grid[:,0::4] | (grid[:,1::4] << 2) | (grid[:,2::4] << 4) | (grid[:,3::4] << 6)).tobytes()

def ground_tiles(chunks, table):
    """Resolve road IDs and colour the ground once, then share equal 4x4 blocks."""
    # Bits 0..14 hold a global segment ID for roads. For other cells store
    # the original surface in the high byte (0xff for junctions) and the
    # shaded palette base in the low byte. The renderer adds fog at runtime.
    planes = np.empty((len(chunks), 32, 32), dtype=np.uint16)
    for i, (ids, cells) in enumerate(chunks):
        codes = cells.reshape(32, 32).astype(np.uint16)
        road = codes < 127
        planes[i] = (codes | 128) << 8
        if len(ids):
            assert max(ids) < 0x4000
            planes[i][road] = np.asarray(ids)[codes[road]]
        else:
            assert not road.any()
    size = NC * 32
    grid = planes[table].reshape(NC, NC, 32, 32).transpose(0, 2, 1, 3).reshape(size, size)
    axis = np.arange(size, dtype=np.uint32)
    materials = ('CONCRETE', 'WATER', 'GRASS', 'SAND', 'GRASS', 'SIDEWALK', 'GRASS')
    for k, material in enumerate(materials):
        mask = grid == ((128 + k) << 8)
        colour = 8 + MATN[material] * 8
        if k == 4:  # nmrun.s uses the 2 m cell floor for golf stripes
            grid[mask] += (colour + (((axis[:, None] + axis) >> 1) & 1)[mask]).astype(np.uint16)
        elif k in (0, 3, 5, 6):   # lots, sand, sidewalk: the shade of the strip along the street (nmzones.h)
            grid[mask] += colour + 1
        else:         # one even colour each (water since v2.32, the rest v2.33): two shades in 2 m cells read as stripes and paving
            grid[mask] += colour
    if JSHADE is not None:                     # a junction cell in a building's shadow: the asphalt shade colour
        grid[(grid == 0xff00) & JSHADE] += 9 + MATN['TRIM'] * 8
    grid[grid == 0xff00] += 9 + MATN['ASPHALT'] * 8
    blocks = grid.reshape(size//4, 4, size//4, 4).transpose(0, 2, 1, 3).reshape(-1, 16)
    # Inline a road segment ID when it covers the full eight-metre tile.
    # Mixed tiles and background still use the 16-entry dictionary.
    uniform = (blocks[:,0] < 0x8000) & (blocks == blocks[:,:1]).all(axis=1)
    unique = {}
    indices = np.empty(len(blocks), dtype='<u2')
    indices[uniform] = blocks[uniform,0] | 0x8000
    indices[~uniform] = [unique.setdefault(block.tobytes(), len(unique))
                         for block in blocks[~uniform].astype('<u2')]
    if len(unique) > 32768:
        raise ValueError('ground tile dictionary exceeds 15-bit indices')
    # v3.15.1: a tile is four 4 m squares: bit 15 and the road piece that covers all of it, or a square's number
    squares = np.frombuffer(b''.join(unique), dtype='<u2').reshape(-1, 2, 2, 2, 2).transpose(0, 1, 3, 2, 4).reshape(-1, 4)
    whole = (squares[:,0] < 0x4000) & (squares == squares[:,:1]).all(axis=1)
    quads, number = np.unique(squares[~whole], axis=0, return_inverse=True)
    if len(quads) > 32768:
        raise ValueError('ground square dictionary exceeds 15-bit indices')
    data = np.empty(len(squares), dtype='<u2')
    data[whole] = squares[whole,0] | 0x8000
    data[~whole] = number.reshape(-1)
    return np.asarray(indices, dtype='<u2').tobytes(), data.tobytes(), quads.astype('<u2').tobytes()


# ------------------------------------------------------------------ street details: building shadows
# Per ground segment, two bytes (section seg_x): its shadow variant (0: none), an entry of ZVAR: the shaded stretch
# across the street, lat lo..hi in 1/4 m (signed, lat as the renderer measures it: (p - mid) . (-ty, tx)). The sun is
# fixed (a sunny afternoon): each point across the street is shaded when a building stands between it and the sun.
SUN_DIR = (0.6, -0.8)        # toward the sun, map frame
SUN_TAN = 1.5                # tan(sun elevation): shadow length = height / SUN_TAN
ZR = [128] * 5               # 1/8 m each class's shaded zone tables cover either side of the centre line
ZVAR = []                    # shadow variants: (class, lo, hi) in 1/4 m; segment variant v uses ZVAR[v - 1]
JSHADE = None                # junction cells in shadow (street_details), coloured by ground_tiles
def street_details(segs, sid, inside_n, blds):
    import struct
    hb = Image.new('F', (MW, MW), 0.0); dr = ImageDraw.Draw(hb)
    for b in blds:
        if b.get('rail'): continue
        dr.polygon([(x, y) for x, y in b['c']], fill=float(b['h']))
    H = np.asarray(hb, np.float32)
    sdx, sdy = SUN_DIR; n_ = math.hypot(sdx, sdy); sdx, sdy = sdx / n_, sdy / n_
    out = []
    # gather sample points for every segment: 7 along, 1/4 m across out to the sidewalk's outer edge
    pts = []; meta = []
    for k, (ax, ay, bx, by, w, cls) in enumerate(segs):
        L = math.hypot(bx - ax, by - ay); tx, ty = (bx - ax) / L, (by - ay) / L
        mx, my = (ax + bx) / 2, (ay + by) / 2
        nl = int((w + 3.0) * 4)
        lats = np.arange(-nl, nl + 1) / 4.0
        lons = (np.arange(7) + 0.5) / 7 * L - L / 2
        LA, LO = np.meshgrid(lats, lons)
        px = mx + LO * tx + LA * -ty; py = my + LO * ty + LA * tx
        pts.append(np.stack([px.ravel(), py.ravel()], 1)); meta.append((nl, len(lons)))
    P = np.concatenate(pts); sh = np.zeros(len(P), bool)
    t = 0.5
    while t < 70:
        x = (P[:, 0] + sdx * t).astype(np.int32); y = (P[:, 1] + sdy * t).astype(np.int32)
        ok = (x >= 0) & (x < MW) & (y >= 0) & (y < MW)
        hh = np.zeros(len(P), np.float32); hh[ok] = H[y[ok], x[ok]]
        sh |= hh > t * SUN_TAN
        t += 0.5
    pos = 0; nsh = 0
    N = MW // 2
    # junction cells (no segment): shaded by the sun test at the cell centre (2 m steps, like the junction's own edges)
    global JSHADE
    jj, ji = np.nonzero(inside_n >= 2)
    Q = np.stack([(ji + 0.5) * CELL, (jj + 0.5) * CELL], 1); qs = np.zeros(len(Q), bool)
    t = 0.5
    while t < 70:
        x = (Q[:, 0] + sdx * t).astype(np.int32); y = (Q[:, 1] + sdy * t).astype(np.int32)
        ok = (x >= 0) & (x < MW) & (y >= 0) & (y < MW)
        hh = np.zeros(len(Q), np.float32); hh[ok] = H[y[ok], x[ok]]
        qs |= hh > t * SUN_TAN
        t += 0.5
    JSHADE = np.zeros((N, N), bool); JSHADE[jj[qs], ji[qs]] = True
    # how far from its centre line a segment's cells reach, per class: the shaded zone tables cover that
    # (plus 0.5 m for the near rows' paint smoothing; in 1/8 m) instead of the full +/-32 m
    global ZR
    cj, ci = np.nonzero(sid >= 0); kk = sid[cj, ci]
    SA = np.array([(sg[0], sg[1], sg[2], sg[3]) for sg in segs]); SL = np.hypot(SA[:, 2] - SA[:, 0], SA[:, 3] - SA[:, 1])
    tx_, ty_ = (SA[:, 2] - SA[:, 0]) / SL, (SA[:, 3] - SA[:, 1]) / SL; mx_, my_ = (SA[:, 0] + SA[:, 2]) / 2, (SA[:, 1] + SA[:, 3]) / 2
    reach = np.zeros(len(cj))
    for ox in (0, CELL):
        for oy in (0, CELL):
            px = ci * CELL + ox - mx_[kk]; py = cj * CELL + oy - my_[kk]
            reach = np.maximum(reach, np.abs(-px * ty_[kk] + py * tx_[kk]))
    cl = np.array([CLS_ID[sg[5]] for sg in segs])[kk]
    ZR = [int(math.ceil((reach[cl == c].max() + 0.5) * 8)) if (cl == c).any() else 8 for c in range(5)]
    print('zone table reach (1/8 m) per class', ZR)
    print('shaded junction cells', int(qs.sum()), 'of', len(Q))
    ZVAR.clear(); zix = {}
    for k, (ax, ay, bx, by, w, cls) in enumerate(segs):
        nl, nlon = meta[k]; m = sh[pos:pos + (2 * nl + 1) * nlon].reshape(nlon, 2 * nl + 1); pos += (2 * nl + 1) * nlon
        f = m.mean(0) >= 0.5
        # the longest shaded run across the street
        best = (0, 1, 0); i = 0
        while i < len(f):
            if f[i]:
                j = i
                while j < len(f) and f[j]: j += 1
                if j - i > best[2]: best = (i, j - 1, j - i)
                i = j
            else: i += 1
        # in 1/4 m, rounded to whole metres (the zone tables are stored per shadow, so fewer is smaller)
        var = 0
        if best[2] >= 3:
            lo = int(round((best[0] - nl) / 4.0)) * 4; hi = int(round((best[1] - nl) / 4.0)) * 4
            if best[1] == 2 * nl or hi > nl: hi = nl       # reaches the sidewalk's outer edge: exactly to it
            if best[0] == 0 or lo < -nl: lo = -nl
            if lo <= hi:
                key = (CLS_ID[cls], lo, hi)
                if key not in zix: zix[key] = len(ZVAR) + 1; ZVAR.append(key)
                var = zix[key]; nsh += 1
        out.append(struct.pack('<H', var))
    zb = b''.join(struct.pack('<Bbbx', c, lo, hi) for c, lo, hi in ZVAR)
    print('street details: shaded segments', nsh, 'of', len(segs), 'shadow variants', len(ZVAR))
    return b''.join(out), zb

def place_letters(M, blds, trees, furn, shops, start, n=50):
    """v3.11: Roman's unsent letters, hidden off the street: back yards, courts, parks, beaches. Each spot can be reached
    on foot from the start, is at least 6 m from the nearest road and clear of walls, trees and furniture; in every
    district they lie as far from each other as they can. (x, y, district), district by district."""
    r = random.Random(1911)
    wall = Image.new('L', (MW, MW), 0); dr = ImageDraw.Draw(wall)
    for b in blds: dr.polygon([(x, y) for x, y in b['c']], fill=255, outline=255)
    near = np.asarray(wall.filter(ImageFilter.MaxFilter(3))) > 0               # where a person does not fit
    tight = np.asarray(wall.filter(ImageFilter.MaxFilter(5))) > 0
    # what can be walked to: 2 m cells, from the start
    side = MW // 2
    shut = (near | (M == WATER)).reshape(side, 2, side, 2).any(axis=(1, 3))
    seen = bytearray(shut.astype(np.uint8).tobytes())
    todo = [int(start[1]) // 2 * side + int(start[0]) // 2]
    assert not seen[todo[0]]
    ok = np.zeros(side * side, bool)
    while todo:
        k = todo.pop()
        if seen[k]: continue
        seen[k] = 1; ok[k] = True
        x = k % side
        if x: todo.append(k - 1)
        if x < side - 1: todo.append(k + 1)
        if k >= side: todo.append(k - side)
        if k < side * (side - 1): todo.append(k + side)
    ok = ok.reshape(side, side).repeat(2, 0).repeat(2, 1)
    road = np.isin(M, [ROAD, ROADC, ROADE]).astype(np.uint8) * 255
    road = np.asarray(Image.fromarray(road).filter(ImageFilter.MaxFilter(13))) > 0
    wet = np.asarray(Image.fromarray((M == WATER).astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(5))) > 0
    good = ok & ~tight & ~road & ~wet & np.isin(M, [LOT, PARK, SAND, GRASS])
    ys, xs = np.nonzero(good)
    props = {}
    for t in list(trees) + list(furn): props.setdefault((int(t[0]) // 8, int(t[1]) // 8), []).append((t[0], t[1]))
    def clear(x, y):
        return all(math.hypot(a - x, b - y) > 2.5 for i in (-1, 0, 1) for j in (-1, 0, 1) for a, b in props.get((int(x) // 8 + i, int(y) // 8 + j), ()))
    cand = {d: [] for d in DIST_IDS}
    for k in r.sample(range(len(xs)), min(len(xs), 60000)):
        x, y = xs[k] + 0.5, ys[k] + 0.5; d = district_at(x, y)
        if d and len(cand[d]) < 900 and clear(x, y): cand[d].append((x, y))
    quota = {d: n // len(DIST_IDS) + (i < n % len(DIST_IDS)) for i, d in enumerate(sorted(DIST_IDS, key=lambda d: -(DIST_AREA(d))))}
    out = []
    for i, d in enumerate(DIST_IDS):
        c = cand[d]; pick = []
        assert len(c) >= quota[d], (d, len(c))
        while len(pick) < quota[d]:
            pick.append(max(c, key=lambda p: min([math.hypot(p[0] - q[0], p[1] - q[1]) for q in pick + [(s[0], s[1]) for s in shops]] or [0])) if pick else c[0])
        out += [(x, y, i) for x, y in pick]
    return out

def DIST_AREA(d): return abs(area(DIST[d]))

def lit_faces(nrm):
    """the lit faces of a building, a bit each: those that look more north or south than east or west (render.c)"""
    return sum((abs(ny) > abs(nx)) << k for k, (nx, ny) in enumerate(nrm))

def write_blob(path, hdr_path, chunks, table, segs, side, blds, trees, lamps, HC, radar, navsecs=(), navcounts=None, shops=(), dist=(b'', []), segx=b'', zvar=b'', furn=(), letters=()):
    import struct
    r = random.Random(5)
    parts = []                                            # (name, bytes)
    # nmrun.s uses the ordinary per-cell shade on both sides and
    # handles an additional fairway stripe on the second side.
    assert all(128 <= a <= 131 and 128 <= b <= 132 for a,b in side)
    # segments
    sb = bytearray()
    for k, (ax, ay, bx, by, w, cls) in enumerate(segs):
        L = math.hypot(bx - ax, by - ay); tx, ty = (bx - ax) / L, (by - ay) / L
        mx, my = (ax + bx) / 2, (ay + by) / 2
        s0 = int(round(SEG_ARC[k] * U)) & 0xFFFF
        sb += struct.pack('<HHhhHBBBBH', int(round(mx * U)), int(round(my * U)), int(round(tx * 16384)), int(round(ty * 16384)),
                          int(round(L / 2 * U)), int(round(w * 8)), CLS_ID[cls], side[k][0], side[k][1], s0)
    # chunk records and data
    cb = bytearray(); refs = bytearray()
    ground_index, ground_data, ground_quads = ground_tiles(chunks, table)
    for ids, c_ in chunks:
        cb += struct.pack('<HH', len(refs) // 2, len(ids))
        refs += struct.pack('<%dH' % len(ids), *ids)
    ct = struct.pack('<%dH' % len(table), *table)
    # buildings, bucketed by the chunk of their centre
    def bucket(items, xy):
        lists = [[] for _ in range(NC * NC)]
        for it in items:
            x, y = xy(it); lists[min(int(y) // 64, NC - 1) * NC + min(int(x) // 64, NC - 1)].append(it)
        start = [0]; flat = []
        for l in lists: flat += l; start.append(len(flat))
        return flat, struct.pack('<%dH' % len(start), *start)
    bflat, bstart = bucket(blds, lambda b: (sum(c[0] for c in b['c']) / 4, sum(c[1] for c in b['c']) / 4))
    bb = bytearray()
    towers = [[] for _ in range(NC * NC)]                 # roof water towers, bucketed like the buildings
    bstart_l = struct.unpack('<%dH' % (NC * NC + 1), bstart)
    bk = 0
    for bi_, b in enumerate(bflat):
        while bstart_l[bk + 1] <= bi_: bk += 1
        c = b['c']
        # corners anticlockwise on screen (y down): signed area < 0 means clockwise in maths terms
        a = sum(c[i][0] * c[(i + 1) % 4][1] - c[(i + 1) % 4][0] * c[i][1] for i in range(4))
        if a < 0: c = c[::-1]
        if b.get('rail'):                                 # guard rail: plain concrete, no random draws (buildings keep their looks)
            # edges: A->B inner, B cap, outer, A cap; reversed (A', B', B, A) the caps are still edges 1 and 3
            skip = (2 if b['jB'] else 0) | (8 if b['jA'] else 0)
            ci = [(int(round(x * U)), int(round(y * U))) for x, y in c]
            nrm, lens = [], []
            for k in range(4):
                (px, py), (qx, qy) = ci[k], ci[(k + 1) % 4]
                L = max(math.hypot(qx - px, qy - py), 1e-6); lens.append(int(round(L)))
                nrm.append((int(round((qy - py) / L * 16384)), int(round(-(qx - px) / L * 16384))))
            xs = [p[0] for p in ci]; ys = [p[1] for p in ci]
            base = min(h_at(HC, x, y) for x, y in c)
            bb += struct.pack('<8H4H8h4HHhBBBB', *[v for p in ci for v in p][0::2], *[v for p in ci for v in p][1::2], min(xs), min(ys), max(xs), max(ys),
                              *[n[0] for n in nrm], *[n[1] for n in nrm], *lens, int(round(b['h'] * U)), int(round(base * U)) - 4,
                              MATN['CONCRETE'], lit_faces(nrm), RAIL_STYLE, 2 | skip << 4)
            continue
        if b.get('club'):                                 # the golf clubhouse: fixed look, no random draws
            mats = None
        else:
            mats = WALL_MATS[b['d']][0]
        h = b['h']
        mat = MATN['BROWN'] if mats is None else MATN[r.choice(mats)]
        if b['d'] == 'downtown' and h > 40 and r.random() < 0.5: mat = MATN['GLASS']
        base = min(h_at(HC, x, y) for x, y in c)
        ci = [(int(round(x * U)), int(round(y * U))) for x, y in c]
        nrm, lens = [], []
        for k in range(4):                                # outward unit normals (Q14) and edge lengths (units)
            (px, py), (qx, qy) = ci[k], ci[(k + 1) % 4]
            L = math.hypot(qx - px, qy - py); lens.append(int(round(L)))
            nrm.append((int(round((qy - py) / L * 16384)), int(round(-(qx - px) / L * 16384))))
        xs = [p[0] for p in ci]; ys = [p[1] for p in ci]
        style = {'BROWN': 1, 'GLASS': 2, 'TRIM': 5, 'SAND': 4, 'SIDEWALK': 4}.get([k for k, v in MATN.items() if v == mat][0], -1)
        if style < 0: style = (3 if r.random() < 0.5 else 2) if mat == MATN['CONCRETE'] else (4 if r.random() < 0.33 else 0)
        # a wooden water tower on some older, mid-height roofs (old town, the Heights, Brookside, downtown walk-ups)
        flags = int(mat != MATN['GLASS'] and 12 <= h <= 36 and min(lens) >= 9 * U and b['d'] in ('oldtown', 'heights', 'brookside', 'downtown') and r.random() < 0.3)
        bb += struct.pack('<8H4H8h4HHhBBBB', *[v for p in ci for v in p][0::2], *[v for p in ci for v in p][1::2], min(xs), min(ys), max(xs), max(ys),
                          *[n[0] for n in nrm], *[n[1] for n in nrm], *lens, int(round(h * U)), int(round(base * U)) - 4, mat, lit_faces(nrm), style, flags)
        # the tower stands on its building's roof: height over the building's base, and the building's index, so the
        # renderer can stand it on the same base it draws the walls on (on a hill that is not the ground under the tower)
        if flags & 1: towers[bk].append((sum(p[0] for p in ci) >> 2, sum(p[1] for p in ci) >> 2, int(round(h * U)), bi_))
    wst = [0]; wb = bytearray()
    for l in towers:
        for x, y, hh, bi in l: wb += struct.pack('<HHhH', x, y, hh, bi)
        wst.append(wst[-1] + len(l))
    wstart = struct.pack('<%dH' % len(wst), *wst)
    tflat, tstart = bucket(trees, lambda t: (t[0], t[1]))
    tb = b''.join(struct.pack('<HH', int(round(x * U)), int(round(y * U)) | 0) + b'' for x, y, k in tflat)
    tk = bytes(k for x, y, k in tflat) + b'\0' * ((-len(tflat)) % 4)
    lflat, lstart = bucket(lamps, lambda l: (l[0], l[1]))
    lb = b''.join(struct.pack('<HHhH', int(round(x * U)), int(round(y * U)), int(round(hd / (2 * math.pi) * 4096)) & 4095, 0) for x, y, hd in lflat)
    fflat, fstart = bucket(furn, lambda f: (f[0], f[1]))
    fb = b''.join(struct.pack('<HHhH', int(round(x * U)), int(round(y * U)), int(round(hd / (2 * math.pi) * 4096)) & 4095, k) for x, y, hd, k in fflat)
    # 8 x 8 texel tiles, each stored once, and a u16 tile number per 16 m square (v2.37: a quarter of the size).
    # hud.c keeps the tiles round the player in a small window in RAM and samples the radar from there.
    assert radar.max() < 16 and radar.shape == (1536,1536)
    px = (radar[:, ::2] | (radar[:, 1::2] << 4)).astype(np.uint8)
    radar_tiles, radar_index = np.unique(px.reshape(192, 8, 192, 4).transpose(0, 2, 1, 3).reshape(-1, 32), axis=0, return_inverse=True)
    assert len(radar_tiles) < 65536
    radar_index = radar_index.reshape(-1).astype('<u2')
    # ... and a tile is four numbers of stored pairs of texel rows (v3.15.1: 201 -> 73 KB)
    radar_rows, radar_tiles = np.unique(radar_tiles.reshape(-1, 8), axis=0, return_inverse=True)
    assert len(radar_rows) < 65536
    radar_tiles = radar_tiles.reshape(-1).astype('<u2')
    shb = b''.join(struct.pack('<HHbbBB', int(round(x * U)), int(round(y * U)), int(round(ex * U)), int(round(ey * U)), t, 0) for x, y, ex, ey, t in shops)
    secs = [('chunk_tab', ct), ('chunk_rec', bytes(cb)), ('ground_index', ground_index), ('ground_data', ground_data), ('ground_quads', ground_quads), ('seg_refs', bytes(refs)), ('segs', bytes(sb)), ('seg_x', segx), ('zvar', zvar),
            ('bld_start', bstart), ('blds', bytes(bb)), ('tree_start', tstart), ('trees', tb), ('tree_kind', tk),
            ('lamp_start', lstart), ('lamps', lb), ('hmap', HC.tobytes()), ('radar_index', radar_index.tobytes()), ('radar_tiles', radar_tiles.tobytes()), ('radar_rows', radar_rows.tobytes()), ('shops', shb), ('dist_chunk', dist[0]), ('tower_start', wstart), ('towers', bytes(wb))] + list(navsecs)
    secs += [('furn_start', fstart), ('furn', fb)]
    secs.append(('letters', b''.join(struct.pack('<HHBBH', int(round(x * U)), int(round(y * U)), d, 0, 0) for x, y, d in letters)))
    secs.append(('collision', collision_grid(chunks, table, side, bb)))
    HDR = 8 + 8 * len(secs)
    out = bytearray(); offs = []
    pos = HDR
    for name, data in secs:
        pos = (pos + 3) & ~3; offs.append((pos, len(data))); pos += len(data)
    out += struct.pack('<4sI', b'NMAP', 3)
    for o, n in offs: out += struct.pack('<II', o, n)
    for (name, data), (o, n) in zip(secs, offs):
        out += b'\0' * (o - len(out)); out += data
    open(path, 'wb').write(out)
    counts = dict(segs=len(segs), chunks=len(chunks), blds=len(bflat), trees=len(tflat), lamps=len(lflat), shops=len(shops), furn=len(fflat), letters=len(letters))
    if navcounts: counts.update(navcounts)
    print('blob', path, len(out), 'bytes', counts)
    # the header the game reads: section order and counts
    with open(hdr_path, 'w') as f:
        f.write('/* written by tools/gen_map.py: where each table sits in build/newmap/newmap.bin */\n')
        f.write('#ifndef NEWMAP_GEN_H\n#define NEWMAP_GEN_H\n')
        for (name, data), (o, n) in zip(secs, offs): f.write('#define NM_OFF_%s %d\n#define NM_LEN_%s %d\n' % (name.upper(), o, name.upper(), n))
        for k, v in counts.items(): f.write('#define NM_N_%s %d\n' % (k.upper(), v))
        f.write('#define NM_N_ZVAR %d\n' % (len(zvar) // 4))
        f.write('#define NM_ZR { %s }   /* shaded zone tables: 1/8 m either side of the centre line, per class */\n' % ', '.join(str(r) for r in ZR))
        f.write('#define NM_BLOB_SIZE %d\n' % len(out))
        f.write('#define NM_NC %d          /* 64 m chunks per side */\n' % NC)
        f.write('#define NM_HMAP_W %d     /* height map: %d m cells, (height + 1 m) * 4 */\n' % (HC.shape[0], HCELL))
        f.write('#define NM_RADAR_W %d    /* radar: 2 m texels, two per byte */\n' % radar.shape[0])
        f.write('#define NM_CLS_W8 { %s }   /* half width of each road class, 1/8 m: lane street edge avenue highway */\n' %
                ', '.join(str(int(W[c] / 2 * 8)) for c in ('lane', 'street', 'edge', 'avenue', 'highway')))
        f.write('#define NM_SAFE0 %d   /* the first safehouse: one per district, in NM_D_ order */\n' % (len(SHOP_TAB) + 1 + len(OUTER_SHOPS)))
        f.write('#ifndef __ASSEMBLER__\nenum { %s, NM_NDIST };\n#endif\n' % ', '.join('NM_D_' + n.upper() for n in DIST_IDS))
        f.write('#define NM_DBOX { %s }   /* district outline bounding boxes (units): x0, y0, x1, y1 */\n' %
                ', '.join('{ %d, %d, %d, %d }' % tuple(int(round(v * U)) for v in b) for b in dist[1]))
        x0, y0 = START
        f.write('#define NM_START_X %d\n#define NM_START_Y %d\n#define NM_START_HEAD %d\n' % (int(x0 * U), int(y0 * U), START_HEAD))
        f.write('#endif\n')
    return counts

def stats(M):
    N = MW; T = 64; uniq = {}; kinds = {}
    for j in range(0, N, T):
        for i in range(0, N, T):
            t = M[j:j + T, i:i + T]
            key = t.tobytes()
            uniq.setdefault(key, 0); uniq[key] += 1
    return len(uniq)

CLEAN = clean_roads()

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'build/newmap'
    os.makedirs(out, exist_ok=True)
    print('roads', len(roads), 'segments', sum(len(p) - 1 for p, _ in roads), 'km', round(sum(sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(p[:-1], p[1:])) for p, _ in roads) / 1000, 1))
    M, R, landm = build_cells()
    print('land km2', landm.sum() / 1e6, 'unique 64 m tiles (1 m cells)', stats(M))
    blds, occ = place_buildings(M)
    club, club_door = place_clubhouse(M, occ)
    blds.append(club)
    print('buildings', len(blds), {d: sum(1 for b in blds if b['d'] == d) for d in DSTYLE})
    segs, sid, inside_n, cell, side = build_vector(landm, M)
    chunks, table = pack_chunks(segs, sid, inside_n, cell)
    nsl = sum(len(i) for i, _ in chunks)
    print('segments', len(segs), 'unique chunks', len(chunks), 'segment refs', nsl,
          'bytes ~', len(chunks) * 1024 + nsl * 2 + len(segs) * 16 + len(table) * 2, 'max segs/chunk', max(len(i) for i, _ in chunks))
    trees = place_trees(M, occ); lamps = place_lamps(M)
    # no tree in a junction: the game gives junction asphalt the whole 2 m cell (two or more roads cover it)
    nt = len(trees)
    def on_asphalt(x, y):                     # the renderer's rule (nm_surface): the cell's segment, asphalt within w of its line
        cj, ci = min(int(y // CELL), MW // 2 - 1), min(int(x // CELL), MW // 2 - 1)
        if inside_n[cj, ci] >= 2: return True
        k = sid[cj, ci]
        if k < 0: return False
        ax, ay, bx, by, w, cls = segs[k]
        L = math.hypot(bx - ax, by - ay)
        lat = abs((x - (ax + bx) / 2) * -(by - ay) / L + (y - (ay + by) / 2) * (bx - ax) / L)
        return lat <= w + 0.6                 # and a little margin: a trunk on the kerb line looks wrong too
    trees = [t for t in trees if not on_asphalt(t[0], t[1])]
    print('trees in junctions dropped', nt - len(trees))
    # where a new game starts: the right-hand lane of the Old Town street nearest the Act One corner
    global START, START_HEAD
    tx_, ty_ = 1180 + OFS, 2010 + OFS
    # (chosen among the plain SEG_MAX pieces, before the end pieces are split off, so it stays put)
    plain = []
    for pts, cls in roads:
        for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
            L = math.hypot(bx - ax, by - ay)
            if L <= 1e-3: continue
            n_ = max(1, int(math.ceil(L / SEG_MAX)))
            for j in range(n_):
                plain.append((ax + (bx - ax) * j / n_, ay + (by - ay) * j / n_, ax + (bx - ax) * (j + 1) / n_, ay + (by - ay) * (j + 1) / n_, W[cls] / 2, cls))
    k = min((i for i, sg in enumerate(plain) if sg[5] in ('street', 'avenue') and math.hypot(sg[2] - sg[0], sg[3] - sg[1]) > 30),
            key=lambda i: math.hypot((plain[i][0] + plain[i][2]) / 2 - tx_, (plain[i][1] + plain[i][3]) / 2 - ty_))
    ax, ay, bx, by, w, cls = plain[k]; L = math.hypot(bx - ax, by - ay); dx, dy = (bx - ax) / L, (by - ay) / L
    START = ((ax + bx) / 2 - dy * w / 2, (ay + by) / 2 + dx * w / 2)
    START_HEAD = int(round(math.atan2(dy, dx) / (2 * math.pi) * 4096)) & 4095   # game headings: forward = (cos, sin)
    print('start', START, START_HEAD, cls)
    HC = build_heights(landm); radar = build_radar(M, blds)
    print('trees', len(trees), 'lamps', len(lamps), 'height max m', HC.max() / 4 - 1)
    navsecs, navcounts = nav_pack(*build_nav())
    rails = place_rails(M) if not os.environ.get('NO_RAILS') else []
    print('guard rails', len(rails), 'pieces', round(sum(math.hypot(r_['c'][1][0] - r_['c'][0][0], r_['c'][1][1] - r_['c'][0][1]) for r_ in rails) / 1000, 2), 'km')
    shops = place_shops(M, blds, trees, lamps, START)
    shops.insert(len(SHOP_TAB), club_door + (SHOP_GOLF,))                # shop 36: the golf clubhouse
    print('shops', len(shops), [(round(s[0]), round(s[1])) for s in shops if s[4] in (SHOP_SAFE, SHOP_MOD)])
    furn = place_furniture(M, trees, lamps, shops, on_asphalt)
    print('furniture', len(furn), [sum(1 for f in furn if f[3] == k) for k in range(16)])
    segx, zvar = street_details(segs, sid, inside_n, blds)
    blds = blds + rails
    letters = place_letters(M, blds, trees, furn, shops, START)
    print('letters', [(round(x), round(y), DIST_IDS[d]) for x, y, d in letters])
    write_blob(os.path.join(out, 'newmap.bin'), sys.argv[2] if len(sys.argv) > 2 else os.path.join(out, 'newmap_gen.h'), chunks, table, segs, side, blds, trees, lamps, HC, radar, navsecs, navcounts, shops, district_chunks(M), segx, zvar, furn, letters)
    Image.fromarray((HC.astype(np.float32) * 2).clip(0, 255).astype(np.uint8)).save(os.path.join(out, 'heights.png'))
    for name, (x0, y0) in (('oldtown', (1000, 1950)), ('downtown', (1050, 1150)), ('brook', (1900, 1500)), ('hills', (1150, 380)), ('shore', (850, 1300))):
        decode_preview(chunks, table, segs, side, x0 + OFS - 64, y0 + OFS - 64, 128, 4).save(os.path.join(out, 'dec_%s.png' % name))
    pal = {WATER: (72, 128, 186), LOT: (214, 204, 184), SIDEWALK: (170, 168, 160), ROAD: (90, 90, 96), ROADC: (230, 200, 70), ROADE: (240, 240, 240), PARK: (110, 160, 90)}
    pal[SAND] = (232, 216, 168); pal[GRASS] = (124, 184, 92); pal[GGREEN] = (150, 210, 110)
    img = np.zeros((MW, MW, 3), np.uint8)
    for k, c in pal.items(): img[M == k] = c
    im = Image.fromarray(img); dd = ImageDraw.Draw(im)
    for b in blds:
        v = int(min(255, 90 + b['h'] * 2.5)); dd.polygon(b['c'], fill=(v, v - 30, v - 60), outline=(60, 50, 40))
    for x, y, k in trees: dd.ellipse((x - 3, y - 3, x + 3, y + 3), fill=(40, 100, 40) if k == 0 else (60, 130, 50))
    for x, y, hd in lamps: dd.rectangle((x - 0.7, y - 0.7, x + 0.7, y + 0.7), fill=(250, 240, 120))
    im.save(os.path.join(out, 'cells.png')); img = np.asarray(im)
    Image.fromarray(img).resize((1024, 1024), Image.LANCZOS).save(os.path.join(out, 'preview.png'))
