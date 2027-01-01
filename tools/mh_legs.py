# Niko on the move with a gun up (v3.17, owner: "slides around like he is on ice skates"). Aiming was one picture, planted
# feet and all, whichever way he went. Now it is two: legs that step the way he goes, and the upper body of the aiming
# stance over them. The legs are made here on his own joints: each foot stands still on the street while the body passes
# over it (that is what STRIDE and game.c walk() agree on), comes up behind and swings through.
import os
import sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mh_pose
from mh_pose import BONES, axis_rot, joints
from mh_aim import GUNS, AimMH
from mh_street import StreetMH
from mh_legs_numbers import COUNT, STEPS, SWAYS, number      # noqa: number is for near_sprites.py

STRIDE = 1.8                      # metres a stride (game.c walk())
STAND = .37                       # share of it a foot is on the ground
LIFT = (-1, -1, -1, -1, 0, 0) * 2  # his hips against standing, 1/16 m, per picture (game.c aim_lift[]): down as a foot takes his weight
FACE = 45                         # degrees his hips turn when he goes sideways: legs run half sideways, nobody crosses them
V = lambda *a: np.array(a, float)
unit = lambda v: v / np.linalg.norm(v)
GROUND = .118                     # ankles of a foot flat on the street


def foot(p):
    """a foot at moment p (0: it lands): along the way from under the hip, height of the ankle, toes down (degrees)"""
    p %= 1; a = STRIDE * STAND / 2
    if p < STAND:
        q = p / STAND; off = np.clip((q - .55) / .45, 0, 1)
        return a - 2 * a * q, GROUND + .075 * off ** 1.5, 38 * off ** 1.5 - 12 * np.clip(1 - q / .25, 0, 1)
    q = (p - STAND) / (1 - STAND); s = q * q * (3 - 2 * q); up = np.sin(np.pi * q ** .8)
    return -a + 2 * a * s, GROUND + .075 * (1 - q) ** 2 + .20 * up, 38 * (1 - s) + 14 * up * (1 - q) - 12 * s


_pose = mh_pose.pose
def pose(P, H, H0):
    way = getattr(H, 'leg_way', None)
    if way is None: return _pose(P, H, H0)
    i, move, face = way; f, m = (V(np.cos(np.radians(a)), np.sin(np.radians(a)), 0) for a in (face, move))
    side = V(-f[1], f[0], 0); p0 = H.J['pelvis']
    stand = [l[0] for l in H.legs]; w = np.linalg.norm(stand[0] - stand[1]) / 2; mid = (stand[0] + stand[1]) / 2
    Q, head = _pose(P, H, H0); J = joints(Q)
    bone = lambda n, s: J[BONES[n + '.' + s]['head']]
    a, b = (np.linalg.norm(bone(y, 'L') - bone(x, 'L')) for x, y in (('upperleg01', 'lowerleg01'), ('lowerleg01', 'foot')))
    hips = (bone('upperleg01', 'L') + bone('upperleg01', 'R')) / 2; hips[2] = .933 + LIFT[i] / 16; wide = np.linalg.norm(bone('upperleg01', 'L') - bone('upperleg01', 'R')) / 2
    legs = []; aim = {}
    for sg, s in ((1, 'L'), (-1, 'R')):
        along, up, toes = foot(i / STEPS + (0 if sg > 0 else .5))
        hip = hips + side * sg * wide
        flat = V(hips[0], hips[1], 0) + side * sg * wide * .62 + m * along
        ankle = V(flat[0], flat[1], up); d = ankle - hip; L = np.linalg.norm(d); u = d / L
        if L > a + b - .006: L = a + b - .006
        ca = np.clip((a * a + L * L - b * b) / (2 * a * L), -1, 1); pole = f + side * sg * .10; pole = unit(pole - (pole @ u) * u)
        knee = hip + u * a * ca + pole * a * np.sqrt(1 - ca * ca); ankle = hip + u * L
        t = np.radians(toes); fd = f * np.cos(t) + V(0, 0, -np.sin(t)); dn = -f * np.sin(t) + V(0, 0, -np.cos(t))
        h = mid + side * sg * w; k = h + unit(knee - hip) * .43; n = k + unit(ankle - knee) * .415
        legs.append([h, k, n, n - fd * .05 + dn * .045, n + fd * .17 + dn * .05])
    H.legs = legs
    Q, head = _pose(P, H, H0); J = joints(Q)
    dz = hips[2] - (bone('upperleg01', 'L')[2] + bone('upperleg01', 'R')[2]) / 2        # his hips where they belong, and the feet with them
    Q[:, 2] += dz; H.leg_low = Q[mh_pose.REG == 'shoes', 2].min()
    return Q, (head[0], head[1], head[2] + V(0, 0, dz))
mh_pose.pose = pose


def below(tags): return (tags == 'legs') | (tags == 'shoes')


def only(m, keep):
    """leave these triangles of a built figure; returns what was there"""
    was = m.tris, m.tags, m.vn, m.fn, m.rest
    full = m.rest[np.minimum(np.arange(len(m.tris)), len(m.rest) - 1)]
    m.tris, m.tags, m.vn, m.fn, m.rest = (k[keep] for k in (m.tris, m.tags, m.vn, m.fn, full))
    return was


