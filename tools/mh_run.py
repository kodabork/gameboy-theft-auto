# The player's run (v3.16.1, owner: "way too stiff"): a recording of a real person. Its own file so that the renders of
# everybody else (cached by the hash of their sources) stay as they are.
# tools/run_mocap.json is one stride, 16 moments from the left foot's landing on, out of the CMU Graphics Lab motion capture
# database (mocap.cs.cmu.edu, free for any use; made with funding from NSF EIA-0196217), cut by tools/mocap_run.py. Its
# bones' directions, the turning of hips and shoulders, the lean and the bounce go onto Niko's skeleton here.
import json
import os
import sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mh_pose
from mh_pose import BONES, WT, axis_rot
from mh_street import StreetMH

CLIP = json.load(open(os.environ.get('RUN_CLIP', os.path.join(HERE, 'run_mocap.json'))))
X = np.array(CLIP['frames']); AT = {n: X[:, i] for i, n in enumerate(CLIP['joints'])}      # ahead, left, up; metres
STRIDE = 2.85                     # metres on the ground per 16 pictures (game.c walk(): the running divisor), measured on Niko's feet
# Ahead and up he moves as recorded. Sideways he does not: the runner splays his knees, tips his hips and rocks, which from
# behind, where you see Niko, looked wrong (owner: "knees bulge out", "too much side to side sway").
ROCK, TIP = .2, .25               # what is left of the trunk's rocking and of the tipping of hips and shoulders
# He also leaned 17 degrees and kept his elbows behind his back all the time (a football player). Same swing, moved forward.
# The faster he goes the further he leans and the wider his arms swing (owner): three sets of pictures, jog to sprint.
# Only seen from behind: from the side that much lean looked like a cartoon ninja, so those views stay as in the jog (owner).
SHARE = {0: 1., 1: 1., 2: .5}     # how much of it a view gets (0 from behind, 4 the side, of 16), the others none
LEAN = (6, -2, -10)               # degrees taken off the lean
SWING = (.95, 1.1, 1.3)           # share of the upper arm's swing
# The camera stands behind and above him, where a lean can't be seen: what he loses in height he gains going up the picture.
# So in the views from behind that gain is taken away (DIP, by how much), and the elbows come out.
DIP = (0, .55, 1.)
ELBOWS = (.17, .24, .33)          # how far they stand out
ARM, BEND = -18, (95, .6)         # the middle of that swing (+ = forward); elbow: middle and share
# how high the lower shoe is, twice a stride: what gives his hips the height they have in the recording
SOLE = (.045, .015, .012, .012, .015, .090, .135, .100)
unit = lambda v: v / np.linalg.norm(v)


def _feet():
    """per moment: how far each foot points down from level"""
    pitch = {}
    for s in ('Left', 'Right'):
        d = AT[s + 'ToeBase'] - AT[s + 'Foot']; a = np.arctan2(-d[:, 2], np.hypot(d[:, 0], d[:, 1]))
        stand = np.argsort(AT[s + 'Foot'][:, 2])[:3]; pitch[s] = a - np.median(a[stand])
    return pitch
PITCH = _feet()


def _arms():
    u, e = {}, {}                                         # u without the middle
    for s in ('Left', 'Right'):
        a, b = (AT[s + 'ForeArm'] - AT[s + 'Arm']), (AT[s + 'Hand'] - AT[s + 'ForeArm'])
        a, b = (np.unwrap(np.arctan2(v[:, 0], -v[:, 2])) for v in (a, b)); b = (b - a) % (2 * np.pi)
        u[s] = a - a.mean(); e[s] = np.radians(BEND[0]) + (b - b.mean()) * BEND[1]
    return u, e
UPPER, ELBOW = _arms()


