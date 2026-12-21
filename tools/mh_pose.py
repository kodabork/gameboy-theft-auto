# MakeHuman body posed by the game skeleton (sprites_people.Human), by linear blend skinning with
# MakeHuman's own skeleton and weights. The game skeleton only gives directions (limbs, spine, head);
# the MakeHuman body keeps its own proportions and bone lengths.
# Test: python3 tools/mh_pose.py out.png
import sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mh_body
from mh_body import V0, F0, SK, WT, REG, body
from humanmesh import MeshHuman
from sprites_people import Human

def to_game(V):
    """MakeHuman (x left, y up, z forward, decimetres) -> game (x forward, y left, z up, metres)"""
    return np.stack([V[:, 2], V[:, 0], V[:, 1]], 1) * 0.1

BONES = SK['bones']
ORDER = []                                       # parents before children
def _visit(b):
    if b in ORDER: return
    p = BONES[b]['parent']
    if p: _visit(p)
    ORDER.append(b)
for _b in BONES: _visit(_b)
BIDX = {b: i for i, b in enumerate(ORDER)}

# skin weights as a dense (vertices x bones) sparse list, normalised per vertex
_vi, _bi, _w = [], [], []
for _b, lst in WT.items():
    if _b not in BIDX: continue
    for i, w in lst: _vi.append(i); _bi.append(BIDX[_b]); _w.append(w)
_vi, _bi, _w = np.array(_vi), np.array(_bi), np.array(_w, float)
_tot = np.zeros(len(V0)); np.add.at(_tot, _vi, _w)
_w = _w / np.maximum(_tot[_vi], 1e-9)

def joints(P):
    return {k: P[v].mean(0) for k, v in SK['joints'].items()}

def rot_align(a, b):
    """smallest rotation taking direction a to direction b"""
    a = a / np.linalg.norm(a); b = b / np.linalg.norm(b)
    v = np.cross(a, b); c = float(a @ b)
    if c < -0.999999:
        ax = np.cross(a, (1, 0, 0) if abs(a[0]) < 0.9 else (0, 1, 0)); ax /= np.linalg.norm(ax)
        return 2 * np.outer(ax, ax) - np.eye(3)
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + K + K @ K / (1 + c)

def frame_rot(up0, side0, up1, side1):
    """rotation taking the frame (up0, side0) to (up1, side1)"""
    def fr(u, s):
        u = u / np.linalg.norm(u); s = s - (s @ u) * u; s /= np.linalg.norm(s)
        return np.stack([u, s, np.cross(u, s)], 1)
    return fr(up1, side1) @ fr(up0, side0).T

def slerp_rot(R0, R1, t):
    R = R0.T @ R1
    ang = np.arccos(np.clip((np.trace(R) - 1) / 2, -1, 1))
    if ang < 1e-6: return R0.copy()
    ax = np.array((R[2, 1] - R[1, 2], R[0, 2] - R[2, 0], R[1, 0] - R[0, 1])) / (2 * np.sin(ang))
    K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
    a = ang * t
    return R0 @ (np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K)

CURL = -float(os.environ.get('MH_CURL', '1.0'))          # fingers curl toward the palm

def axis_rot(ax, a):
    K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
    return np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K

# The topology stays fixed across actors and poses.
_FAN = np.array([(f[0], f[k], f[k+1]) for f in F0 for k in range(1,len(f)-1)])
def vertex_normals(P):
    acc = np.zeros_like(P)
    a,b,c = P[_FAN].transpose(1,0,2)
    np.add.at(acc, _FAN.reshape(-1), np.repeat(np.cross(b-a,c-a),3,0))
    return acc / np.maximum(np.linalg.norm(acc, axis=1, keepdims=True), 1e-12)