class LegsMH(AimMH):
    """move: which way he goes, degrees to the left of where he aims: 0 or 90"""
    def __init__(self, outfit, step, move=0):
        AimMH.__init__(self, outfit, 'smg')
        self.H.leg_way = (step, move, FACE if move else 0); self.key = 'legs%r' % (self.H.leg_way,) + self.key

    def render_mesh(self, yaw, elev, s, w_sq, rows_up, rows_down, shadow=True):
        """the shadow is the whole man's"""
        if not self._built: self.build(); self._built = True
        _, a, sh, core = self.render_studio(yaw, elev, s, w_sq, rows_up, rows_down, True)
        was = only(self, below(self.tags))
        rgb, hit, _, _ = self.render_studio(yaw, elev, s, w_sq, rows_up, rows_down, False)
        self.tris, self.tags, self.vn, self.fn, self.rest = was
        return rgb, hit, sh & ~hit, core & ~hit


class _Top:
    """the same man without what is below the jacket"""
    def render_mesh(self, yaw, elev, s, w_sq, rows_up, rows_down, shadow=True):
        if not self._built:
            self.build(); self._built = True; only(self, ~below(self.tags))
        return self.render_studio(yaw, elev, s, w_sq, rows_up, rows_down, False)


# The upper body lives too (owner: "his upper body seems so stiff"). At moment q (0..SWAYS, one stride; at 0 the left foot
# lands) the shoulders turn against the hips, he leans over the foot he stands on and dips forward with every landing.
# The hands hold the gun on the target: it takes only a part of all that.
TWIST, ROLL, LEAN, DIP = 14, 6, 4.5, 3       # degrees
def sway(H, q, part=.35):
    a = 2 * np.pi * q / SWAYS; r = np.radians
    twist, roll, lean = r(TWIST) * np.cos(a), r(ROLL) * np.cos(a - 1.2), r(LEAN + DIP * np.cos(2 * a - .5)); p0 = H.J['pelvis'].copy()
    def turned(v, k=1.0): return p0 + axis_rot((0, 0, 1), twist * k) @ axis_rot((1, 0, 0), -roll * k) @ axis_rot((0, 1, 0), lean * k) @ (v - p0)
    for b, k in (('waist', .5), ('chest', 1), ('neck0', 1), ('neck1', .9), ('head', .8)): H.J[b] = turned(H.J[b], k)
    arms = []
    for sh, el, wr, hn in H.arms:
        n, h = turned(sh), turned(hn, part) - hn; arms.append((n, (turned(el) + el + h) / 2, wr + h, hn + h))
    H.arms = arms
    return twist, turned(V(0, 0, 1.4), part) - V(0, 0, 1.4), np.cos(2 * a - 1.0)


class TopMH(_Top, AimMH):
    def __init__(self, outfit, weapon, view=4, q=0):
        AimMH.__init__(self, outfit, weapon, view); self.key = 'top%d' % q + self.key
        twist, off, beat = sway(self.H, q); self.H.aim_turn -= twist          # his face stays on the target
        g = self.H.aim_g = dict(GUNS[weapon]); g['butt'] = tuple(V(*g['butt']) + off - V(0, 0, .012 * beat)); g['pitch'] += 1.2 * beat


class TopRocketMH(_Top, StreetMH):
    def __init__(self, outfit, q):
        StreetMH.__init__(self, outfit, 0, mode='aim', weapon='rocket'); self.key = 'top%d' % q + self.key; sway(self.H, q, .5)


class TopFistsMH(_Top, StreetMH):
    """nothing in his hands: elbows bent, as one jogs"""
    def __init__(self, outfit, q):
        StreetMH.__init__(self, outfit, 0, mode='idle'); self.key = 'topfists%d' % q + self.key; sway(self.H, q)
        arms = []
        for (sh, *_), sg in zip(self.H.arms, (1, -1)):
            if sh[1] * sg < 0: sg = -sg
            s = -sg * np.cos(2 * np.pi * q / SWAYS)              # the arm swings against the leg of its side
            el = sh + unit(V(-.28 + .38 * s, .30 * sg, -1)) * .28; wr = el + unit(V(1, -.30 * sg, .28 + .35 * s)) * .25
            arms.append((sh, el, wr, wr + unit(wr - el) * .05))
        self.H.arms = arms


class TopPunchMH(_Top, StreetMH):
    """the two pictures a punch shows (near_sprites.py run)"""
    def __init__(self, outfit, k):
        StreetMH.__init__(self, outfit, k * np.pi, mode='run'); self.key = 'top' + self.key


def top(w, view, q):
    """w: what he carries, as in game.c: 0 fists, 1 pistol, 2 SMG, 3 shotgun, 4 rifle, 5 rocket launcher"""
    return TopFistsMH('player', q) if w == 0 else TopRocketMH('player', q) if w == 5 else TopMH('player', ('pistol', 'smg', 'shotgun', 'rifle')[w - 1], view, q)


def pictures():
    """(n, man, yaw) of all: 9 views x STEPS legs forwards, 16 x STEPS to the left (to the right is its mirror image),
    2 punches x 9 views, 6 weapons x 9 views x SWAYS upper bodies"""
    n = 0
    for move, views in ((0, 9), (90, 16)):
        for d in range(views):
            for i in range(STEPS): yield n, LegsMH('player', i, move), d * np.pi / 8; n += 1
    for k in (1, 0):
        for d in range(9): yield n, TopPunchMH('player', k), d * np.pi / 8; n += 1
    for w in range(6):
        for d in range(9):
            for q in range(SWAYS): yield n, top(w, d, q), d * np.pi / 8 or (np.radians(-5) if 0 < w < 5 else 0.); n += 1
    assert n == COUNT
