# New map compiler (NEWMAP): turns the approved concept (tools/map_concept.py) into game data.
#   * a vector road graph (polylines with a width class), built so every street ends on another street
#   * 1 m terrain cells (material + lateral lane coordinate, the terrain_m / terrain_r codes of gen_terrain.py)
#   * buildings as quads facing their street, trees, the radar map
# World frame: metres, map MW x MW, origin at the north-west corner; the game puts its origin at the map
# centre so coordinates fit in s16 units (1/16 m).
# Usage: python3 tools/gen_map.py build/newmap  (writes preview.png, stats, and the binary tables)
import math, random, sys, os, json
import numpy as np
from PIL import Image, ImageDraw

MW = 3072
GRASS_, WATER, SAND, GRASS, DIRT, ROAD, ROADC, ROADE, PATH, GRAVEL = range(10)
LOT, SIDEWALK, PARK = 10, 11, 12            # new codes (lot surface, sidewalk, park lawn)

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

def edge_ring(dname):
    return inset(DIST[dname], EDGE_IN)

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
        for di, dj in ((1, 0), (0, 1), (1, 1) if r.random() < 0.18 else (0, 0)):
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
for d in DIST: add_road(edge_ring(d) + [edge_ring(d)[0]], 'edge')        # every district closed off by a street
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
for piece in clip_polyline(spline(P_([(1320, 640), (1255, 950), (1135, 1300), (1010, 1640), (975, 1800), (1000, 2000), (1050, 2200), (1045, 2335)])), edge_ring('downtown') + []): add_road(piece, 'avenue')
for piece in clip_polyline(spline(P_([(975, 1790), (1000, 2000), (1050, 2200), (1045, 2335)])), edge_ring('oldtown')): add_road(piece, 'avenue')
for piece in clip_polyline(spline(P_([(1712, 2010), (1950, 2150), (2250, 2300), (2650, 2420), (2845, 2440)])), edge_ring('brookside')): add_road(piece, 'avenue')
HIGHWAYS = [
    [(912, 380), (915, 560), (873, 850), (856, 1150), (866, 1450), (887, 1750), (917, 2050), (968, 2285), (1030, 2340)],
    [(1330, 200), (1375, 380), (1400, 600), (1437, 900), (1468, 1200), (1438, 1500), (1370, 1800), (1268, 2050), (1125, 2290), (1030, 2340)],
    [(1742, 2010), (1900, 1900), (2050, 1600), (2010, 1300), (1900, 1000), (1850, 700), (1800, 420), (1760, 200), (1700, 185)],
    [(1760, 2500), (2000, 2565), (2400, 2545), (2700, 2560), (2840, 2420), (2850, 1900), (2810, 1300), (2830, 700), (2790, 230), (2500, 150), (2100, 150), (1760, 200)],
    [(470, 160), (455, 560), (505, 880), (470, 1150), (380, 1420), (250, 1620), (150, 1610), (130, 1200), (165, 800), (140, 420), (250, 175), (470, 160), (455, 560)],
]
for h in HIGHWAYS: add_road(spline(P_(h)), 'highway')
BRIDGES = [((560, 380), (912, 380)), ((1440, 520), (1640, 520)), ((1495, 1300), (1680, 1300)), ((1365, 1980), (1690, 1990)), ((1330, 200), (1665, 180)), ((1750, 2505), (780, 2465))]
for a, b in BRIDGES: add_road(P_([a, b]), 'highway')
for x in (1840, 2050, 2250): add_road(P_([(x, CREEK_Y - 40), (x, CREEK_Y + 40)]), 'street')     # over the creek
PARKS = {'harbor': None, 'prospect': None}