def pose(P, H, H0):
    """skin the rest body P (game axes, metres) into the pose of game skeleton H. Returns posed vertices."""
    Jr = joints(P)
    hd = lambda b: Jr[BONES[b]['head']]
    tl = lambda b: Jr[BONES[b]['tail']]
    J = H.J
    (hipL, kneeL, ankL, heelL, toeL), (hipR, kneeR, ankR, heelR, toeR) = H.legs
    (shL, elL, wrL, hnL), (shR, elR, wrR, hnR) = H.arms
    if shL[1] < shR[1]: (shL, elL, wrL, hnL), (shR, elR, wrR, hnR) = (shR, elR, wrR, hnR), (shL, elL, wrL, hnL)
    if hipL[1] < hipR[1]: (hipL, kneeL, ankL, heelL, toeL), (hipR, kneeR, ankR, heelR, toeR) = (hipR, kneeR, ankR, heelR, toeR), (hipL, kneeL, ankL, heelL, toeL)
    R = {}
    # pelvis: up from the pelvis to the waist, side along the hips; chest: up to the neck, side along the shoulders
    # the torso and head turn by how far the game skeleton has turned from its own standing pose, so the
    # MakeHuman body keeps its natural posture (an absolute fit bent the spine and pushed the belly out)
    J0 = H0.J
    (h0L, *_), (h0R, *_) = H0.legs
    (s0L, *_), (s0R, *_) = H0.arms
    if s0L[1] < s0R[1]: s0L, s0R = s0R, s0L
    if h0L[1] < h0R[1]: h0L, h0R = h0R, h0L
    Rp = frame_rot(J0['waist'] - J0['pelvis'], h0L - h0R, J['waist'] - J['pelvis'], hipL - hipR)
    Rc = frame_rot(J0['neck0'] - J0['chest'], s0L - s0R, J['neck0'] - J['chest'], shL - shR)
    spine = ['spine05', 'spine04', 'spine03', 'spine02', 'spine01']
    for k, b in enumerate(spine): R[b] = slerp_rot(Rp, Rc, k / (len(spine) - 1))
    R['root'] = Rp
    for s in ('L', 'R'): R['pelvis.' + s] = Rp
    Rn = rot_align(Rc @ (J0['head'] - J0['neck0']), J['head'] - J['neck0']) @ Rc
    for b in ('neck01', 'neck02', 'neck03'): R[b] = slerp_rot(Rc, Rn, 0.5)
    R['head'] = Rn
    for s, sh, el, wr, hn, hip, kn, an, he, to in (('L', shL, elL, wrL, hnL, hipL, kneeL, ankL, heelL, toeL),
                                                  ('R', shR, elR, wrR, hnR, hipR, kneeR, ankR, heelR, toeR)):
        for b in ('clavicle.', 'shoulder01.', 'breast.'): R[b + s] = Rc
        up = rot_align(Rc @ (hd('lowerarm01.' + s) - hd('upperarm01.' + s)), el - sh) @ Rc
        R['upperarm01.' + s] = R['upperarm02.' + s] = up
        lo = rot_align(up @ (hd('wrist.' + s) - hd('lowerarm01.' + s)), wr - el) @ up
        R['lowerarm01.' + s] = slerp_rot(up, lo, 0.6); R['lowerarm02.' + s] = lo
        ul = rot_align(Rp @ (hd('lowerleg01.' + s) - hd('upperleg01.' + s)), kn - hip) @ Rp
        R['upperleg01.' + s] = R['upperleg02.' + s] = ul
        ll = rot_align(ul @ (hd('foot.' + s) - hd('lowerleg01.' + s)), an - kn) @ ul
        R['lowerleg01.' + s] = R['lowerleg02.' + s] = ll
        ftr = hd('toe3-1.' + s) - hd('foot.' + s); ftr[1] = 0
        ftg = to - an; ftg[1] = 0
        R['foot.' + s] = rot_align(ll @ ftr, ftg) @ ll if np.linalg.norm(ftg) > 1e-6 else ll
        # relaxed hands: fingers curl toward the palm about the knuckle line, more at each joint
        kn_ax = hd('finger2-1.' + s) - hd('finger5-1.' + s); kn_ax /= np.linalg.norm(kn_ax)
        palm = hd('finger3-1.' + s) - hd('wrist.' + s)
        sgn = 1.0 if s == 'L' else -1.0
        for n in (2, 3, 4, 5):
            for k, ang in ((1, 0.55), (2, 1.25), (3, 1.85)):
                R['finger%d-%d.%s' % (n, k, s)] = lo @ axis_rot(kn_ax, sgn * CURL * ang)
        for k, ang in ((1, 0.15), (2, 0.35), (3, 0.6)):
            R['finger1-%d.%s' % (k, s)] = lo @ axis_rot(palm / np.linalg.norm(palm), -sgn * CURL * ang * 0.6)
    # forward kinematics: each bone head follows its parent's rotation from the parent's head
    Rb = np.zeros((len(ORDER), 3, 3)); Hp = np.zeros((len(ORDER), 3)); Hr = np.zeros((len(ORDER), 3))
    for i, b in enumerate(ORDER):
        p = BONES[b]['parent']
        Hr[i] = hd(b)
        if b in R: Rb[i] = R[b]
        else: Rb[i] = Rb[BIDX[p]] if p else np.eye(3)
        if p is None: Hp[i] = Hr[i]
        else:
            pi = BIDX[p]
            Hp[i] = Hp[pi] + Rb[pi] @ (Hr[i] - Hr[pi])
    # linear blend skinning
    Q = np.zeros_like(P)
    d = P[_vi] - Hr[_bi]
    np.add.at(Q, _vi, _w[:, None] * (np.einsum('nij,nj->ni', Rb[_bi], d) + Hp[_bi]))
    # stand on the game skeleton's ground: lowest foot point at the game's lowest foot point
    gmin = min(heelL[2], toeL[2], heelR[2], toeR[2]) - 0.02
    feet = np.isin(REG, ['shoes'])
    Q_dz = [gmin - Q[feet, 2].min()]
    Q[:, 2] += Q_dz[0]
    # centre the pelvis over the game pelvis (horizontal only)
    sh = np.array((J['pelvis'][0] - Hp[BIDX['spine05']][0], J['pelvis'][1] - Hp[BIDX['spine05']][1]))
    Q[:, :2] += sh
    hb = BIDX['head']
    return Q, (Rb[hb], Hr[hb], Hp[hb] + np.array((sh[0], sh[1], 0.0)) + np.array((0, 0, Q_dz[0])))

