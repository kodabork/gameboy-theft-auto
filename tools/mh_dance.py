# The club's dancers (v3.20): recordings of real dancers (tools/dance_mocap.json, cut by mocap_dance.py) on MakeHuman bodies.
# Everything moves as recorded: weight over the standing leg, knees, hips against shoulders, arms, head. Skirt and hair are
# simulated as cloth, so they come after the body, swing out in a turn and settle again.
# Costumes (owner: swimsuits): plain sports two-pieces with straps and high-waisted bottoms: red, yellow, blue.
#   python3 tools/mh_dance.py out.png        contact sheet
import json
import os
import sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sprites_people
from sprites_people import OUTFITS
import mh_street
from mh_street import StreetMH, CAST
import mh_pose
from mh_pose import joints, BONES, axis_rot
from humanmesh import Loft

D = json.load(open(os.path.join(HERE, 'dance_mocap.json'))); JN = {n: i for i, n in enumerate(D['joints'])}
CLIPS = [dict(beats=c['beats'], yaw=np.array(c['yaw']), at=np.array(c['at']), X=np.array(c['frames'])) for c in D['clips']]
FPS = 126 / 60 * 12
WHO = ('dance_a', 'dance_b', 'dance_c')
for n, like, top, legs, shoes, hair in (('dance_a', 'woman_a', (.84, .16, .15), (.13, .08, .09), (.66, .05, .09), (.17, .09, .05)),
                                        ('dance_b', 'woman_b', (.95, .78, .22), (.84, .84, .88), (.80, .80, .84), (.07, .05, .05)),
                                        ('dance_c', 'marta', (.08, .34, .72), (.08, .34, .72), (.80, .62, .25), (.10, .06, .05))):
    OUTFITS[n] = dict(OUTFITS[like], top=top, legs=legs, shoes=shoes, hair=hair, skirt=False)
OUTFITS['dance_b']['skin'] = (.50, .31, .21)
W8 = 'universal-female-young-averagemuscle-maxweight'      # between athletic and soft (owner: plus-size was too much belly)
TONE = 'universal-female-young-minmuscle-averageweight'      # taken off: muscle instead
CAST['dance_a'] = (CAST['woman_a'][0] + [(W8, .55), (TONE, -1.0)], 'short', 'bob', 1.68)
CAST['dance_b'] = ([('african-female-young', 1.0), (W8, .55), (TONE, -1.0)], 'short', 'short', 1.70)
CAST['dance_c'] = (CAST['marta'][0] + [(W8, .55), (TONE, -1.0)], 'short', 'short', 1.66)
unit = lambda v: v / np.linalg.norm(v)
V = lambda x, y, z: np.array((x, y, z), float)


def skeleton(H, X):
    """joints of a sprites_people.Human from one moment of a recording (hips to the front)"""
    at = lambda n: X[JN[n]]
    P = at('Hips'); hips = at('LeftUpLeg') - at('RightUpLeg'); mid = (at('LeftUpLeg') + at('RightUpLeg')) / 2
    low = unit(.5 * unit(P - mid) + unit(at('Spine1') - P)); high = unit(at('Neck') - at('Spine'))
    J = H.J; J['pelvis'] = P.copy(); J['waist'] = P + low * .18; J['chest'] = J['waist'] + unit(low + high) * .175
    J['neck0'] = J['chest'] + high * .175; J['neck1'] = J['neck0'] + high * .07
    nod = unit(at('Head') - at('Neck')); J['head'] = J['neck0'] + unit(nod + .4 * high) * .17 + V(.035, 0, 0)
    H.legs, H.arms = [], []; sh = unit(at('LeftArm') - at('RightArm'))
    for sg, s in ((1, 'Left'), (-1, 'Right')):
        hip = P + sg * .09 * unit(hips) - low * .045
        knee = hip + unit(at(s + 'Leg') - at(s + 'UpLeg')) * .43; ankle = knee + unit(at(s + 'Foot') - at(s + 'Leg')) * .415
        f = at(s + 'ToeBase') - at(s + 'Foot'); f[2] = 0; f = unit(f)
        H.legs.append([hip, knee, ankle, ankle - f * .05 - V(0, 0, .045), ankle + f * .17 - V(0, 0, .05)])
        a = J['neck0'] - high * .07 + sg * .18 * sh; el = a + unit(at(s + 'ForeArm') - at(s + 'Arm')) * .28
        fore = unit(at(s + 'Hand') - at(s + 'ForeArm')); wr = el + fore * .25; H.arms.append((a, el, wr, wr + fore * .05))
    H.hz = P[2]; H.twist = 0.


