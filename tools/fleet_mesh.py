"""The owner's fleet re-rendered from its GLB/glTF models with the game's own lighting
(carmesh.render_pr: the street HDRI, sun, shadow maps, ACES), so every vehicle gets the same
light, paint and glass as each other and as the people and props.

Parts are sorted into the renderer's materials per glTF material (the names were stripped by the
debranding, so it goes by properties): glass (see-through, transmissive, or set in OVERRIDE), lamp
lenses (emissive), tyres (very dark, low), chrome/alloy (metallic), dark trim (plastic) and paint.
All glass gets one shared tint, so it looks the same on every car."""
import os, sys, hashlib
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import gltf_load
from carmesh import MeshCar

GLASS_ALB = (0.035, 0.045, 0.055)          # one tint for every windscreen and window
NO_VOTE = {24}                     # clean textures where the speck vote only eats window edges
W3 = np.array((0.30, 0.59, 0.11))
# per vehicle id: material index -> material id, where the automatic sort gets it wrong
OVERRIDE = {38: {3: 5},          # expedition utility: the black roof rack is trim, not glass
            26: {8: 1},          # widebody roadster (open top): the windscreen is drawn as plain grey
            25: {2: 0}}          # widebody sports coupe: the body kit (arch flares) is painted in the body colour
# per vehicle id: windows painted into a texture: (materials or None for the one-texture body,
# darkest-glass brightness limit, lowest glass height / H, steepest |normal z|, optional brightness floor)
TEXGLASS = {24: (None, 0.20, 0.50, 0.95),         # touring supercar: one texture, black glass
            33: (None, 0.40, 0.55, 0.98),         # family sedan: one texture, grey glass (about 0.22 against 0.7+ paint)
            11: (None, 1.10, 0.55, 0.985, 0.30)}  # classic pony coupe: one texture, grey and white glass (stripes are near black: brightness floor 0.30)
# per vehicle id: open windows or empty window holes (no glass in the model). The cabin's outer hull
# (per 5 cm slice, set 2 cm inside) is added as glass over x from..to and above the belt z0, so a hole
# shows glass while solid body on the hull stays in front. Metres: (x from, x to, z0 belt, z1 roof).
CABIN = {3: (-1.00, 1.20, 0.62, 1.16),           # retro patrol coupe: windows wound down
         15: (-1.60, 1.10, 0.93, 1.36),          # classic full-size coupe: side windows wound down
         23: (-0.60, 1.30, 0.68, 1.06)}          # aero hypercar: window holes

def _components(T, g=0.004):
    """connected parts (triangles sharing a vertex position)"""
    q = np.round(T.reshape(-1, 3) / g).astype(np.int64)
    _, vid = np.unique(q, axis=0, return_inverse=True); vid = vid.reshape(-1, 3)
    lab = np.arange(vid.max() + 1)
    for _ in range(400):
        m = lab[vid].min(1)
        new = lab.copy()
        for k in range(3): np.minimum.at(new, vid[:, k], m)
        new = new[new]
        if (new == lab).all(): break
        lab = new
    return lab[vid[:, 0]]