def hair_mask(P, top, style='short'):
    """scalp vertices (rest pose, game axes): the crown, the sides above the ears and the back down to
    the nape; the front hairline sits a little above the brow"""
    head = (P[:, 2] > top - 0.26) & (REG == 'skin')
    hx = P[head, 0]; fx = hx.max()                    # the face's front
    cy = 0.0
    z, x, y = P[:, 2], P[:, 0], np.abs(P[:, 1] - cy)
    crown = z > top - 0.075
    front = x < fx - 0.035                            # hairline back from the forehead
    sides = (z > top - 0.135) & (x < fx - 0.075)       # above and behind the ears
    back = (z > top - (0.215 if style != 'long' else 0.30)) & (x < fx - 0.12)
    return head & ((crown & front) | sides | back)

class MHPosed(MeshHuman):
    """a MakeHuman body in a game pose"""
    def __init__(self, outfit, targets, phase=0.0, mode='idle', sleeves='long', height=1.76, hairstyle='short', **kw):
        MeshHuman.__init__(self, outfit, phase, mode=mode, **kw)
        self.targets = targets; self.sleeves = sleeves; self.height = height; self.hairstyle = hairstyle
        self.key = repr(('mhp', outfit, targets, round(float(phase), 6), mode, sleeves, height, hairstyle, sorted(kw.items())))
    def build(self):
        P = to_game(body(self.targets))
        P[:, 2] -= P[:, 2].min()
        P *= self.height / P[:, 2].max()
        if self.name == 'player':
            # Make room for the ribcage above the hips. At handheld resolution
            # the head and hands otherwise lose their contours in motion.
            z = P[:, 2]
            head = np.clip((z-1.50)/.09, 0, 1)
            P[:, 0] *= 1 + .09*head
            P[:, 1] *= np.interp(z, [.1,.92,1.30,1.50,1.6], [1.03,1.03,1.09,1.08,1.13])
            P[:, 2] = np.interp(z, [0,.94,1.48,1.78], [0,.89,1.455,1.78])
        elif getattr(self, 'street', False):
            h = P[:,2]/self.height
            P[:,1] *= np.interp(h,[0,.5,.8,.91,1],[1.02,1.02,1.065,1.11,1.11])
            P[:,2] = self.height*np.interp(h,[0,.53,.83,1],[0,.508,.817,1])
        # clothes and hair stand off the skin (in the rest pose, along the normals) so hems, cuffs and
        # collars show as real edges; shoes get a thick sole
        N = vertex_normals(P)
        th = np.zeros(len(P))
        thick = {'top': 0.016 if self.sleeves == 'long' else 0.010, 'sleeve': 0.014,
                 'legs': 0.010, 'shoes': 0.014}
        for r, t in thick.items(): th[REG == r] = t
        top = P[:, 2].max()
        hairv = hair_mask(P, top, self.hairstyle)
        th[hairv] = 0.008 + 0.014 * np.clip((P[hairv, 2] - (top - 0.20)) / 0.20, 0, 1)
        tags_v = REG.copy()
        Jr = joints(P)
        for sd in ('L', 'R'):                             # short sleeves end a third of the way to the elbow
            a = Jr[BONES['upperarm01.' + sd]['head']]; b = Jr[BONES['lowerarm01.' + sd]['head']]
            arm = REG == 'sleeve'
            t = ((P - a) @ (b - a)) / ((b - a) @ (b - a))
            side = np.sign(P[:, 1]) == (1 if sd == 'L' else -1)
            if self.sleeves == 'short':
                cut = arm & side & (t > 0.36)
                tags_v[cut] = 'skin'; th[cut] = 0.0
                tags_v[arm & side & (t <= 0.36)] = 'top'; th[arm & side & (t <= 0.36)] = 0.012
        if self.skirt:                                    # a flared skirt to mid-thigh, bare legs below
            lg = REG == 'legs'
            hem = 0.50 * self.height / 1.76
            sk = lg & (P[:, 2] > hem)
            th[sk] = 0.016 + 0.05 * np.clip((P[sk, 2] - (hem + 0.30)) / -0.30, 0, 1) * 0 + 0.04 * np.clip(((hem + 0.32) - P[sk, 2]) / 0.32, 0, 1)
            bare = lg & ~sk
            th[bare] = 0.0; tags_v[bare] = 'skin'
        self.vtags = tags_v
        if self.name == "player":
            # Room in the jacket and straight-cut trousers below the knee.
            z = P[:, 2]
            th[REG == "top"] += np.interp(z[REG == "top"], [.85,.98,1.2,1.45], [.013,.022,.006,.012])
            th[REG == "sleeve"] += 0.009
            lg = REG == "legs"
            th[lg] += np.interp(z[lg], [.12,.34,.51,.70,.95], [.024,.015,.009,.012,.01])
        elif getattr(self, 'street', False):
            th[REG == 'top'] += .010 if self.sleeves == 'long' else .005
            if self.sleeves == 'long': th[REG == 'sleeve'] += .008
            if not self.skirt:
                lg = REG == 'legs'
                th[lg] += np.interp(P[lg,2],[.12,.48,.75],[.022,.009,.006])
        P2 = P + N * th[:, None]
        sole = REG == 'shoes'
        P2[sole, 2] = np.maximum(P2[sole, 2], 0.0) - 0.012 * (P[sole, 2] < 0.03)
        H0 = Human(self.name, 0.0, mode='idle')
        Q, (Rh, Hr_h, Hp_h) = pose(P2, self.H, H0)
        self.Q = Q
        T, G, vid = [], [], []
        for f in F0:
            rs = [self.vtags[i] for i in f]
            r = max(set(rs), key=rs.count)
            if r == 'sleeve': r = 'top' if self.sleeves == 'long' else 'skin'
            if r == 'skin':
                zc = np.mean([P[i, 2] for i in f])
                r = 'face' if zc > self.height * 0.79 else 'skin'
            for k in range(1, len(f) - 1):
                T.append((Q[f[0]], Q[f[k]], Q[f[k + 1]])); G.append(r); vid.append((f[0], f[k], f[k + 1]))
        if self.hairstyle in ('long', 'bob'):            # hair falling behind the head (rest pose, carried by the head bone)
            from humanmesh import Loft
            T2, G2 = [], []
            lf = Loft(T2, G2)
            hd_ = P[P[:, 2] > top - 0.25]
            HD = np.array((hd_[:, 0].mean() - 0.005, 0.0, top - 0.125))
            back = 0.20 if self.hairstyle == 'long' else 0.07
            wid = 1.0 if self.hairstyle == 'long' else 1.04
            lf.add([HD + np.array((-0.04, 0, -0.03 - back)), HD + np.array((-0.012, 0, 0.130))],
                   [(0.0, 0.070 * wid, 0.055, -0.050), (0.3, 0.084 * wid, 0.080, -0.025), (0.62, 0.090, 0.104, -0.002), (0.85, 0.074, 0.094, 0.0), (1.0, 0.018, 0.022, 0.0)],
                   'hair', e=2.2)
            fx = hd_[:, 0].max()                            # the face stays clear: hair below the hairline sits behind the cheeks
            def clip(v):
                v = np.array(v, float)
                d = top - v[2]
                lim = fx - (0.035 if d < 0.075 else 0.085 if d < 0.13 else 0.14)   # hairline, temples, behind the ears
                if v[0] > lim: v[0] = lim
                return v
            for tri in T2:
                T.append(tuple(Rh @ (clip(v) - Hr_h) + Hp_h for v in tri)); G.append('hair')
        self.tris = np.array(T, np.float32); self.tags = np.array(G)
        # hair cap from the rest pose (top and back of the scalp)
        vid = np.array(vid)
        nb = len(vid)
        hair = hairv[vid].sum(1) >= 2
        self.tags[:nb][hair] = 'hair'
        if getattr(self, 'street', False): self.rest = P[vid].astype(np.float32)
        self.H.J['head'] = Q[P[:, 2] > top - 0.25].mean(0)
        nrm_ = np.cross(self.tris[:, 1] - self.tris[:, 0], self.tris[:, 2] - self.tris[:, 0])
        fn = nrm_ / np.maximum(np.linalg.norm(nrm_, axis=1, keepdims=True), 1e-9)
        acc = np.zeros((len(V0), 3)); np.add.at(acc, vid.reshape(-1), np.repeat(fn[:nb], 3, 0))
        acc /= np.maximum(np.linalg.norm(acc, axis=1, keepdims=True), 1e-9)
        self.vn = np.concatenate([acc[vid], np.repeat(fn[nb:, None], 3, 1)]).astype(np.float32); self.fn = fn