def rigid(A, B):
    """the turn and shift that takes the points A to B"""
    a, b = A.mean(0), B.mean(0); U, _, W = np.linalg.svd((A - a).T @ (B - b)); R = W.T @ np.diag((1, 1, np.linalg.det(W.T @ U.T))) @ U.T
    return R, b - R @ a


def figure(P):
    """a dancer's proportions: street people are widened at head and shoulders to read when small, and have sturdy limbs (rest pose, any scale)"""
    P = P.copy(); P[:, 2] -= P[:, 2].min(); H = P[:, 2].max(); h = P[:, 2] / H; J = mh_pose.joints(P); at = lambda b: J[BONES[b]['head']]
    ease = lambda x, a, b: np.clip((x - a) / (b - a), 0, 1) ** 2 * (3 - 2 * np.clip((x - a) / (b - a), 0, 1)); Q = P.copy(); REG = mh_pose.REG
    for s, sg in (('L', 1), ('R', -1)):
        own = np.sign(P[:, 1]) == sg; sh, el, wr = at('upperarm01.' + s), at('lowerarm01.' + s), at('wrist.' + s); leg = at('upperleg01.' + s), at('lowerleg01.' + s), at('foot.' + s)
        arm = own & ((np.abs(P[:, 1]) > abs(sh[1])) & (h > .35)) & (REG != 'legs')
        for (a, b), k in (((sh, el), .86), ((el, wr), .88)):                 # slimmer arms, full width again at the shoulder
            d = b - a; t = ((P - a) @ d) / (d @ d); m = arm & (t > 0) & (t <= 1 if b is el else t <= 1.02); w = ease(t[m], 0, .3) if b is el else 1
            ax = a + t[m, None] * d; Q[m] = ax + (P[m] - ax) * (1 - (1 - k) * np.reshape(w, (-1, 1)) if b is el else k)
        d = unit(wr - el); m = arm & ((P - wr) @ d > .02 * np.linalg.norm(wr - el)); Q[m] = wr + (P[m] - wr) * .88      # hands
        m = own & (h < leg[1][2] / H) & (h > leg[2][2] / H); t = (P[m, 2] - leg[2][2]) / (leg[1][2] - leg[2][2]); ax = leg[2] + t[:, None] * (leg[1] - leg[2])
        Q[m] = ax + (P[m] - ax) * (1 - .10 * ease(1 - t, 0, .3))[:, None]; m = own & (h <= leg[2][2] / H); Q[m, :2] = leg[2][:2] + (P[m, :2] - leg[2][:2]) * .90      # calves, feet
    z = h; y = np.abs(Q[:, 1]); Q[:, 1] -= np.sign(Q[:, 1]) * .016 * H * ease(z, .68, .78) * ease(y / H, .03, .10)      # shoulders
    Q[:, 1] /= np.interp(z, [0, .5, .8, .91, 1], [1, 1, 1.03, 1.07, 1.07])                                              # most of the widening off again
    nk = ease(z, .835, .855) * (1 - ease(z, .865, .885)); c = P[(z > .84) & (z < .87) & (np.abs(P[:, 1]) < .06 * H)].mean(0); Q[:, :2] -= (Q[:, :2] - [c[0], 0]) * (.10 * nk)[:, None]      # neck
    Q = P + (Q - P) * .8                          # most of that is for slim builds
    limb = (REG != 'legs') & (np.abs(P[:, 1]) > abs(at('upperarm01.L')[1])) & (h > .35)      # hourglass (owner): a smaller waist, wider hips; arms and hands stay
    Q[:, 1] *= np.where(limb, 1, np.interp(h, [.28, .40, .47, .52, .57, .62, .66, .71, .76], [1, 1.06, 1.11, 1.11, 1.00, .84, .86, .96, 1]))
    x0 = P[(h > .58) & (h < .66) & ~limb, 0].mean(); Q[:, 0] = np.where(limb, Q[:, 0], x0 + (Q[:, 0] - x0) * np.interp(h, [.54, .60, .66, .72], [1, .90, .91, 1]))
    return Q


