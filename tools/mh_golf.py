# Posing the MakeHuman (CC0) body for the golf swing by linear-blend skinning with its own skeleton and weights
# (the general street-pose version is tools/mh_pose.py). For golf the arms must hold the club, so:
# Bones turn to match the joint layout of a sprites_people Human (any pose it can make), and the arms
# reach the Human's hand targets with the MakeHuman body's own arm lengths (2-bone IK).
import sys, os, math
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mh_body
from mh_body import SK, WT, body

def conv(V):                                   # MakeHuman (x side, y up, z forward, dm) -> x forward, y side (left +), z up, m
    return np.stack([V[:, 2], V[:, 0], V[:, 1]], 1) * 0.1

def arc(a, b):
    """the shortest rotation turning unit vector a onto unit vector b"""
    v = np.cross(a, b); c = float(a @ b)
    if c < -0.9999:                            # opposite: half a turn about any perpendicular
        p = np.cross(a, (1.0, 0, 0)) if abs(a[0]) < 0.9 else np.cross(a, (0, 1.0, 0)); p /= np.linalg.norm(p)
        return 2 * np.outer(p, p) - np.eye(3)
    K = np.array(((0, -v[2], v[1]), (v[2], 0, -v[0]), (-v[1], v[0], 0)))
    return np.eye(3) + K + K @ K / (1 + c)

def unit(v): return v / np.linalg.norm(v)

class Rig:
    def __init__(self, targets):
        self.P = conv(body(targets))
        self.J = {n: self.P[np.array(idx)].mean(0) for n, idx in SK['joints'].items()}
        self.B = SK['bones']
        self.order, seen = [], set()
        def visit(b):
            if b in seen: return
            p = self.B[b]['parent']
            if p: visit(p)
            seen.add(b); self.order.append(b)
        for b in self.B: visit(b)
        self.h = {b: self.J[self.B[b]['head']] for b in self.B}
        self.t = {b: self.J[self.B[b]['tail']] for b in self.B}
        self.W = {b: (np.array([i for i, _ in WT[b]]), np.array([w for _, w in WT[b]])) for b in WT if b in self.B}
        # smooth vertex normals of the standing body (for clothes that stand off the skin)
        acc = np.zeros_like(self.P)
        for f in mh_body.F0:
            for k in range(1, len(f) - 1):
                a, b_, c = self.P[f[0]], self.P[f[k]], self.P[f[k + 1]]
                n = np.cross(b_ - a, c - a)
                for i in (f[0], f[k], f[k + 1]): acc[i] += n
        self.N = acc / np.maximum(np.linalg.norm(acc, axis=1, keepdims=True), 1e-9)
    def dressed(self, off):
        """the standing body with each clothing region pushed out by off[region] metres"""
        o = np.array([off.get(r, 0.0) for r in mh_body.REG])
        return self.P + self.N * o[:, None]
    def rest_dir(self, b): return unit(self.t[b] - self.h[b])
    def solve(self, dirs, root=None):
        """dirs: bone -> wanted direction (world); other bones keep their parent's turn. Returns rotations, posed heads"""
        R, H = {}, {}
        for b in self.order:
            p = self.B[b]['parent']
            Rp = R[p] if p else np.eye(3)
            hp = (Rp @ (self.h[b] - self.h[p]) + H[p]) if p else (self.h[b] if root is None else root)
            if b in dirs: R[b] = arc(self.rest_dir(b), unit(dirs[b]))
            elif b.startswith('finger') and not (p or '').startswith('finger'): R[b] = Rp * FIST   # fingers drawn in: a closed hand
            else: R[b] = Rp
            H[b] = hp
        return R, H
    def skin(self, R, H, P0=None):
        P0 = self.P if P0 is None else P0
        out = np.zeros_like(self.P); wsum = np.zeros(len(self.P))
        for b, (idx, w) in self.W.items():
            out[idx] += w[:, None] * ((P0[idx] - self.h[b]) @ R[b].T + H[b])
            wsum[idx] += w
        miss = wsum < 1e-6
        out[~miss] /= wsum[~miss, None]
        out[miss] = P0[miss]
        return out
    def tail(self, b, R, H): return R[b] @ (self.t[b] - self.h[b]) + H[b]

FIST = 0.42                                    # fingers shrunk toward the knuckles: reads as a fist at sprite size
CLOTH = {'top': 0.022, 'sleeve': 0.016, 'legs': 0.014, 'shoes': 0.010}   # jacket, sleeves, trousers, shoes off the skin (m)
SIDES = ('L', 'R')                             # Human arms[0] / legs[0] are on +y, the body's left

