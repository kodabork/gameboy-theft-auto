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
OVERRIDE = {38: {3: 5}}          # expedition utility: the black roof rack is trim, not glass

def decimate(T, g=0.015):
    """vertex clustering on a g-metre grid: plenty for sprites drawn at 4-9 cm per pixel"""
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
    # per triangle: see-through texels are glass; on one-texture cars, dark grey sloped or upright faces above the belt
    mat[(A < 0.75) & (mat != 1)] = 1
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
    mat[(mat == 5) & (zc > 0.6 * H) & (np.abs(fn[:, 2]) < 0.85)] = 1
    # tyres: very dark faces low down (rubber instead of paint or trim)
    mat[((mat == 0) | (mat == 5)) & (Lt < 0.08) & (zc < 0.62)] = 2
    return mat, feats

class FleetMesh(MeshCar):
    shadow_off = (0.0, 0.0)
    core_shadow = -9.0
    expo_k = float(os.environ.get('FLEET_EXPO', '2.0'))    # exposure: as bright as the game's other sprites
    def __init__(self, path, vid, dims_m=None):
        T, C, A, N, MI, mats = gltf_load.load(path)
        keep = decimate(T); T, C, A, N, MI = T[keep], C[keep], A[keep], N[keep], MI[keep]
        mn, mx = T.reshape(-1, 3).min(0), T.reshape(-1, 3).max(0)
        T = T - np.array(((mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, mn[2]))
        mat, self.feats = classify(T, C, A, N, MI, mats, vid)
        C = C.copy(); C[mat == 1] = GLASS_ALB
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