# ------------------------------------------------------------------ rasterise: 1 m cells
def build_cells():
    N = MW
    land = Image.new('L', (N, N), 0); dl = ImageDraw.Draw(land)
    for v in LAND.values(): dl.polygon(v, fill=255)
    creek = chaikin(P_([(1640, 1105), (1800, 1090), (1950, 1130), (2100, 1110), (2260, 1150), (2330, 1185), (2320, 1215), (2250, 1185), (2100, 1145), (1950, 1165), (1800, 1125), (1640, 1145)]), 3)
    dl.polygon(creek, fill=0)
    landm = np.asarray(land) > 127
    M = np.where(landm, LOT, WATER).astype(np.uint8)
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
    return M, R, landm

# ------------------------------------------------------------------ vector ground: 2 m cells naming their road segment
# Each 64 m chunk holds 32 x 32 cells of 2 m. A cell byte is either a background material (bit 7 set:
# lot, park, sand, water...) or the index of a road segment in the chunk's list (0..126), or 127 =
# junction asphalt (no markings). The renderer works out kerb, lane lines and the far side's surface from the
# segment's exact centre line, so edges stay sharp at any angle and the ROM holds ~1 KB per chunk.
CELL = 2.0
JUNCTION = 127
def segments():
    out = []
    for pts, cls in roads:
        for (ax, ay), (bx, by) in zip(pts[:-1], pts[1:]):
            L = math.hypot(bx - ax, by - ay)
            if L > 1e-3: out.append((ax, ay, bx, by, W[cls] / 2, cls))
    return out

def build_vector(landm, M1):
    N = MW // 2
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
    BGCODE = {LOT: 0x80, WATER: 0x81, PARK: 0x82, SAND: 0x83, GRASS: 0x84, SIDEWALK: 0x85}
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

BGRGB = {0x80: (196, 188, 172), 0x81: (60, 104, 150), 0x82: (92, 140, 74), 0x83: (226, 210, 160), 0x84: (100, 150, 80), 0x85: (160, 158, 152)}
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

def stats(M):
    N = MW; T = 64; uniq = {}; kinds = {}
    for j in range(0, N, T):
        for i in range(0, N, T):
            t = M[j:j + T, i:i + T]
            key = t.tobytes()
            uniq.setdefault(key, 0); uniq[key] += 1
    return len(uniq)

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'build/newmap'
    os.makedirs(out, exist_ok=True)
    print('roads', len(roads), 'segments', sum(len(p) - 1 for p, _ in roads), 'km', round(sum(sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(p[:-1], p[1:])) for p, _ in roads) / 1000, 1))
    M, R, landm = build_cells()
    print('land km2', landm.sum() / 1e6, 'unique 64 m tiles (1 m cells)', stats(M))
    segs, sid, inside_n, cell, side = build_vector(landm, M)
    chunks, table = pack_chunks(segs, sid, inside_n, cell)
    nsl = sum(len(i) for i, _ in chunks)
    print('segments', len(segs), 'unique chunks', len(chunks), 'segment refs', nsl,
          'bytes ~', len(chunks) * 1024 + nsl * 2 + len(segs) * 16 + len(table) * 2, 'max segs/chunk', max(len(i) for i, _ in chunks))
    for name, (x0, y0) in (('oldtown', (1000, 1950)), ('downtown', (1050, 1150)), ('brook', (1900, 1500)), ('hills', (1150, 380)), ('shore', (850, 1300))):
        decode_preview(chunks, table, segs, side, x0 + OFS - 64, y0 + OFS - 64, 128, 4).save(os.path.join(out, 'dec_%s.png' % name))
    pal = {WATER: (72, 128, 186), LOT: (214, 204, 184), SIDEWALK: (170, 168, 160), ROAD: (90, 90, 96), ROADC: (230, 200, 70), ROADE: (240, 240, 240), PARK: (110, 160, 90)}
    img = np.zeros((MW, MW, 3), np.uint8)
    for k, c in pal.items(): img[M == k] = c
    Image.fromarray(img).save(os.path.join(out, 'cells.png'))
    Image.fromarray(img).resize((1024, 1024), Image.LANCZOS).save(os.path.join(out, 'preview.png'))