_to_game = mh_pose.to_game


class Dancer(StreetMH):
    def __init__(self, who, k):
        StreetMH.__init__(self, WHO[who], 0.0, mode='idle')
        self.who, self.k = who, k; skeleton(self.H, CLIPS[who]['X'][k]); self.key = 'dance%d_%d' % (who, k)

    def body(self):
        """the dressed body alone, and what carries cloth and hair"""
        mh_pose.to_game, curl, mh_pose.CURL = lambda V: figure(_to_game(V)), mh_pose.CURL, mh_pose.CURL * .35      # open, soft hands
        try: StreetMH.build(self)
        finally: mh_pose.to_game, mh_pose.CURL = _to_game, curl
        h = self.height; n = len(self.rest); z = self.rest.mean(1)[:, 2]; R = self.rest.reshape(-1, 3); Q = self.tris[:n].reshape(-1, 3)
        pick = lambda a, b: np.repeat((z > a * h) & (z < b * h), 3)
        m = pick(.53, .60) & (np.abs(R[:, 1]) < .2); self.hips = rigid(R[m], Q[m]); m = pick(.90, 1.01); self.head = rigid(R[m], Q[m])
        m = pick(.66, .78) & (np.abs(R[:, 1]) < .15); self.chest = rigid(R[m], Q[m]); self.bones = J = joints(self.Q)
        at = lambda b: J[BONES[b]['head']]
        self.limbs = [(at('upperleg01.' + s), at('lowerleg01.' + s), at('foot.' + s)) for s in 'LR']
        # street clothes are thick, a swimsuit is not: by shared point, so that the surface stays closed
        from scipy.spatial import cKDTree
        i = cKDTree(self.Q).query(self.tris[:n].reshape(-1, 3))[1]; v = self.vtags[i]
        d = np.select([v == 'top', v == 'legs', v == 'shoes'], [.0115, .0165, .006], 0.)
        self.tris[:n] -= self.vn[:n].reshape(-1, 3, 3) * d.reshape(-1, 3, 1)
        m = v == 'top'; p = self.tris[:n].reshape(-1, 3)[m]; nn = self.vn[:n].reshape(-1, 3)[m]; one = np.unique(np.round(p, 5), axis=0, return_index=True)[1]      # firm cloth: no body detail shows through
        near = cKDTree(p[one]).query_ball_point(p[one], .055); far = np.array([nn[one][q].mean(0) for q in near]); far /= np.linalg.norm(far, axis=1, keepdims=True)
        w = self.vn[:n].reshape(-1, 3).copy(); w[m] = far[cKDTree(p[one]).query(p)[1]]; self.vn[:n] = w.reshape(-1, 3, 3)
        return self

    def build(self):
        loop(self.who)[self.k].give(self)

    def give(self, to):
        for a in ('tris', 'tags', 'vn', 'fn', 'rest'): setattr(to, a, getattr(self, a))

    def shade(self, p, n, view, tag, ao):
        rgb = np.zeros((len(p), 3)); x, y, z = self.cloth_xyz.T; z = z * (1.78 / self.height); o = self.o; side = np.abs(y)
        rgb[:] = o['skin']; sk, hem = (tag == 'skirt') | (tag == 'hem'), tag == 'hem'; cloth = (tag == 'top') | (tag == 'legs')
        # a sports swimsuit (owner's picture): scooped neck, black edging, double black straps that cross; the bottoms keep a regular sporty cut
        neck = np.interp(side, (0, .035, .070, .100), (1.300, 1.305, 1.345, 1.385)); arm = np.interp(z, (1.18, 1.27, 1.34, 1.39), (.5, .190, .125, .100)); leg = np.interp(side, (.03, .17), (.795, .885))
        cup = cloth & (z > 1.185) & (z < neck) & (side < arm); lower = cloth & (z < 1.03) & (z > leg)
        cross = np.minimum(np.abs(y - .060 + (z - 1.335) * 1.33), np.abs(y + .060 - (z - 1.335) * 1.33)) < .0075
        strap = cloth & (z >= neck) & (z > 1.30) & ((np.abs(side - .102) < .0065) | (np.abs(side - .080) < .0065) | cross)
        top = cup | lower; edge = cup & ((z < 1.198) | (z > neck - .013) | (side > arm - .010)) | lower & ((z > 1.018) | (z < leg + .013)) | strap; trim = np.array((.04, .04, .05))
        rgb[top] = o['top']; rgb[tag == 'shoes'] = o['skin']; rgb[tag == 'hair'] = o['hair']
        # make-up that still reads at the size of a few pixels: brows, lashes, bright eyes, lips, a little colour on the cheeks
        face = (tag == 'face') & (x > .035); u, v = side - .033, z - 1.645; spot = lambda m, c, k: rgb.__setitem__(face & m, rgb[face & m] * (1 - k) + np.array(c) * k)
        bl = face * np.exp(-((side - .045) / .018) ** 2 - ((z - 1.607) / .016) ** 2) * .30; rgb[:] = rgb * (1 - bl[:, None]) + np.array((.86, .34, .34)) * bl[:, None]
        spot((np.abs(v - .0255 + u * u * 24) < .0025) & (np.abs(u) < .019), o['hair'] * .9, .75)
        spot((u / .0180) ** 2 + (v / .0104) ** 2 < 1, (.05, .03, .04), .9)
        spot((u / .0150) ** 2 + ((v + .0016) / .0076) ** 2 < 1, (.92, .90, .88), 1)
        spot((u / .0074) ** 2 + (v / .0084) ** 2 < 1, ((.22, .12, .05), (.16, .08, .04), (.10, .28, .20))[self.who], 1)
        smile = z - 1.5715 - (side / .026) ** 2 * .0085
        spot((side < .027) & (np.abs(smile) < .0092 * np.sqrt(np.clip(1 - (side / .027) ** 2, 0, 1))), ((.74, .10, .15), (.70, .14, .26), (.78, .22, .26))[self.who], .85)
        spot((side < .017) & (np.abs(smile) < .0026), (.95, .92, .88), 1)
        line = (np.isin(tag, ('face', 'skin')) & (z > 1.60) & (z > np.interp(side, (0, .035, .062, .075), (1.706, 1.700, 1.672, 1.625)) + np.clip(x - .05, -.05, 0) * .6)) & (side < .078)
        if self.who != 1: rgb[line] = o['hair']                                  # an even hairline; the mesh alone gives a saw
        rgb[sk] = o['top'] * 1.05; rgb[hem | edge] = trim
        raw = rgb.copy(); rgb = self.street_light(rgb, n, view, ao)
        f = (tag == 'face') * .55; rgb = rgb * (1 - f[:, None]) + raw * 1.02 * f[:, None]        # the stage light softens the shadows in the face
        return np.clip(rgb, 0, 1)


