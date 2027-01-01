# The player's shooting stances (v3.16.1, owner: "holding some of the guns like a dingus"). Its own file so that nobody
# else's cached renders are lost. Legs and body stand as they always did (a wider, lower stance was tried: no). The guns
# were the trouble: long ones were held at eye level, so that from behind they stuck out of his head. Now the stock sits in
# the right shoulder, out to the side, and both hands really are on the gun (the arms are solved on this body's own joints).
# The rocket launcher keeps its old stance: the owner likes it. YAW0: the picture from straight behind is taken a little
# from the left, so that the gun shows beside him (game.c flash_at_gun knows the angle).
import os
import sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mh_pose
from mh_pose import BONES, axis_rot, joints
from mh_run import _hw
from mh_street import StreetMH, _hand
from humanmesh import Loft

YAW0 = -5                                  # degrees
LOW = {0: 11, 1: 5}                        # degrees further down, by view
V = lambda *a: np.array(a, float)
# butt: where the gun's rear end is (ahead, left, up; metres). pitch: muzzle down. grip, hold: right and left hand along the
# gun and below its axis. turn: shoulders to the right, degrees. elbows: which way they point
GUNS = {
    'pistol':  dict(butt=(.50, -.170, 1.440), pitch=0, grip=(.00, -.045), hold=(.005, -.070), turn=6, elbows=((-.1, -.75, -.6), (-.1, .6, -.8)), nod=0),
    'smg':     dict(butt=(.05, -.200, 1.375), pitch=1, grip=(.235, -.060), hold=(.40, -.050), turn=14, elbows=((-.2, -.75, -.85), (.1, .35, -1)), nod=2),
    'shotgun': dict(butt=(.00, -.210, 1.370), pitch=2, grip=(.270, -.045), hold=(.53, -.050), turn=21, elbows=((-.3, -.75, -.85), (.1, .3, -1)), nod=3),
    'rifle':   dict(butt=(.00, -.205, 1.410), pitch=1, grip=(.285, -.070), hold=(.54, -.045), turn=20, elbows=((-.3, -.75, -.85), (.1, .3, -1)), nod=3),
}


def shoulders(H, weapon):
    """the sprites_people.Human's own stance; only the shoulders turn a little with a long gun"""
    t = np.radians(GUNS[weapon]['turn']); c = (H.arms[0][0] + H.arms[1][0]) / 2; arms = []
    for sh, *rest in H.arms:
        d = sh - c; n = c + V(d[0] * np.cos(t) + d[1] * np.sin(t), -d[0] * np.sin(t) + d[1] * np.cos(t), d[2])
        arms.append((n, *(r + n - sh for r in rest)))
    H.arms = arms; H.aim_turn = t


_pose = mh_pose.pose
def pose(P, H, H0):
    turn = getattr(H, 'aim_turn', None)
    if turn is None: return _pose(P, H, H0)
    g = getattr(H, 'aim_g', None) or GUNS[H.aim_gun]; p = np.radians(g['pitch'] + H.aim_low); fw, dn = V(np.cos(p), 0, -np.sin(p)), V(-np.sin(p), 0, -np.cos(p))
    at = lambda a, side=0: V(*g['butt']) + fw * a[0] - dn * a[1] + V(0, side, 0)
    want = {'R': at(g['grip'], -.012), 'L': at(g['hold'], .018)}; wrist = {}
    for turn_no in range(5):                                # the hands are a little beyond the wrists: a few rounds settle it
        Q, head = _pose(P, H, H0)
        shoes = mh_pose.REG == 'shoes'; dz = .002 - Q[shoes, 2].min(); Q[:, 2] += dz; head = (head[0], head[1], head[2] + V(0, 0, dz))
        J = joints(Q); arms = []
        for k, s in enumerate('LR'):
            bone = lambda n: J[BONES[n + '.' + s]['head']]
            sh, el, wr = bone('upperarm01'), bone('lowerarm01'), bone('wrist')
            wrist[s] = wrist.get(s, wr) + (want[s] - _hand(J, s)); a, b = np.linalg.norm(el - sh), np.linalg.norm(wr - el)
            d = wrist[s] - sh; L = np.linalg.norm(d); u = d / L
            if L > a + b - .004: L = a + b - .004; wrist[s] = sh + u * L
            ca = np.clip((a * a + L * L - b * b) / (2 * a * L), -1, 1); pole = V(*g['elbows'][0 if s == 'R' else 1]); pole -= (pole @ u) * u; pole /= np.linalg.norm(pole)
            e = sh + u * a * ca + pole * a * np.sqrt(1 - ca * ca); o = H.arms[k][0]
            f = wrist[s] - e; f /= np.linalg.norm(f); arms.append((o, o + e - sh, o + wrist[s] - sh, o + wrist[s] - sh + f * .05))
        H.arms = arms
    R, h0, h1 = head
    pivot = Q[_hw > .5].mean(0) - V(.02, 0, .08)            # the face turns back to the target, the cheek goes down to the stock
    T = axis_rot((1, 0, 0), np.radians(g['nod'])) @ axis_rot((0, 0, 1), turn)
    for w in np.unique(np.round(_hw[_hw > 0], 2)):
        m = np.abs(_hw - w) < .005001
        Tw = axis_rot((1, 0, 0), np.radians(g['nod']) * w) @ axis_rot((0, 0, 1), turn * w); Q[m] = (Q[m] - pivot) @ Tw.T + pivot
    H.aim_miss = max(np.linalg.norm(want[s] - _hand(joints(Q), s)) for s in 'LR')
    return Q, (T @ R, h0, pivot + T @ (h1 - pivot))