def pose_like(rig, hum, grip=None):
    """posed MakeHuman vertices for the Human `hum` (J, arms, legs). Returns (points, scale map for extra props)"""
    J = hum.J
    d = lambda a, b: unit(np.asarray(b, float) - np.asarray(a, float))
    dirs = {}
    for b in ('spine05', 'spine04'): dirs[b] = d(J['pelvis'], J['waist'])
    for b in ('spine03', 'spine02'): dirs[b] = d(J['waist'], J['chest'])
    dirs['spine01'] = d(J['chest'], J['neck0'])
    for b in ('neck01', 'neck02'): dirs[b] = d(J['neck0'], J['neck1'])
    for b in ('neck03', 'head'): dirs[b] = d(J['neck1'], J['head'])
    for s, leg in zip(SIDES, hum.legs):
        hip, knee, ankle, heel, toe = [np.asarray(x, float) for x in leg]
        for b in ('upperleg01', 'upperleg02'): dirs[b + '.' + s] = d(hip, knee)
        for b in ('lowerleg01', 'lowerleg02'): dirs[b + '.' + s] = d(knee, ankle)
        # the foot keeps its rest pitch, turned to point where the Human's toe points
        fr = rig.rest_dir('foot.' + s); ft = toe - ankle; ft[2] = 0; ft = unit(ft)
        fh = math.hypot(fr[0], fr[1]); dirs['foot.' + s] = np.array((ft[0] * fh, ft[1] * fh, fr[2]))
    # first pass without the arms: where do the shoulders end up?
    R, H = rig.solve(dirs)
    sh_h = [np.asarray(a[0], float) for a in hum.arms]
    sh_m = [H['upperarm01.' + s] for s in SIDES]
    Ch, Cm = (sh_h[0] + sh_h[1]) / 2, (sh_m[0] + sh_m[1]) / 2
    la = [np.linalg.norm(rig.t['upperarm02.' + s] - rig.h['upperarm01.' + s]) for s in SIDES]
    lf = [np.linalg.norm(rig.t['lowerarm02.' + s] - rig.h['lowerarm01.' + s]) for s in SIDES]
    hl = [np.linalg.norm(np.asarray(a[1]) - np.asarray(a[0])) + np.linalg.norm(np.asarray(a[2]) - np.asarray(a[1])) for a in hum.arms]
    k = (la[0] + lf[0]) / hl[0]                 # the Human's reach -> this body's reach
    M = lambda p: Cm + (np.asarray(p, float) - Ch) * k
    for i, (s, arm) in enumerate(zip(SIDES, hum.arms)):
        sh, el, wr, hd = [np.asarray(x, float) for x in arm]
        W = M(wr); S = sh_m[i]
        dv = W - S; L = float(np.linalg.norm(dv)); l1, l2 = la[i], lf[i]
        if L > l1 + l2 - 0.003: W = S + dv / L * (l1 + l2 - 0.003); dv = W - S; L = l1 + l2 - 0.003
        u = dv / L
        ca = np.clip((l1 * l1 + L * L - l2 * l2) / (2 * l1 * L), -1, 1)
        pole = el - sh; pole = pole - (pole @ u) * u            # bend the elbow the way the Human's elbow bends
        pole = unit(pole) if np.linalg.norm(pole) > 1e-6 else unit(np.cross(u, (0, 0, 1.0)))
        E = S + u * l1 * ca + pole * l1 * math.sqrt(1 - ca * ca)
        for b in ('upperarm01', 'upperarm02'): dirs[b + '.' + s] = unit(E - S)
        for b in ('lowerarm01', 'lowerarm02'): dirs[b + '.' + s] = unit(W - E)
        dirs['wrist.' + s] = unit(hd - wr)
    R, H = rig.solve(dirs)
    return rig.skin(R, H, rig.dressed(CLOTH)), M

class MHPosed(mh_body.MHBody):
    """an MHBody posed like the Human `hum`; M maps Human-frame points (a club, say) onto this body"""
    def __init__(self, outfit, targets, hum, sleeves='long'):
        mh_body.MHBody.__init__(self, outfit, targets, sleeves)
        self.hum = hum
        self.key = repr(('mhp', outfit, targets, sleeves, id(hum)))
    def points(self):
        rig = RIGS.get(repr(self.targets))
        if rig is None: rig = RIGS[repr(self.targets)] = Rig(self.targets)
        P, self.M = pose_like(rig, self.hum)
        self.z0 = P[:, 2].min()
        return P
RIGS = {}