# ---------------------------------------------------------------- cloth
def spin(a):
    c, s = np.cos(a), np.sin(a); return np.array(((c, -s, 0), (s, c, 0), (0, 0, 1)))


def sheet(G, closed):
    """grid (rows, columns, 3) -> triangles and smooth normals"""
    du = np.roll(G, -1, 1) - np.roll(G, 1, 1) if closed else np.gradient(G, axis=1); dv = np.gradient(G, axis=0)
    N = np.cross(du, dv); N /= np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-9); m, n = G.shape[:2]; T, W, I = [], [], []
    for i in range(m - 1):
        for j in range(n if closed else n - 1):
            k = (j + 1) % n
            for t in (((i, j), (i + 1, j), (i + 1, k)), ((i, j), (i + 1, k), (i, k))):
                T.append([G[a] for a in t]); W.append([N[a] for a in t]); I.append(i / (m - 1))
    return np.array(T), np.array(W), np.array(I)


class Cloth:
    """a grid of points hanging from its first row"""
    def __init__(self, rest, closed, wide, drag=1.6):
        self.x = rest.copy(); self.v = np.zeros_like(rest); self.closed = closed; self.drag = drag
        self.long = np.linalg.norm(np.diff(rest, axis=0), axis=-1); d = (np.roll(rest, -1, 1) - rest)[:, :None if closed else -1]
        self.far = np.linalg.norm(d, axis=-1) * np.linspace(1, wide, len(rest))[:, None]; self.near = np.linalg.norm(d, axis=-1) * .55

    def step(self, top, hit, dt):
        x0 = self.x.copy(); self.v[..., 2] -= 9.8 * dt; self.v *= np.exp(-self.drag * dt); x = self.x + self.v * dt; x[0] = top
        for _ in range(14):
            d = x[1:] - x[:-1]; l = np.linalg.norm(d, axis=-1); e = ((l - self.long) / np.maximum(l, 1e-6))[..., None] * d
            w = np.full(len(d), .5); w[0] = 0.; x[:-1] += e * w[:, None, None]; w = 1 - w; x[1:] -= e * w[:, None, None]
            y = np.roll(x, -1, 1) if self.closed else x[:, 1:]; a = x if self.closed else x[:, :-1]; d = y - a; l = np.linalg.norm(d, axis=-1)
            e = ((l - np.clip(l, self.near, self.far)) / np.maximum(l, 1e-6))[..., None] * d * .5; e[0] = 0
            if self.closed: x = x + e - np.roll(e, 1, 1)
            else: x[:, :-1] += e; x[:, 1:] -= e
            x[1:] = hit(x[1:])
        x[0] = top; self.v = np.clip((x - x0) / dt, -7, 7); self.x = x


