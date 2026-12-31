# The player's run (v3.14, owner: "make it look more natural"). Its own file so that the renders of everybody else
# (cached by the hash of their sources) stay as they are.
# One stride = two steps, 16 pictures, starting when the left foot lands. Angles follow measurements of people running
# at about 5 m/s: a third of the stride on the ground, the knee gives and then straightens at push-off, a short float,
# the heel comes up to the seat, the thigh drives forward. Hips and shoulders turn against each other, the elbows stay
# bent near 90 degrees and swing from behind the ribs to the chest, the head keeps looking ahead.
import os
import sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mh_pose
from mh_pose import BONES, SK, WT, axis_rot
from mh_street import StreetMH

STRIDE = 3.2                      # metres on the ground per 16 pictures (game.c walk(): the running divisor)
#          land      mid-stance      push off  heel up             knee drive             reach
THIGH = (  30,  24,  13,  -3, -20, -27, -25, -13,   5,  24,  40,  50,  53,  49,  42,  35)    # from straight down, forward +
KNEE  = (  18,  34,  40,  32,  17,  19,  46,  82, 106, 114, 104,  83,  57,  35,  20,  13)
FOOT  = (  98,  90,  90,  82,  56,  27,   5, -14,  -8,  12,  36,  60,  78,  90,  98, 100)    # 90 = level, less = toes down
PLANT = {0: .33, 1: .13, 2: -.07, 3: -.265, 4: -.44}   # where the standing ankle is, from the hip: 1/16 stride a picture

SOLE = (.015, .015, .015, .015, .015, .048, .108, .070)      # the lower shoe's height, twice a stride: down, and the float

def reach(x, z):
    """thigh and knee angles that put the ankle x in front of and z below the hip"""
    a, b = .43, .415
    d = min(np.hypot(x, z), a + b - .002)
    return (np.arctan2(x, z) + np.arccos((a * a + d * d - b * b) / (2 * a * d)),
            np.pi - np.arccos((a * a + b * b - d * d) / (2 * a * b)))

def curve(vals, t):
    """periodic cubic (Catmull-Rom) through evenly spaced values"""
    v = np.asarray(vals, float); n = len(v)
    x = (t % 1.0) * n; i = int(np.floor(x)); f = x - i
    a, b, c, d = v[(i - 1) % n], v[i % n], v[(i + 1) % n], v[(i + 2) % n]
    return b + .5 * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)))

def wave(t, peak): return np.cos(2 * np.pi * (t - peak))

def run_skeleton(H, phase):
    """replace the joints of a sprites_people.Human by this run"""
    t0 = phase / (2 * np.pi)
    V = lambda x, y, z: np.array((x, y, z), float)
    hipyaw = np.radians(9) * wave(t0, .80)              # + = left hip forward, with the left knee
    shyaw = -np.radians(18) * wave(t0, .78)             # the shoulders answer
    lean = np.radians(9.5) + np.radians(1.5) * np.cos(4 * np.pi * (t0 - .30))
    sway = .020 * wave(t0, .14)                         # over the foot that carries him
    roll = .021 * wave(t0, .16)                         # and that hip is the higher one
    legs = []
    hz = .872 - .055 * np.cos(4 * np.pi * (t0 - .11))   # lowest as the knee gives, highest in the float
    for sg in (1, -1):
        t = t0 if sg > 0 else t0 + .5
        th, kn, fa = (np.radians(curve(c, t)) for c in (THIGH, KNEE, FOOT))
        inward = -.055 + .045 * wave(t, .70)            # the feet land close to one line
        i = int(round((t % 1.0) * 16)) % 16
        drop = hz - .045 + sg * roll                    # hip above the road
        low = lambda f: max(np.cos(f) * .17 + .05, -np.cos(f) * .05 + .045) - .015     # ankle above the lowest point of the foot
        if i in PLANT: th, kn = reach(PLANT[i], drop - low(fa))
        else:                                           # the swinging foot stays clear of the road
            while drop - .43 * np.cos(th) - .415 * np.cos(th - kn) - low(fa) < .025: kn += .02; th += .01
        hip = V(sg * .098 * np.sin(hipyaw), sg * .098 * np.cos(hipyaw), -.045 + sg * roll)
        knee = hip + V(np.sin(th), sg * inward, -np.cos(th)) * .43
        ankle = knee + V(np.sin(th - kn), sg * inward, -np.cos(th - kn)) * .415
        fd = V(np.sin(fa), 0, -np.cos(fa))
        legs.append([hip, knee, ankle, ankle - fd * .05 + V(0, 0, -.045), ankle + fd * .17 + V(0, 0, -.05)])
    P = V(0, sway, hz)
    c, s = np.cos(lean), np.sin(lean)
    def up(v): return V(v[0] * c + v[2] * s, v[1] - sway * .7 * v[2] / .7, -v[0] * s + v[2] * c) + P
    J = H.J
    J['pelvis'] = P.copy()
    for k, x, z in (('waist', .005, .18), ('chest', .01, .355), ('neck0', 0, .53), ('neck1', .03, .60), ('head', .03, .70)):
        J[k] = up(V(x, 0, z))
    arms = []
    for sg in (1, -1):
        t = t0 if sg > 0 else t0 + .5
        w = wave(t, .28)                                # forward with the other knee
        fwd = np.radians(-14 + 41 * w)
        out = .28 + .13 * max(0., -w)
        bend = np.radians(92 + 14 * w + 8 * max(0., -w))
        sh = up(V(-.19 * sg * np.sin(-shyaw), sg * .19 * np.cos(shyaw), .455 - sg * roll * .8))
        ud = V(np.sin(fwd) * np.cos(out), sg * np.sin(out), -np.cos(fwd) * np.cos(out))
        fa = fwd + bend
        fd = V(np.sin(fa), -sg * (.10 + .26 * max(0., w)), -np.cos(fa)); fd /= np.linalg.norm(fd)
        el = sh + ud * .28; wr = el + fd * .25
        arms.append((sh, el, wr, wr + fd * .05))
    H.hz = hz
    H.legs = [[v + P for v in l] for l in legs]
    H.arms = arms
    H.twist = hipyaw
    H.run_yaw = shyaw
    H.run_sole = curve(SOLE, t0 * 2)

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
def pose(P, H, H0):
    Q, (R, h0, h1) = _pose(P, H, H0)
    yaw = getattr(H, 'run_yaw', None)
    if yaw is None: return Q, (R, h0, h1)
    dz = H.run_sole - Q[_shoes, 2].min()                # this body's legs are not quite the skeleton's: set him down again
    Q[:, 2] += dz; h1 = h1 + np.array((0, 0, dz))
    pivot = Q[_hw > .5].mean(0)                         # turn the head back to where he is going
    a = -yaw * .85 * _hw
    x, y = (Q[:, :2] - pivot[:2]).T
    Q[:, 0] = pivot[0] + x * np.cos(a) - y * np.sin(a)
    Q[:, 1] = pivot[1] + x * np.sin(a) + y * np.cos(a)
    T = axis_rot((0, 0, 1), -yaw * .85)
    return Q, (T @ R, h0, pivot + T @ (h1 - pivot))
mh_pose.pose = pose

class RunMH(StreetMH):
    def __init__(self, outfit, phase=0.0, mode='run'):
        StreetMH.__init__(self, outfit, phase, mode='run')
        run_skeleton(self.H, phase)
        self.key = 'run' + self.key