mh_pose.pose = pose


def gun(weapon, low=0, g=None):
    """triangles and tags; also the end of the barrel"""
    g = g or GUNS[weapon]; T, G = [], []; lf = Loft(T, G); p = np.radians(g['pitch'] + low); fw, up = V(np.cos(p), 0, -np.sin(p)), V(np.sin(p), 0, np.cos(p)); B = V(*g['butt'])
    def bar(x0, x1, z0, z1, w0, h0, w1, h1, tag='gun', e=4.0): lf.add([B + fw * x0 + up * z0, B + fw * x1 + up * z1], [(0, w0, h0), (1, w1, h1)], tag, fwd=up, e=e)
    def post(x, z0, z1, rake, a, b, tag='gun'): lf.add([B + fw * x + up * z0, B + fw * (x - rake) + up * z1], [(0, a, b), (1, a, b)], tag, fwd=(1, 0, 0), e=4.0)
    if weapon == 'pistol':
        bar(-.055, .145, 0, 0, .014, .019, .014, .018); bar(.01, .12, -.026, -.026, .011, .010, .010, .008); post(-.02, -.01, -.11, .03, .013, .020); tip = .145, 0
    elif weapon == 'smg':
        bar(0, .02, -.01, -.01, .012, .045, .012, .045); bar(.01, .20, .005, .005, .008, .008, .008, .008); bar(.18, .45, 0, 0, .020, .032, .019, .030)
        bar(.45, .60, .006, .006, .012, .012, .012, .012); bar(.34, .47, -.02, -.02, .022, .020, .022, .018); post(.235, -.02, -.12, .025, .013, .019); post(.32, -.02, -.20, -.03, .012, .020); tip = .60, .006
    elif weapon == 'shotgun':
        bar(0, .25, -.045, -.012, .019, .058, .017, .026, 'wood'); bar(.23, .33, -.015, -.004, .017, .025, .018, .030, 'wood'); bar(.31, .52, 0, 0, .021, .036, .021, .034)
        bar(.50, 1.00, .014, .014, .0155, .0155, .0150, .0150, e=2.0); bar(.50, .88, -.020, -.020, .014, .014, .014, .014, e=2.0); bar(.57, .76, -.020, -.020, .026, .026, .025, .025, 'wood', 3.0); tip = 1.00, .014
    elif weapon == 'rifle':
        bar(0, .22, -.040, -.008, .017, .056, .016, .028, 'wood'); bar(.20, .50, 0, 0, .020, .035, .020, .032); post(.285, -.02, -.12, .035, .013, .019); post(.41, -.02, -.17, -.045, .014, .030)
        bar(.48, .70, -.004, -.004, .023, .026, .019, .021, 'wood'); bar(.68, 1.02, .008, .008, .012, .012, .012, .012, e=2.0); bar(.98, 1.04, .008, .008, .017, .017, .017, .017, e=2.0)
        bar(.24, .46, .062, .062, .020, .020, .020, .020, e=2.0); bar(.42, .47, .062, .062, .026, .026, .026, .026, e=2.0); post(.30, .05, .02, 0, .008, .012); post(.40, .05, .02, 0, .008, .012); tip = 1.04, .008
    return T, G, B + fw * tip[0] + up * tip[1]


class AimMH(StreetMH):
    def __init__(self, outfit, weapon='pistol', view=4):
        """view: 0 from behind, 1 the next of the 16 views; there the long guns point lower (owner)"""
        StreetMH.__init__(self, outfit, 0.0, mode='aim')
        self.H.weapon = None; self.H.gun = False; shoulders(self.H, weapon); self.H.aim_gun = weapon; self.weapon = weapon
        self.low = self.H.aim_low = LOW.get(view, 0) if weapon in ('shotgun', 'rifle') else 0
        self.key = 'aim%s%g' % (weapon, self.low) + self.key

    def build(self):
        StreetMH.build(self)
        T, G, self.tip = gun(self.weapon, self.low, getattr(self.H, 'aim_g', None)); T = np.array(T, np.float32)
        n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        self.tris = np.concatenate([self.tris, T]); self.tags = np.concatenate([self.tags, np.array(G)])
        self.vn = np.concatenate([self.vn, np.repeat(n[:, None], 3, 1).astype(np.float32)]); self.fn = np.concatenate([self.fn, n.astype(self.fn.dtype)])

    def shade(self, p, n, view, tag, ao):
        rgb = StreetMH.shade(self, p, n, view, tag, ao)
        rgb[tag == 'gun'] = (.075, .078, .085); rgb[tag == 'wood'] = (.235, .105, .045)
        return rgb


if __name__ == '__main__':                              # the barrel ends for game.c (flash_at_gun): ahead, to the right, up, in 1/256 m
    for w, d in [(w, d) for w in GUNS for d in ((4, 1, 0) if w in ('shotgun', 'rifle') else (4,))]:
        m = AimMH('player', w, d); m.build(); print(w, 'view', d, [round(float(v) * 256) for v in (m.tip[0], -m.tip[1], m.tip[2])], 'hands off by %.3f m' % m.H.aim_miss)
