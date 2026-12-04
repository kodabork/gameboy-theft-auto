# People, next version: real meshes instead of blended blobs. Every body part and garment is a loft of
# measured cross-sections along the skeleton from sprites_people.Human (which keeps the poses and
# animation): torso hips -> waist -> chest -> sloping shoulders, limbs with real profiles, clothes as
# separate shells with crisp hems and cuffs. Parts simply overlap (the rasteriser keeps the nearest
# surface), so no blending is needed. Rendered by carmesh.render_pr (photoreal, same as the cars).
import numpy as np
from sprites_people import Human, OUTFITS
import carmesh
from carmesh import MeshCar
from sprites_sdf import f32

GARMENT = {'player': 'jacket', 'grey': 'jacket', 'red': 'hoodie', 'navy': 'tshirt', 'suit': 'suit', 'green': 'jacket',
           'white': 'tshirt', 'cop': 'uniform', 'bohdan': 'jacket', 'dee': 'jacket', 'marta': 'hoodie', 'woman_a': 'tshirt',
           'woman_b': 'jacket'}
SNEAKERS = {'red', 'navy', 'white', 'green', 'woman_b', 'marta', 'woman_a'}

def _frame(t, fwd):
    t = t / max(np.linalg.norm(t), 1e-9)
    f = fwd - (fwd @ t) * t
    if np.linalg.norm(f) < 1e-4: f = np.array((0, 0, 1.0)) - t[2] * t
    f /= np.linalg.norm(f)
    side = np.cross(t, f)
    return t, f, side

class Loft:
    """triangles of a part lofted along a polyline. stations: (s 0..1 by length, half-width, half-depth,
    forward offset); superellipse cross-sections (exponent e: 2 = ellipse, higher = boxier)"""
    def __init__(self, tris, tags):
        self.T, self.G = tris, tags
    def add(self, pts, stations, tag, fwd=(1, 0, 0), e=2.4, n=18, cap0=True, cap1=True, side_tags=None):
        pts = np.asarray(pts, float); fwd = np.asarray(fwd, float)
        seg = np.linalg.norm(np.diff(pts, axis=0), axis=1); L = seg.sum()
        cum = np.concatenate([[0], np.cumsum(seg)]) / max(L, 1e-9)
        st = sorted(stations)
        # resample: every station plus extra rings in between for smooth profiles
        ss = sorted(set([s for s, *_ in st] + list(np.linspace(st[0][0], st[-1][0], 14))))
        rings = []
        ang = np.linspace(0, 2 * np.pi, n, endpoint=False)
        ca, sa = np.cos(ang), np.sin(ang)
        pw = 2.0 / e
        sx = np.sign(ca) * np.abs(ca) ** pw; sy = np.sign(sa) * np.abs(sa) ** pw
        for s in ss:
            i = int(np.clip(np.searchsorted(cum, s) - 1, 0, len(seg) - 1))
            u = (s - cum[i]) / max(cum[i + 1] - cum[i], 1e-9)
            c = pts[i] + (pts[i + 1] - pts[i]) * u
            t, f, side = _frame(pts[i + 1] - pts[i], fwd)
            hw = np.interp(s, [a[0] for a in st], [a[1] for a in st])
            hd = np.interp(s, [a[0] for a in st], [a[2] for a in st])
            of = np.interp(s, [a[0] for a in st], [a[3] if len(a) > 3 else 0.0 for a in st])
            ring = c[None] + f[None] * (of + hd * sx[:, None]) + side[None] * (hw * sy[:, None])
            rings.append(ring)
        for a, b in zip(rings[:-1], rings[1:]):
            for k in range(n):
                k2 = (k + 1) % n
                self.T.append((a[k], b[k], b[k2])); self.G.append(tag)
                self.T.append((a[k], b[k2], a[k2])); self.G.append(tag)
        for ring, on in ((rings[0], cap0), (rings[-1], cap1)):
            if not on: continue
            c = ring.mean(0)
            for k in range(n):
                self.T.append((c, ring[k], ring[(k + 1) % n])); self.G.append(tag)