def _hull2(P):
    """2D convex hull (monotone chain), counter-clockwise"""
    P = np.unique(np.round(P, 4), axis=0)
    if len(P) < 3: return P
    def half(pts):
        h = []
        for p in pts:
            while len(h) >= 2 and (h[-1][0] - h[-2][0]) * (p[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (p[0] - h[-2][0]) <= 0: h.pop()
            h.append(tuple(p))
        return h
    lo = half(P); hi = half(P[::-1])
    return np.array(lo[:-1] + hi[:-1])

def cabin_caps(T, box, inset=0.02, dx=0.05, nth=41):
    """glass triangles over the cabin's upper hull (see CABIN)"""
    x0, x1, z0, z1 = box
    E = np.concatenate((T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]))      # all edges
    cz = (z0 + z1) / 2 - 0.15
    th = np.radians(np.linspace(-105, 105, nth))
    xs = np.arange(x0, x1 + 1e-6, dx); grid = []
    for x in xs:
        a, b = E[:, 0], E[:, 1]                 # the exact cross-section: edges crossing the plane
        cr = (a[:, 0] - x) * (b[:, 0] - x) <= 0
        a, b = a[cr], b[cr]; den = b[:, 0] - a[:, 0]
        t = np.where(np.abs(den) > 1e-9, (x - a[:, 0]) / np.where(np.abs(den) > 1e-9, den, 1), 0.5)
        P = (a + (b - a) * t[:, None])[:, 1:]
        P = P[P[:, 1] > z0 - 0.25]
        row = np.full((nth, 3), np.nan)
        if len(P) >= 3:
            h = _hull2(P); e0 = h; e1 = np.roll(h, -1, 0)
            for k, t in enumerate(th):
                d = np.array((np.sin(t), np.cos(t)))
                best = None
                for a, b in zip(e0, e1):      # ray c + r d against edge a..b
                    m = np.array(((d[0], a[0] - b[0]), (d[1], a[1] - b[1])))
                    det = np.linalg.det(m)
                    if abs(det) < 1e-12: continue
                    r, u = np.linalg.solve(m, a - np.array((0.0, cz)))
                    if r > 0 and -1e-6 <= u <= 1 + 1e-6: best = r if best is None else max(best, r)
                if best is not None and best > inset:
                    y, z = (best - inset) * d + (0.0, cz)
                    if z >= z0: row[k] = (x, y, z)
        grid.append(row)
    G = np.array(grid); tris = []
    for i in range(len(xs) - 1):
        for k in range(nth - 1):
            q = (G[i, k], G[i + 1, k], G[i + 1, k + 1], G[i, k + 1])
            if all(np.isfinite(c).all() for c in q): tris += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
    return np.array(tris, np.float64).reshape(-1, 3, 3)

def find_wheels(T):
    """(x centre, radius, y from, y to) per wheel: ground contact patches give the centre and width;
    the radius comes from a round part there (the tyre), else from the tread circle through the contact"""
    cen = T.mean(1); con = T[..., 2].min(1) < 0.08
    comp = _components(T); out = []
    for fx in (1, -1):
        for sy in (1, -1):
            g = con & (np.sign(cen[:, 0]) == fx) & (np.sign(cen[:, 1]) == sy)
            if g.sum() < 3: continue
            P = T[g].reshape(-1, 3); P = P[P[:, 2] < P[:, 2].min() + 0.03]
            xc = (np.percentile(P[:, 0], 5) + np.percentile(P[:, 0], 95)) / 2
            ylo, yhi = np.percentile(P[:, 1], 1), np.percentile(P[:, 1], 99)
            r = None; best = None
            for k in np.unique(comp[g]):
                Q = T[comp == k].reshape(-1, 3); lo, hi = Q.min(0), Q.max(0); e = hi - lo
                d = abs((lo[0] + hi[0]) / 2 - xc)
                # a round part (the tyre) near the contact patch; a body kit near the ground can pull the
                # patch centre off, so the tyre's own centre and width win
                if abs(e[0] - e[2]) < 0.06 and 0.45 < e[2] < 1.1 and e[1] < 0.7 and d < 0.6 and (best is None or d < best[0]):
                    best = (d, e[2] / 2, (lo[0] + hi[0]) / 2, lo[1], hi[1])
            if best is not None:
                _, r, xc, ylo0, yhi0 = best
                if best[0] > 0.15: ylo, yhi = ylo0, yhi0
            if r is None:
                V = np.unique(T.reshape(-1, 3), axis=0)
                V = V[(V[:, 1] >= ylo - 0.02) & (V[:, 1] <= yhi + 0.02) & (np.abs(V[:, 0] - xc) < 0.75) & (V[:, 2] > 0.30) & (V[:, 2] < 1.1)]
                rc = ((V[:, 0] - xc) ** 2 + V[:, 2] ** 2) / (2 * V[:, 2])
                h, e = np.histogram(rc, bins=np.arange(0.28, 0.455, 0.005))
                r = float(e[np.convolve(h, (1, 2, 1), 'same').argmax()] + 0.0025)
            out.append((xc, r, ylo, yhi))
    # both wheels on an axle are the same: the smaller estimate (a body kit only ever makes one too big)
    for i in range(len(out)):
        for j in range(len(out)):
            if i != j and np.sign(out[i][0]) == np.sign(out[j][0]) and out[j][1] < out[i][1] - 0.03:
                xc_, r_, a_, b_ = out[i]; out[i] = (out[j][0], out[j][1], a_, b_)
    return out

def decimate(T, g=0.015):
    """vertex clustering on a g-metre grid: plenty for sprites drawn at 4-9 cm per pixel.
    Returns the triangles to keep; snap() moves their corners onto the grid so they close up
    the space the dropped ones leave (without it a dense surface such as a windscreen gets holes)."""
    q = np.round(T / g).astype(np.int64)
    key = (q[..., 0] * 73856093) ^ (q[..., 1] * 19349663) ^ (q[..., 2] * 83492791)
    ok = (key[:, 0] != key[:, 1]) & (key[:, 1] != key[:, 2]) & (key[:, 0] != key[:, 2])
    s = np.sort(key, 1)
    _, first = np.unique(s, axis=0, return_index=True)
    keep = np.zeros(len(T), bool); keep[first] = True
    return np.nonzero(ok & keep)[0]

def classify(T, C, A, N, MI, mats, vid):
    """material id per triangle"""
    H = T[..., 2].max()
    area = 0.5 * np.linalg.norm(np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]), axis=1)
    zc = T[..., 2].mean(1)
    mat = np.zeros(len(T), np.int32)
    feats = {}
    atl = np.zeros(len(T), bool)
    fn0 = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); fnz = fn0[:, 2] / np.maximum(np.linalg.norm(fn0, axis=1), 1e-12)
    for mi in np.unique(MI):
        sel = MI == mi
        m = mats[mi] if mi >= 0 else {}
        pb = m.get('pbrMetallicRoughness', {})
        w = area[sel] + 1e-12
        col = (C[sel] * w[:, None]).sum(0) / w.sum()
        L = float(col @ W3); sat = float(col.max() - col.min())
        met = pb.get('metallicFactor', 1.0 if 'metallicRoughnessTexture' in pb else 1.0)
        if 'metallicRoughnessTexture' not in pb: met = pb.get('metallicFactor', 1.0)
        rough = pb.get('roughnessFactor', 1.0)
        em = np.array(m.get('emissiveFactor', [0, 0, 0])); emis = float(em.max()) > 0.2 or 'emissiveTexture' in m
        trans = 'KHR_materials_transmission' in m.get('extensions', {})
        blend = m.get('alphaMode', 'OPAQUE') == 'BLEND'
        coat = 'KHR_materials_clearcoat' in m.get('extensions', {})
        alpha = float((A[sel] * w).sum() / w.sum())
        z50 = float(np.median(zc[sel])) / H
        frac = float(w.sum() / area.sum())
        nzm = float((np.abs(fnz[sel]) * w).sum() / w.sum())
        atlas = frac > 0.3 and 'baseColorTexture' in pb
        codex_glass = np.abs(col - (0.04, 0.055, 0.07)).max() < 0.02 and abs(met - 0.16) < 0.03 and abs(rough - 0.25) < 0.08
        if trans or (blend and alpha < 0.95) or codex_glass: k = 1     # the fleet's shared glass material too
        elif atlas: k = 0                                   # one texture for most of the car: sorted per triangle below
        elif L < 0.13 and sat < 0.06 and rough < 0.65 and z50 > 0.5 and frac < 0.15 and nzm < 0.8 and not emis and not coat: k = 1   # dark grey, high, sloped, no clear coat: glass
        elif emis and frac < 0.05: k = 8 if col[0] > col[1] * 1.6 and col[0] > 0.25 else 4
        elif L < 0.07 and z50 < 0.35: k = 2
        elif met > 0.6 and frac < 0.12 and L > 0.45: k = 7       # small metallic parts: chrome, alloy wheels
        elif met > 0.6 and frac < 0.12: k = 3
        elif L < 0.10 and sat < 0.06 and frac < 0.10: k = 5
        else: k = 0
        k = OVERRIDE.get(vid, {}).get(int(mi), k)
        mat[sel] = k
        if atlas: atl[sel] = True
        feats[int(mi)] = (k, col.round(2), round(alpha, 2), round(met, 2), round(rough, 2), emis, trans, blend, round(z50, 2), round(frac, 3))
    Lt = C @ W3; sat = C.max(1) - C.min(1)
    fn = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
    cen = T.mean(1)
    # per triangle: see-through texels are glass; on one-texture cars, dark grey sloped or upright faces above the belt
    mat[(A < 0.75) & (mat != 1)] = 1
    if vid in CABIN: mat[(A < 0.75) & (zc > CABIN[vid][3] + 0.03)] = 4      # see-through parts on the roof: the light bar
    if area[mat == 1].sum() < 0.02 * area.sum() and atl.any():      # (almost) no glass found: look in the texture
        wa = area[atl]; bsat = float((sat[atl] * wa).sum() / max(wa.sum(), 1e-12))
        if bsat > 0.15: g = atl & (sat < 0.08) & (zc > 0.6 * H) & (np.abs(fn[:, 2]) < 0.9)     # coloured car: grey faces up top are glass
        else: g = atl & (Lt < 0.26) & (sat < 0.10) & (zc > 0.55 * H) & (np.abs(fn[:, 2]) < 0.9)
        # keep only solid patches (a 10 cm voxel vote), not dark specks in a noisy body texture
        vk = np.floor(T.mean(1) / 0.10).astype(np.int64); vk = (vk[:, 0] * 1000003 + vk[:, 1]) * 1000003 + vk[:, 2]
        u, inv = np.unique(vk, return_inverse=True)
        tot = np.bincount(inv, area, len(u)); gl = np.bincount(inv, area * g, len(u))
        if vid not in NO_VOTE: g &= (gl / np.maximum(tot, 1e-12))[inv] > 0.5
        mat[g] = 1
    # dark trim up high on sloped or upright faces is tinted glass (or pillars, which read the same)
    Lh = np.abs(T[..., 0]).max()
    mat[(mat == 5) & (zc > 0.6 * H) & (np.abs(fn[:, 2]) < 0.85) & (np.abs(cen[:, 0]) < 0.7 * Lh)] = 1
    # windows painted into a texture (set per vehicle)
    if vid in TEXGLASS:
        ms, lmax, zmin, nzmax = TEXGLASS[vid][:4]; lmin = TEXGLASS[vid][4] if len(TEXGLASS[vid]) > 4 else -1.0
        sel = atl.copy() if ms is None else np.isin(MI, ms)
        # judge each 8 cm patch by its average brightness, so texture grain and specks don't decide
        vk = np.floor(cen / 0.08).astype(np.int64); vk = (vk[:, 0] * 1000003 + vk[:, 1]) * 1000003 + vk[:, 2]
        u, inv = np.unique(vk, return_inverse=True)
        wa = area * sel
        Lm = np.bincount(inv, wa * Lt, len(u)) / np.maximum(np.bincount(inv, wa, len(u)), 1e-12)
        Sm = np.bincount(inv, wa * sat, len(u)) / np.maximum(np.bincount(inv, wa, len(u)), 1e-12)
        g = sel & (Lm[inv] < lmax) & (Lm[inv] > lmin) & (Sm[inv] < 0.10) & (zc > zmin * H) & (np.abs(fn[:, 2]) < nzmax)
        gf = np.bincount(inv, area * g, len(u)) / np.maximum(np.bincount(inv, wa, len(u)), 1e-12)
        g |= sel & (gf[inv] > 0.5)                              # slivers and specks in a glass patch go with it
        mat[g] = 1
    # wheels: parts that sit inside a wheel are tyre (dark) or wheel metal, whatever their material says
    inw = np.zeros(len(T), bool); core = np.zeros(len(T), bool); rel = np.full(len(T), 9.0)
    for xc, r, ylo, yhi in find_wheels(T):
        d = np.hypot(cen[:, 0] - xc, zc - r) / r
        w = (d < 1.02) & (cen[:, 1] > ylo - 0.10) & (cen[:, 1] < yhi + 0.10)
        core |= ((d < 0.97) & (cen[:, 1] > ylo - 0.03) & (cen[:, 1] < yhi + 0.03)) | ((d < 0.70) & (cen[:, 1] > ylo - 0.08) & (cen[:, 1] < yhi + 0.08))    # surely wheel (domed hub caps stick out; arch flares don't count), whatever the material
        inw |= w; rel = np.where(w, np.minimum(rel, d), rel)
    wheel = np.zeros(len(T), bool)
    for mi in np.unique(MI):
        sel = MI == mi
        if atl[sel].all(): wheel |= sel & core                              # one-texture body: per triangle, only surely inside (not arch flares)
        elif area[sel & core].sum() > 0.7 * area[sel].sum(): wheel |= sel     # (core: arch flares beside the tyre are body)
    wheel |= core
    wheel &= (mat != 4) & (mat != 8)
    tyre = wheel & ((Lt < 0.25) | ((rel > 0.8) & (Lt < 0.5)))       # dark is rubber (or a black steel wheel); grey printed sidewalls too; white walls stay
    mat[tyre] = 2
    mat[wheel & ~tyre & (mat != 7)] = 3
    return mat, feats