def capsule(x, a, b, r):
    ax = b - a; t = np.clip(((x - a) @ ax) / (ax @ ax), 0, 1); c = a + t[..., None] * ax; d = x - c; l = np.linalg.norm(d, axis=-1)
    return np.where((l < r)[..., None], c + d / np.maximum(l, 1e-6)[..., None] * r, x)


_loops = {}
def loop(who):
    """all pictures of one dancer with skirt and hair; the cloth runs through the loop until it repeats itself"""
    if who in _loops: return _loops[who]
    C = CLIPS[who]; n = len(C['X']); F = [Dancer(who, k).body() for k in range(n)]; h = F[0].height
    # everything that carries cloth, in the room (the body frames have the hips turned to the front)
    W = [spin(a) for a in C['yaw']]; S = [np.append(p, 0) for p in C['at']]; room = lambda k, x: x @ W[k].T + S[k]
    lead = {}
    r = F[0].rest.reshape(-1, 3)
    top = r[:, 2].max(); mid = r[r[:, 2] > top - .2].mean(0)
    if who == 0:                                             # loose hair down the back (the cut round the head moves with it)
        an = np.linspace(-1, 1, 11) * 1.55 + np.pi; l = .40
        G = np.stack([np.stack([mid[0] - .01 + .085 * np.cos(an), .083 * np.sin(an), np.full(11, top - .17 - l * t)], 1) for t in np.linspace(0, 1, 7)])
        lead['hair'] = (Cloth(G, False, 1.15, 3.), 'head', G[0])
    elif who == 2:                                                # a ponytail
        b = np.array((mid[0] - .10, 0, top - .07)); G = np.stack([np.stack([b + V(-.02 - .02 * t, y, -.44 * t) for y in (-.012, .012)]) for t in np.linspace(0, 1, 9)])
        lead['hair'] = (Cloth(G, False, 1.1, 2.5), 'head', G[0])
    sub = 5; dt = 1 / FPS / sub
    limbs = [[[room(k, p) for p in l] for l in F[k].limbs] for k in range(n)]
    spot = lambda k, part, x: room(k, x @ getattr(F[k], part)[0].T + getattr(F[k], part)[1])
    back = [(spot(k, 'chest', V(-.02, 0, .60 * h)), spot(k, 'chest', V(-.035, 0, .80 * h)), spot(k, 'chest', V(-.03, .15, .80 * h)), spot(k, 'chest', V(-.03, -.15, .80 * h)), spot(k, 'head', mid), spot(k, 'hips', V(-.055, .07, .50 * h)), spot(k, 'hips', V(-.055, -.07, .50 * h))) for k in range(n)]
    face = [(W[k] @ F[k].head[0], W[k] @ F[k].head[1] + S[k]) for k in range(n)]
    for turn in range(3):
        for k in range(n):
            q = (k + 1) % n
            for s in range(1, sub + 1):
                u = s / sub; mix = lambda a, b: a + (b - a) * u
                for what, (c, part, G0) in lead.items():
                    L = [[mix(np.array(p), np.array(o)) for p, o in zip(a, b)] for a, b in zip(limbs[k], limbs[q])]; B = [mix(a, b) for a, b in zip(back[k], back[q])]
                    def hit(x):
                        if True:
                            x = capsule(x, B[0], B[1], .135); x = capsule(x, B[2], B[3], .075); x = capsule(x, B[1], B[4], .07); x = capsule(x, B[4], B[4] + V(0, 0, .001), .088)
                            R_, s_ = [mix(a, b) for a, b in zip(face[k], face[q])]; l = (x - s_) @ R_; e = np.maximum(l[..., 0] - (mid[0] - .045), 0); x = x - e[..., None] * R_[:, 0]      # never round to the face
                        return x
                    if turn == 0 and k == 0 and s == 1:            # start where the body is
                        G = spot(0, part, c.x.reshape(-1, 3)).reshape(c.x.shape); c.x = G
                    c.step(mix(spot(k, part, G0), spot(q, part, G0)), hit, dt)
            if turn == 2:
                f = F[q]; f.extra = {w: (c.x - S[q]) @ W[q] for w, (c, _, _) in lead.items()}
    for f in F:
        T, N, G = [f.tris], [f.vn], [f.tags]
        if who == 1:                                              # a round afro
            t, tg = [], []; c = V(mid[0] - .035, 0, top - .075); Loft(t, tg).add([c - V(0, 0, .13), c + V(0, 0, .135)], [(.5 - .5 * np.cos(a), .142 * np.sin(a) + .002, .135 * np.sin(a) + .002) for a in np.linspace(0, np.pi, 11)], 'hair', e=2., n=20)
            t = np.array(t); lim = mid[0] + np.interp(t[..., 2], (top - .16, top - .085, top - .06, top), (-.01, .0, .07, .09)); t[..., 0] = np.minimum(t[..., 0], lim)
            nn = t - c; nn /= np.linalg.norm(nn, axis=-1, keepdims=True); R_, s_ = f.head; T.append(t @ R_.T + s_); N.append(nn @ R_.T); G.append(np.array(['hair'] * len(t)))
        for w, g in f.extra.items():
            if w == 'hair' and who == 2:
                t, tg = [], []; Loft(t, tg).add(g.mean(1), [(0, .022, .020), (.3, .042, .035), (.75, .034, .028), (1, .006, .006)], 'hair', n=10); t = np.array(t)
                nn = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9); nn = np.repeat(nn[:, None], 3, 1)
            else: t, nn, d = sheet(g, w == 'skirt')
            T.append(t); N.append(nn); G.append(np.where(d > .84, 'hem', w) if w == 'skirt' else np.array([w] * len(t)))
        f.tris = np.concatenate(T).astype(np.float32); f.vn = np.concatenate(N).astype(np.float32); f.tags = np.concatenate(G)
        f.fn = np.concatenate([f.fn, np.zeros((len(f.tris) - len(f.fn), 3))]).astype(np.float32)
    _loops[who] = F
    return F


if __name__ == '__main__':
    from PIL import Image
    from frame_render import render_frame
    big = len(sys.argv) > 2; P = 230 if big else 150; N = 8 if big else 12; cw, ch = P * 2 // 3, P * 6 // 5
    S = Image.new('RGB', (N * cw, 3 * ch), (52, 30, 50))
    for who in range(3):
        n = len(CLIPS[who]['X'])
        for i in range(N):
            k = i * n // N; rgb, a, _, ox, oy, _ = render_frame(Dancer(who, k), np.pi + CLIPS[who]['yaw'][k], np.radians(5), 1.75 / P, P, P * 7 // 6, 10, shadow=False, ss=3)
            im = Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)); S.paste(im, (i * cw + cw // 2 + ox, who * ch + ch - 12 + oy), Image.fromarray((a * 255).astype(np.uint8)))
    S.save(sys.argv[1])