class MeshHuman(MeshCar):
    """a person as a mesh, posed by sprites_people.Human"""
    shadow_off = (0.0, 0.0)
    core_shadow = -9.0
    expo_k = 1.45
    def __init__(self, outfit, phase=0.0, mode='idle', **kw):
        self.key = repr((outfit, round(float(phase), 6), mode, sorted((k, round(float(v), 6) if isinstance(v, float) else v) for k, v in kw.items())))
        hum = kw.pop('human', None)
        self.H = hum if hum is not None else Human(outfit, phase, mode=mode, **kw)
        self.o = {k: np.array(v, f32) for k, v in OUTFITS[outfit].items() if isinstance(v, tuple)}
        self.name = outfit; self.mode = mode
        self.fem = OUTFITS[outfit].get('female', False)
        self.skirt = OUTFITS[outfit].get('skirt', False)
        self.longhair = OUTFITS[outfit].get('long', False)
        self.cap = OUTFITS[outfit].get('cap', False)
        self.bikini = OUTFITS[outfit].get('bikini', False)
        self._built = False                 # the mesh is built when first rendered (in the worker process)

    def cache_key(self): return ('MeshHuman' + self.key).encode()

    def footprint(self, gx, gy):
        if self.H.down: return np.sqrt((gx / 0.75) ** 2 + (gy / 0.28) ** 2) * 0.28 - 0.28
        return np.sqrt(gx ** 2 * 0.9 + gy ** 2) - 0.21

    def build(self):
        T, G = [], []
        lf = Loft(T, G)
        H = self.H; J = H.J; f = self.fem
        g = 'bikini' if self.bikini else GARMENT.get(self.name, 'jacket')
        P, W, C, N0, N1, HD = J['pelvis'], J['waist'], J['chest'], J['neck0'], J['neck1'], J['head']
        crotch = P + np.array((0.0, 0, -0.085))
        # ---- torso (the body; mostly hidden under the top, shows at the neck and for t-shirts)
        sp = [crotch, P, W, C, N0]
        if f:
            tor = [(0.0, 0.110, 0.095, -0.01), (0.14, 0.180, 0.118, -0.018), (0.42, 0.122, 0.092, 0.0), (0.63, 0.140, 0.112, 0.022),
                   (0.80, 0.150, 0.100, 0.005), (0.93, 0.168, 0.080, -0.01), (1.0, 0.060, 0.058, 0.0)]
        else:
            tor = [(0.0, 0.115, 0.098, -0.01), (0.14, 0.168, 0.115, -0.015), (0.42, 0.146, 0.104, 0.0), (0.63, 0.160, 0.118, 0.012),
                   (0.80, 0.172, 0.112, 0.0), (0.93, 0.190, 0.090, -0.012), (1.0, 0.064, 0.062, 0.0)]
        if g == 'bikini':                               # club dancers: fuller figure, very skimpy but always covered
            tor = [(0.0, 0.112, 0.098, -0.012), (0.14, 0.192, 0.125, -0.022), (0.42, 0.118, 0.090, 0.0), (0.63, 0.138, 0.110, 0.020),
                   (0.80, 0.148, 0.098, 0.005), (0.93, 0.165, 0.078, -0.01), (1.0, 0.058, 0.056, 0.0)]
            for sg in (1, -1):
                bc = C + np.array((0.075, sg * 0.058, -0.022))
                lf.add([bc + np.array((-0.05, 0, 0)), bc + np.array((0.05, 0, 0))], [(0, 0.050, 0.055), (0.5, 0.068, 0.070), (1, 0.030, 0.035)], 'body', fwd=(0, 0, 1), e=2.0)
                lf.add([bc + np.array((-0.046, 0, 0)), bc + np.array((0.056, 0, 0))], [(0, 0.054, 0.059), (0.5, 0.072, 0.074), (1, 0.034, 0.038)], 'bik', fwd=(0, 0, 1), e=2.0)   # cups cover the bust
                gc = P + np.array((-0.075, sg * 0.068, -0.035))
                lf.add([gc + np.array((0.05, 0, 0)), gc + np.array((-0.06, 0, 0))], [(0, 0.060, 0.065), (0.5, 0.082, 0.090), (1, 0.035, 0.040)], 'body', fwd=(0, 0, 1), e=2.0)
                lf.add([gc + np.array((0.054, 0, 0)), gc + np.array((-0.066, 0, 0))], [(0, 0.064, 0.069), (0.5, 0.086, 0.094), (1, 0.039, 0.044)], 'bik', fwd=(0, 0, 1), e=2.0)   # the bottom covers the seat
            lf.add([C + np.array((0.0, 0, 0.004)), C + np.array((0.0, 0, 0.022))], [(0, 0.141, 0.113, 0.02), (1, 0.140, 0.112, 0.02)], 'bik', e=2.2)   # strap round the back
            lf.add([crotch + np.array((0, 0, -0.005)), P + np.array((0, 0, 0.005))], [(0, 0.075, 0.07, -0.005), (0.5, 0.170, 0.115, -0.018), (1, 0.196, 0.130, -0.02)], 'bik', e=2.2)   # bottom
        if g not in ('none', 'tshirt', 'bikini'):        # under a jacket the body stays well inside it
            tor = [(s_, a * 0.90, b * 0.88, c) for s_, a, b, c in tor[:-1]] + [tor[-1]]
        lf.add(sp, tor, 'body', e=2.3, cap1=False)
        # ---- upper garment: straight drape from the chest to the hem, sloping shoulders, collar
        if g not in ('none', 'bikini'):
            hem = {'jacket': -0.04, 'suit': -0.07, 'hoodie': -0.02, 'tshirt': 0.03, 'uniform': 0.03}[g]
            top0 = P + np.array((0.0, 0, hem))
            spg = [top0, W, C, N0 + np.array((0, 0, 0.005))]
            k = 1.0 if g in ('jacket', 'suit', 'hoodie') else 0.97
            fw = 0.92 if f else 1.0
            gs = [(0.0, 0.180 * fw * k, 0.124 * k, -0.005), (0.30, 0.176 * fw * k, 0.122 * k, 0.005), (0.62, 0.180 * fw * k, 0.130 * k, 0.015 + (0.012 if f else 0)),
                  (0.80, 0.192 * fw * k, 0.122 * k, 0.005), (0.88, 0.212 * fw * k, 0.108 * k, -0.008), (0.95, 0.170 * fw, 0.085, -0.01), (1.0, 0.075, 0.068, -0.005)]
            lf.add(spg, gs, 'top', e=2.6, cap0=False, cap1=False)
            if g in ('jacket', 'suit', 'uniform'):                     # collar standing round the neck
                lf.add([N0 + np.array((-0.005, 0, -0.01)), N0 + np.array((0.005, 0, 0.05))], [(0, 0.074, 0.072), (1, 0.068, 0.066)], 'top', e=2.0, cap0=False, cap1=False)
            if g == 'hoodie':                                         # hood lying in folds behind the neck
                lf.add([N0 + np.array((-0.06, 0, -0.03)), N0 + np.array((-0.085, 0, 0.07))], [(0, 0.11, 0.05), (0.6, 0.10, 0.055), (1, 0.06, 0.03)], 'top', e=2.2)
        # ---- arms and sleeves
        for (sh, el, wr, hd) in H.arms:
            sg = 1 if sh[1] > 0 else -1
            out = np.array((0, sg, 0.0))
            arm = [(0.0, 0.050, 0.054, 0.0), (0.25, 0.046, 0.050), (0.50, 0.037, 0.040), (0.62, 0.041, 0.038), (0.82, 0.034, 0.030), (1.0, 0.029, 0.021)]
            if f: arm = [(s, a * 0.88, b * 0.88, *r) for s, a, b, *r in arm]
            pts = [sh, el, wr]
            if g in ('none', 'bikini'):
                lf.add(pts, arm, 'skin', fwd=(1, 0, 0), e=2.0)
            elif g == 'tshirt':                                # bare from inside the short sleeve down
                lf.add([sh + (el - sh) * 0.30, el, wr], [(0.0, 0.046, 0.049), (0.4, 0.037, 0.040), (0.52, 0.041, 0.038), (0.78, 0.034, 0.030), (1.0, 0.029, 0.021)], 'skin', fwd=(1, 0, 0), e=2.0)
            else:                                              # long sleeves: only the wrist shows
                lf.add([el + (wr - el) * 0.7, wr], [(0, 0.033, 0.028), (1, 0.029, 0.021)], 'skin', fwd=(1, 0, 0), e=2.0)
            if g not in ('none', 'bikini'):
                if g == 'tshirt':
                    mid = sh + (el - sh) * 0.48
                    lf.add([sh + (el - sh) * 0.06 + np.array((0, 0, -0.012)), mid], [(0, 0.060, 0.060), (1, 0.056, 0.056)], 'top', e=2.0, cap0=False, cap1=False)
                else:
                    sl = [(0.0, 0.062, 0.064), (0.45, 0.056, 0.058), (0.55, 0.054, 0.054), (1.0, 0.044, 0.040)]
                    if f: sl = [(s, a * 0.9, b * 0.9) for s, a, b in sl]
                    end = wr - (wr - el) / np.linalg.norm(wr - el) * 0.012
                    lf.add([sh + (el - sh) * 0.06 + np.array((0, 0, -0.012)), el, end], sl, 'top', e=2.2, cap0=False, cap1=False)
            # hand: flat, fingers together
            d = (hd - wr) / max(np.linalg.norm(hd - wr), 1e-9)
            lf.add([wr - d * 0.01, hd + d * 0.06], [(0, 0.030, 0.016), (0.5, 0.034, 0.015), (1, 0.026, 0.012)], 'skin', fwd=(0, -sg, 0), e=2.2)
        # ---- legs: trousers (straight) or bare legs under a skirt; shoes
        for (hip, knee, ankle, heel, toe) in H.legs:
            if self.skirt or g == 'bikini':
                lf.add([hip, knee, ankle], [(0.0, 0.090 if g == 'bikini' else 0.085, 0.090 if g == 'bikini' else 0.085), (0.45, 0.058, 0.056), (0.58, 0.056, 0.062, -0.01), (0.8, 0.044, 0.046), (1.0, 0.034, 0.036)], 'skin', e=2.0)
            else:
                lf.add([hip + np.array((0, 0, 0.04)), knee, ankle + (knee - ankle) * 0.06],
                       [(0.0, 0.098, 0.098), (0.48, 0.080, 0.082), (1.0, 0.072, 0.074)], 'legs', e=2.1, cap1=False)
                lf.add([ankle + (knee - ankle) * 0.25, ankle], [(0, 0.045, 0.048), (1, 0.034, 0.036)], 'skin', e=2.0)
            fdir = toe - heel; fdir[2] = 0
            fl = np.linalg.norm(fdir); fdir = fdir / max(fl, 1e-9)
            h0 = heel + np.array((0, 0, 0.045)) - fdir * 0.03; t0 = toe + np.array((0, 0, 0.035)) + fdir * 0.02
            lf.add([h0, t0], [(0.0, 0.042, 0.048), (0.35, 0.047, 0.044), (0.75, 0.048, 0.036), (1.0, 0.040, 0.026)], 'shoes', fwd=(0, 0, 1), e=2.6)
        if g == 'bikini':
            pass
        elif self.skirt:
            knees = (H.legs[0][1] + H.legs[1][1]) / 2
            lf.add([P + np.array((0, 0, 0.06)), knees + np.array((0, 0, 0.06))], [(0, 0.17, 0.12), (1, 0.215, 0.165)], 'legs', e=2.2, cap1=False)
        else:
            lf.add([P + np.array((0, 0, -0.10)), P + np.array((0, 0, 0.13))], [(0, 0.150, 0.110, -0.01), (0.6, 0.170, 0.117, -0.01), (1, 0.160, 0.110, 0.0)], 'legs', e=2.4)   # seat, up to the waistband
        # ---- neck and head (head: profiles of a real head, a little longer front-to-back than wide)
        lf.add([N0, N1 + (N1 - N0) * 0.4], [(0, 0.058, 0.062, 0.0), (1, 0.052, 0.056, 0.005)], 'skin', e=2.0)
        hb = HD + np.array((0.0, 0, -0.118)); ht = HD + np.array((-0.005, 0, 0.118))
        head = [(0.0, 0.045, 0.050, 0.010), (0.12, 0.058, 0.070, 0.030), (0.28, 0.068, 0.088, 0.022), (0.45, 0.075, 0.098, 0.012),
                (0.62, 0.078, 0.102, 0.004), (0.80, 0.072, 0.094, -0.008), (0.93, 0.052, 0.070, -0.012), (1.0, 0.012, 0.015, -0.012)]
        if f: head = [(s, a * 0.95, b * 0.95, c) for s, a, b, c in head]
        lf.add([hb, ht], head, 'face', fwd=(1, 0, 0), e=2.1, cap0=True, cap1=True)
        lf.add([HD + np.array((0.090, 0, 0.005)), HD + np.array((0.118, 0, -0.030))], [(0, 0.010, 0.010), (1, 0.014, 0.012)], 'face', fwd=(0, 0, 1), e=2.0)  # nose
        for sg in (1, -1):
            lf.add([HD + np.array((-0.005, sg * 0.072, 0.015)), HD + np.array((-0.005, sg * 0.080, -0.025))], [(0, 0.008, 0.016), (1, 0.008, 0.014)], 'face', fwd=(1, 0, 0), e=2.0)
        # ---- hair (a shell over the top and back of the head)
        if self.cap:
            lf.add([HD + np.array((-0.005, 0, 0.035)), HD + np.array((-0.005, 0, 0.135))], [(0, 0.084, 0.106), (0.7, 0.07, 0.09), (1, 0.02, 0.02)], 'hair', e=2.0)
            lf.add([HD + np.array((0.06, 0, 0.040)), HD + np.array((0.16, 0, 0.035))], [(0, 0.075, 0.005), (1, 0.065, 0.004)], 'hair', fwd=(0, 0, 1), e=2.0)   # brim
        else:
            back = 0.11 if (self.longhair and f) else (0.05 if self.longhair else 0.0)
            lf.add([HD + np.array((-0.03, 0, -0.03 - back)), HD + np.array((-0.012, 0, 0.128))],
                   [(0.0, 0.074 + 0.01 * (back > 0), 0.070, -0.035), (0.35, 0.084, 0.098, -0.005), (0.7, 0.078, 0.098, 0.0), (0.9, 0.060, 0.078, -0.002), (1.0, 0.015, 0.02, 0.0)],
                   'hair', e=2.1)
        # ---- weapons
        if H.gun and H.weapon in (None, 'pistol'):
            lf.add([H.gun_a, H.gun_b], [(0, 0.016, 0.022), (1, 0.014, 0.018)], 'gun', fwd=(0, 0, 1), e=3.0)
            lf.add([H.gun_a, H.gun_a + np.array((0, 0, -0.08))], [(0, 0.014, 0.018), (1, 0.013, 0.016)], 'gun', fwd=(1, 0, 0), e=3.0)
        elif H.weapon:
            P0 = np.array((0, 0, H.hz))
            def box(c, b):
                c = np.array(c) + P0; b = np.array(b)
                lf.add([c - np.array((b[0], 0, 0)), c + np.array((b[0], 0, 0))], [(0, b[1], b[2]), (1, b[1], b[2])], 'gun', fwd=(0, 0, 1), e=6.0)
            def rod(a, b_, r):
                lf.add([np.array(a) + P0, np.array(b_) + P0], [(0, r, r), (1, r, r)], 'gun', fwd=(0, 0, 1), e=2.0)
            w = H.weapon
            if w == 'smg':
                box((0.40, -0.05, 0.45), (0.12, 0.022, 0.034)); box((0.37, -0.05, 0.38), (0.018, 0.014, 0.05)); rod((0.52, -0.05, 0.455), (0.62, -0.05, 0.455), 0.013)
            elif w == 'rifle':
                box((0.07, -0.11, 0.505), (0.075, 0.022, 0.042)); box((0.30, -0.09, 0.53), (0.17, 0.024, 0.034)); rod((0.46, -0.08, 0.535), (1.00, -0.07, 0.54), 0.013)
                rod((0.20, -0.09, 0.585), (0.40, -0.088, 0.585), 0.021)
            elif w == 'shotgun':
                box((0.07, -0.11, 0.50), (0.075, 0.024, 0.044)); box((0.27, -0.09, 0.515), (0.11, 0.025, 0.036)); rod((0.37, -0.08, 0.53), (0.84, -0.065, 0.535), 0.020)
            else:
                rod((-0.46, -0.17, 0.565), (0.60, -0.17, 0.565), 0.058); rod((0.56, -0.17, 0.565), (0.67, -0.17, 0.565), 0.070)
        Tn = np.array(T, np.float64)
        # ---- lying on the ground / tumbling through the air: the inverse of Human._local
        if H.tumble is not None:
            c_, s_ = np.cos(H.tumble), np.sin(H.tumble)
            qx, qz = Tn[..., 0], Tn[..., 2] - 0.95
            x = qx * c_ + qz * s_; zz = -qx * s_ + qz * c_
            Tn[..., 0] = x; Tn[..., 2] = zz + 1.0
        elif H.down:
            qx, qz = Tn[..., 0].copy(), Tn[..., 2].copy()
            Tn[..., 2] = qx + 0.115; Tn[..., 0] = qz - 0.90
        T = list(Tn)
        self.tris = np.array(T, np.float32)
        self.tags = np.array(G)
        nrm_ = np.cross(self.tris[:, 1] - self.tris[:, 0], self.tris[:, 2] - self.tris[:, 0])
        self.fn = nrm_ / np.maximum(np.linalg.norm(nrm_, axis=1, keepdims=True), 1e-9)
        # smooth vertex normals per tag
        keys = np.round(self.tris.reshape(-1, 3), 4)
        tagrep = np.repeat(self.tags, 3)
        acc = {}
        for i, (kv, tg) in enumerate(zip(map(tuple, keys), tagrep)):
            acc.setdefault((kv, tg), []).append(i)
        vn = np.zeros((len(keys), 3), np.float32)
        fn3 = np.repeat(self.fn, 3, axis=0)
        for lst in acc.values():
            a = fn3[lst].sum(0); a /= max(np.linalg.norm(a), 1e-9)
            for i in lst: vn[i] = a if np.dot(a, fn3[i]) > 0.5 else fn3[i]
        self.vn = vn.reshape(-1, 3, 3)

    def shade(self, p, n, view, tag, ao):
        o = self.o
        N = len(p)
        alb = np.zeros((N, 3), f32); mat = np.full(N, 10, np.int32)
        skin = np.isin(tag, ('skin', 'face', 'body'))
        alb[skin] = o['skin']; mat[skin] = 13
        top = tag == 'top'; alb[top] = o['top']; mat[top] = 12 if self.name == 'player' else 10
        lg = tag == 'legs'; alb[lg] = o['legs']; mat[lg] = 11
        sh = tag == 'shoes'; alb[sh] = o['shoes']; mat[sh] = 12
        bk = tag == 'bik'; alb[bk] = o['top']; mat[bk] = 10
        gn = tag == 'gun'; alb[gn] = (0.20, 0.25, 0.13) if self.H.weapon == 'rocket' else (0.07, 0.07, 0.075); mat[gn] = 3
        hr = tag == 'hair'; alb[hr] = o['top'] if self.cap else o['hair']; mat[hr] = 10 if self.cap else 14
        x, y, z = p[:, 0], p[:, 1], p[:, 2]
        J = self.H.J; hz = self.H.hz; HD = J['head']
        g = GARMENT.get(self.name, 'jacket')
        if g == 'tshirt': alb[tag == 'body'] = o['top']; mat[tag == 'body'] = 10
        elif g != 'none' and not self.bikini: alb[tag == 'body'] = o['shirt']; mat[tag == 'body'] = 10          # the shirt under the jacket
        # open jacket shows the shirt; tie; hoodie strings; uniform belt; soles
        front = top & (n[:, 0] > 0.55) & (np.abs(y) < 0.05) & (z > hz + 0.10) & (z < hz + 0.50)
        if g in ('jacket', 'suit'): alb[front] = o['shirt']
        if g == 'suit': alb[front & (np.abs(y) < 0.013)] = (0.30, 0.05, 0.07)
        if g == 'uniform': alb[(top | lg) & (np.abs(z - (hz + 0.05)) < 0.025)] = (0.04, 0.04, 0.045)
        alb[sh & (z < 0.03)] = (0.88, 0.87, 0.84) if self.name in SNEAKERS else (0.05, 0.04, 0.04)
        # face: eyes, brows, mouth (soft, they are a pixel or two in the game)
        fc = (tag == 'face') & (x > HD[0] + 0.07)
        alb[fc & (np.abs(np.abs(y) - 0.032) < 0.014) & (np.abs(z - (HD[2] + 0.012)) < 0.009)] *= 0.45
        alb[fc & (np.abs(np.abs(y) - 0.033) < 0.020) & (np.abs(z - (HD[2] + 0.030)) < 0.006)] = o['hair'] * 0.9
        alb[fc & (np.abs(y) < 0.022) & (np.abs(z - (HD[2] - 0.056)) < 0.006)] *= np.array((0.8, 0.6, 0.58), f32)
        if self._pr: return alb, mat
        return np.clip(alb, 0, 1)

    def render_mesh(self, yaw, elev, s, w_sq, rows_up, rows_down, shadow=True):
        if not self._built: self.build(); self._built = True
        return self.render_pr(yaw, elev, s, w_sq, rows_up, rows_down, shadow)
MeshHuman._pr = False