def snap(T, g=0.015):
    return np.round(T / g) * g

class FleetMesh(MeshCar):
    shadow_off = (0.0, 0.0)
    core_shadow = -9.0
    expo_k = float(os.environ.get('FLEET_EXPO', '2.0'))    # exposure: as bright as the game's other sprites
    def __init__(self, path, vid, dims_m=None):
        T, C, A, N, MI, mats, CR = gltf_load.load(path)
        keep = decimate(T); T, C, A, N, MI, CR = snap(T[keep]), C[keep], A[keep], N[keep], MI[keep], CR[keep]
        mn, mx = T.reshape(-1, 3).min(0), T.reshape(-1, 3).max(0)
        T = T - np.array(((mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, mn[2]))
        mat, self.feats = classify(T, CR, A, N, MI, mats, vid)    # sorted on the stored (linear) colours
        C = C.copy()
        area = 0.5 * np.linalg.norm(np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]), axis=1)
        big = max(np.unique(MI), key=lambda mi: area[(MI == mi) & (mat == 0)].sum())
        main = np.median(C[(MI == big) & (mat == 0)], 0) if ((MI == big) & (mat == 0)).any() else None
        for mi in np.unique(MI):                 # paint: clean colour per material; small "paint" parts stay as drawn
            sel = (MI == mi) & (mat == 0)
            if not sel.any(): continue
            fr = area[sel].sum() / area.sum()
            # small parts in the body colour (bonnet, doors, mirrors) are paint; other small parts keep their own colour
            if fr < 0.03 and (main is None or np.abs(np.median(C[sel], 0) - main).max() > 0.08): mat[sel] = 9; continue
            Lm = C[sel] @ W3
            p10, p90 = np.percentile(Lm, [10, 90])
            if p90 - p10 < 0.35:                 # no two-tone or decals: the weathering noise goes
                C[sel] = np.median(C[sel], 0)
        if vid in CABIN:                         # glass over empty window holes
            cap = cabin_caps(T, CABIN[vid])
            T = np.concatenate((T, cap)); mat = np.concatenate((mat, np.ones(len(cap), mat.dtype)))
            C = np.concatenate((C, np.zeros((len(cap), 3)))); N = np.concatenate((N, np.full((len(cap), 3, 3), np.nan)))
        C[mat == 1] = GLASS_ALB
        g = mat == 1                             # glass 4 mm outward: it wins over a body panel modelled in the same place
        if g.any():                              # (each corner moves by its own position, so shared corners stay shared)
            d = T[g] - np.array((0, 0, 0.5 * T[..., 2].max()))
            T = T.copy(); T[g] += 0.004 * d / np.maximum(np.linalg.norm(d, axis=-1, keepdims=True), 1e-9)
        self.tris = T.astype(np.float32); self.cols = np.clip(C, 0, 1).astype(np.float32); self.mats = mat
        self.tags = np.arange(len(T))
        fn = np.cross(self.tris[:, 1] - self.tris[:, 0], self.tris[:, 2] - self.tris[:, 0])
        fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
        vn = N.astype(np.float32)
        bad = ~np.isfinite(vn).all(-1)
        vn[bad] = np.repeat(fn[:, None], 3, 1)[bad]
        self.fn = fn; self.vn = vn
        mn, mx = self.tris.reshape(-1, 3).min(0), self.tris.reshape(-1, 3).max(0)
        self.c = (mn + mx) / 2; self.half = (mx - mn) / 2
        h = hashlib.sha1(); h.update(self.tris.tobytes()); h.update(self.cols.tobytes()); h.update(mat.tobytes())
        for f in (__file__, os.path.join(HERE, 'gltf_load.py')): h.update(open(f, 'rb').read())
        self._key = h.digest()
    def footprint(self, gx, gy):
        hx, hy = self.half[0] - 0.12, self.half[1] - 0.10           # rounded box under the body
        qx = np.abs(gx - self.c[0]) - hx + 0.35; qy = np.abs(gy - self.c[1]) - hy + 0.35
        return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - 0.35
    def shade(self, p, n, view, tag, ao):
        return self.cols[tag], self.mats[tag]
    def render_mesh(self, yaw, elev, s, w_sq, rows_up, rows_down, shadow=True):
        return self.render_pr(yaw, elev, s, w_sq, rows_up, rows_down, shadow)
    def cache_key(self): return self._key