if __name__ == '__main__':
    from frame_render import render_frame
    from PIL import Image
    out = sys.argv[1]
    man = [('caucasian-male-young', 1.0)]
    poses = [('idle', 0.0), ('walk', 0.0), ('walk', np.pi / 2), ('walk', np.pi), ('run', 0.0), ('run', np.pi / 2), ('aim', 0.0)]
    big, small = [], []
    for mode, ph in poses:
        m = MHPosed('grey', man, ph, mode=mode)
        for scale, lst, w, up, dn, ss in ((0.006, big, 220, 330, 20, 2), (0.022, small, 100, 96, 8, 3)):
            rgb, a, sh, ox, oy, upx = render_frame(m, np.radians(-60 + 180), np.radians(17), scale, w, up, dn, ss=ss)
            im = np.zeros(rgb.shape, np.float32) + 0.45
            im[a] = rgb[a]; im[sh & ~a] = 0.3
            lst.append(Image.fromarray((np.clip(im, 0, 1) * 255).astype(np.uint8)))
        print(mode, ph, flush=True)
    W = sum(i.size[0] for i in big) + 10 * len(big); Hh = max(i.size[1] for i in big)
    sh_ = max(i.size[1] for i in small) * 4
    sheet = Image.new('RGB', (W, Hh + sh_ + 10), (115, 115, 115)); x = 0
    for b, s in zip(big, small):
        sheet.paste(b, (x, Hh - b.size[1]))
        s4 = s.resize((s.size[0] * 4, s.size[1] * 4), Image.NEAREST)
        sheet.paste(s4, (x, Hh + 10 + sh_ - s4.size[1]))
        x += b.size[0] + 10
    sheet.save(out)