def run_skeleton(H, i, fast=0, share=1.):
    lean, swing, elbows = (T[0] + (T[fast] - T[0]) * share for T in (LEAN, SWING, ELBOWS))
    """replace the joints of a sprites_people.Human by moment i of the recording"""
    V = lambda x, y, z: np.array((x, y, z), float)
    at = lambda n: AT[n][i]
    def across(a, b, more):                              # the line between two joints, left to right: turn and tilt
        d = at(a) - at(b); return np.arctan2(d[0], d[1]) * more, np.arctan2(d[2], np.hypot(d[0], d[1])) * TIP
    def aside(v, y):                                     # the same direction seen from the side, leaning y to the left
        y = np.clip(y, -.9, .9); q = np.hypot(v[0], v[2]); return V(v[0] / q * np.sqrt(1 - y * y), y, v[2] / q * np.sqrt(1 - y * y))
    hy, hr = across('LeftUpLeg', 'RightUpLeg', 1.4); sy, sr = across('LeftArm', 'RightArm', 1.)
    P = V(0, at('Hips')[1] * .5, at('Hips')[2])
    up = at('Neck') - at('Hips'); up[1] *= ROCK; a = np.radians(lean); up = unit(V(up[0] * np.cos(a) - up[2] * np.sin(a), up[1], up[2] * np.cos(a) + up[0] * np.sin(a))); f = unit(V(1, 0, 0) - up * up[0])
    J = H.J; J['pelvis'] = P.copy()
    for k, x, z in (('waist', .005, .18), ('chest', .01, .355), ('neck0', 0, .53), ('neck1', .03, .60)): J[k] = P + up * z + f * x
    nod = at('Head') - at('Neck'); nod[1] *= ROCK; nod = unit(nod); J['head'] = J['neck0'] + unit(.5 * nod + .5 * up) * .17 + V(.035, 0, 0)
    side = lambda y, r: V(np.sin(y) * np.cos(r), np.cos(y) * np.cos(r), np.sin(r))
    H.legs, H.arms = [], []
    for sg, s in ((1, 'Left'), (-1, 'Right')):
        hip = P + sg * .098 * side(hy, hr) - V(0, 0, .045)
        knee = hip + aside(at(s + 'Leg') - at(s + 'UpLeg'), -.05 * sg) * .43          # knees under the hips, the feet closer to one line
        ankle = knee + aside(at(s + 'Foot') - at(s + 'Leg'), -.07 * sg) * .415
        p = PITCH[s][i]; fd = V(np.cos(p), 0, -np.sin(p)); dn = V(-np.sin(p), 0, -np.cos(p))
        H.legs.append([hip, knee, ankle, ankle - fd * .05 + dn * .045, ankle + fd * .17 + dn * .05])
        sh = P + up * .455 + sg * .19 * side(sy, sr)
        ua = np.radians(ARM) + UPPER[s][i] * swing; fa = ua + ELBOW[s][i]
        el = sh + aside(V(np.sin(ua), 0, -np.cos(ua)), elbows * sg) * .28            # elbows close to the ribs
        fd = aside(V(np.sin(fa), 0, -np.cos(fa)), -sg * (.08 + .20 * np.clip((ua + .6) / .9, 0, 1))); wr = el + fd * .25
        H.arms.append((sh, el, wr, wr + fd * .05))
    H.hz = P[2]; H.twist = -hy
    H.run_yaw = sy; H.run_sole = SOLE[i % 8]


# vertices carried by the head and, in part, by the neck
_hw = np.zeros(len(mh_pose.V0))
def _share(b):
    while b:
        if b == 'head': return 1.
        if b.startswith('neck0'): return .25 * int(b[-1])
        b = BONES[b]['parent']
    return 0.
for _b, _l in WT.items():
    if _b in BONES and _share(_b):
        for _i, _x in _l: _hw[_i] += _x * _share(_b)
_hw = np.clip(_hw / np.maximum(mh_pose._tot, 1e-9), 0, 1)

_shoes = mh_pose.REG == 'shoes'
_pose = mh_pose.pose
def _down(q, H):
    hip = H.J['pelvis']
    return np.clip((q[..., 2] - hip[2]) / .2, 0, 1) * (q[..., 0] - hip[0]) * H.run_dip * np.tan(np.radians(21))


def pose(P, H, H0):
    Q, (R, h0, h1) = _pose(P, H, H0)
    yaw = getattr(H, 'run_yaw', None)
    if yaw is None: return Q, (R, h0, h1)
    dz = H.run_sole - Q[_shoes, 2].min()                # this body's legs are not quite the recorded ones: set him down again
    H.run_up = dz; Q[:, 2] += dz; h1 = h1 + np.array((0, 0, dz))
    back = yaw * .9                                     # the head keeps looking where he runs (+ = to the left; the old run had the sign wrong and shook its head)
    pivot = Q[_hw > .5].mean(0)
    a = back * _hw
    x, y = (Q[:, :2] - pivot[:2]).T
    Q[:, 0] = pivot[0] + x * np.cos(a) - y * np.sin(a)
    Q[:, 1] = pivot[1] + x * np.sin(a) + y * np.cos(a)
    T = axis_rot((0, 0, 1), back); h1 = pivot + T @ (h1 - pivot)
    if H.run_dip:
        h1 = h1 - np.array((0, 0, _down(h1, H))); Q[:, 2] -= _down(Q, H)
    return Q, (T @ R, h0, h1)
mh_pose.pose = pose


class RunMH(StreetMH):
    def __init__(self, outfit, phase=0.0, mode='run', fast=0, view=4):
        share = SHARE.get(view, 0); fast = fast if share else 0
        StreetMH.__init__(self, outfit, phase, mode='run')
        run_skeleton(self.H, int(round(phase / (2 * np.pi) * 16)) % 16, fast, share)
        self.H.run_dip = DIP[fast] * share              # view: 0 from behind, of 16
        self.key = 'run%d_%g' % (fast, self.H.run_dip if fast else 0) + self.key; self.fast, self.at = fast, phase

    def build(self):
        """his hood (mh_street.py) lies as the head turns, and sank into the jacket when he leant far forward: here it sits on
        his back just as it does when he jogs"""
        StreetMH.build(self)
        if not self.fast: return
        jog = RunMH(self.name, self.at); jog.build()
        a, b = jog.tags == 'hood', self.tags == 'hood'; R0, R1 = _back(jog.H), _back(self.H); R = R1 @ R0.T
        T = (jog.tris[a] - jog.H.J['neck0'] - (0, 0, jog.H.run_up)) @ R.T + self.H.J['neck0'] + (0, 0, self.H.run_up)
        T[..., 2] -= _down(T, self.H)
        self.tris[b] = T; self.vn[b] = jog.vn[a] @ R.T; self.fn[b] = jog.fn[a] @ R.T


def _back(H):
    up = unit(H.J['neck0'] - H.J['pelvis']); y = H.arms[0][0] - H.arms[1][0]; y = unit(y - up * (y @ up))
    return np.stack([np.cross(y, up), y, up], 1)
