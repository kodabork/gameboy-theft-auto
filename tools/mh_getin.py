# Getting into a car, and drivers pulled out of it (v3.18): Niko and the twelve people of the street, posed by hand on the
# MakeHuman skeleton. One view is enough: the camera stands beside the car's tail (car_doors.py VIEW); at the other door
# everything is mirrored. Axes as the car's: x ahead, y to its left, z up; the door is on the left, so whoever stands in front of
# it is at y > 0 and looks along -y. Two places: STAND, the ground beside the door (car_doors.py 'stand'), and SEAT, the cushion
# ('sit'); each car has its own, and game.c puts the pictures there.
import os
import sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mh_pose import axis_rot
from mh_street import StreetMH
from mh_getin_names import DRIVER, NIKO, WHO

V = lambda *a: np.array(a, float)
unit = lambda v: v / np.linalg.norm(v)
STAND, SEAT = 0, 1
# hips: where (x, y, z), which way they face (degrees to the left of the car's nose); back: leaning forwards, sideways (to his
# left), twist of the shoulders (to the left); head: nod; feet and hands: left, right (x, y, z of ankle / hand)
POSES = {
    # Niko outside
    'handle': (STAND, dict(hips=(.00, .00, .92), face=-90, back=(8, 0, 12), head=8, feet=((.10, -.06, .09), (-.12, .10, .09)), hands=((.20, .05, .86), (-.16, -.44, .95)))),
    'open':   (STAND, dict(hips=(-.10, .10, .90), face=-78, back=(2, -4, 22), head=4, feet=((.05, -.02, .09), (-.24, .22, .09)), hands=((.20, .05, .90), (.12, -.20, 1.00)))),
    'grab':   (STAND, dict(hips=(-.04, .00, .86), face=-80, back=(34, 0, 0), head=-8, feet=((.12, -.14, .09), (-.16, .24, .10)), hands=((.06, -.66, 1.00), (-.14, -.64, .98)))),
    'pull':   (STAND, dict(hips=(-.10, .18, .86), face=-95, back=(-8, 8, 34), head=10, feet=((.10, -.04, .09), (-.26, .40, .09)), hands=((.02, -.30, 1.02), (-.20, -.18, .98)))),
    'step':   (STAND, dict(hips=(.00, -.16, .82), face=-40, back=(36, 16, -10), head=-4, feet=((-.06, .08, .09), (.22, -.52, .36)), hands=((.34, .02, 1.02), (.22, -.52, .98)))),
    # Niko inside
    'lower':  (SEAT, dict(hips=(.02, .10, .10), face=10, back=(24, 14, 10), head=6, feet=((.34, .46, -.36), (.66, .00, -.28)), hands=((.40, .30, .42), (.46, -.04, .44)))),
    'sit':    (SEAT, dict(hips=(.00, .00, .08), face=0, back=(-10, 0, 0), head=6, feet=((.74, .10, -.28), (.74, -.10, -.28)), hands=((.48, .15, .42), (.48, -.15, .42)))),
    # the driver
    'drive':  (SEAT, dict(hips=(.00, .00, .08), face=0, back=(-10, 0, 0), head=4, feet=((.74, .10, -.28), (.74, -.10, -.28)), hands=((.48, .15, .42), (.48, -.15, .42)))),
    # whoever sits in the other front seat, hands in the lap (v3.19)
    'ride':   (SEAT, dict(hips=(.00, .00, .08), face=6, back=(-12, 0, 0), head=8, feet=((.72, .11, -.28), (.74, -.09, -.28)), hands=((.30, .14, .24), (.32, -.10, .24)))),
    'dragged': (SEAT, dict(hips=(.00, .34, .06), face=40, back=(10, 46, 20), head=-10, feet=((.46, .30, -.34), (.56, .02, -.26)), hands=((-.04, 1.00, .18), (.36, .74, .40)))),
    'fall':   (STAND, dict(hips=(-.95, .40, .52), face=150, back=(52, 0, 0), head=-16, feet=((-.67, .00, .10), (-.59, .38, .10)), hands=((-1.43, .60, .06), (-1.39, .24, .12)))),
}


def solve(a, b, la, lb, pole):
    """knee or elbow between a and b"""
    d = b - a; L = np.linalg.norm(d); u = d / L
    if L > la + lb - .004: L = la + lb - .004; b = a + u * L
    c = np.clip((la * la + L * L - lb * lb) / (2 * la * L), -1, 1); pole = pole - (pole @ u) * u; pole = unit(pole)
    return a + u * la * c + pole * la * np.sqrt(1 - c * c), b


def take(H, p):
    """the game skeleton H (facing x, standing at the origin) in pose p"""
    J = H.J; p0 = J['pelvis'].copy(); r = np.radians; n = np.linalg.norm
    face = axis_rot((0, 0, 1), r(p['face'])); lean, side, twist = p['back']; hips = V(*p['hips'])
    at = lambda v: hips + face @ v
    back = lambda k: axis_rot((0, 0, 1), r(twist) * k) @ axis_rot((1, 0, 0), -r(side) * k) @ axis_rot((0, 1, 0), r(lean) * k)
    pts = {b: J[b] - p0 for b in ('waist', 'chest', 'neck0', 'neck1', 'head')}
    hipw = [l[0] - p0 for l in H.legs]; arms = [[q - p0 for q in a] for a in H.arms]; legs = H.legs
    la, lb = n(legs[0][1] - legs[0][0]), n(legs[0][2] - legs[0][1]); ua, ub = n(H.arms[0][1] - H.arms[0][0]), n(H.arms[0][2] - H.arms[0][1]); hand = n(H.arms[0][3] - H.arms[0][2])
    J['pelvis'] = hips; J['waist'] = at(back(.45) @ pts['waist']); J['chest'] = at(back(.9) @ pts['chest']); J['neck0'] = at(back(1) @ pts['neck0'])
    nod = axis_rot((0, 1, 0), r(p['head'])) @ back(.45)
    for b in ('neck1', 'head'): J[b] = J['neck0'] + face @ nod @ (pts[b] - pts['neck0'])
    fwd = face @ V(1, 0, 0); out = []
    for h in hipw:
        s = 0 if h[1] > 0 else 1; sg = 1 - 2 * s; hip = at(h); an = V(*p['feet'][s]); knee, an = solve(hip, an, la, lb, fwd + V(0, 0, .25) + face @ V(0, .18 * sg, 0))
        toe = unit(V(fwd[0], fwd[1], 0)); out.append([hip, knee, an, an - toe * .05 - V(0, 0, .045), an + toe * .17 - V(0, 0, .05)])
    H.legs = out; out = []
    for a in arms:
        s = 0 if a[0][1] > 0 else 1; sg = 1 - 2 * s; sh = at(back(1) @ a[0]); wr = V(*p['hands'][s])
        el, wr = solve(sh, wr, ua, ub, face @ V(-.35, .45 * sg, -1)); out.append((sh, el, wr, wr + unit(wr - el) * hand))
    H.arms = out


class GetinMH(StreetMH):
    def __init__(self, outfit, name):
        StreetMH.__init__(self, outfit, 0.0, mode='idle'); self.H.weapon = None; self.H.gun = False
        where, p = POSES[name]; self.getin = p; take(self.H, p); self.key = 'getin%r' % (sorted(p.items()),) + self.key


def pictures(outfit):
    names = NIKO if outfit == 'player' else DRIVER
    return [(n, GetinMH(outfit, n)) for n in names]


METRES = .034                                  # a pixel, as the cars' nearest pictures


if __name__ == '__main__':                     # art/doors/people.npz (checked in): WHO_POSE = red, green, blue, 1 solid or 2 shadow; _at: from the place
    from frame_render import run_all
    jobs = [(o, n, m) for o in WHO for n, m in pictures(o)]; os.makedirs('build/cache', exist_ok=True); out = {}
    done = run_all([(m, (np.radians(33.75), np.radians(19), METRES, 80, 70, 34), dict(shadow=True, ss=4, outline=False)) for _, _, m in jobs], 'build/cache', procs=2)
    for (o, n, _), (rgb, a, sh, ox, oy, _) in zip(jobs, done):
        a, sh = a > .5, (sh > .5) & (POSES[n][0] == STAND); s = np.pad(sh, 1).astype(int)
        sh |= s[:-2, 1:-1] + s[2:, 1:-1] + s[1:-1, :-2] + s[1:-1, 2:] >= 3
        out[o + '_' + n] = np.dstack([np.where(a[..., None], np.clip(rgb, 0, 1) * 255, 0), np.where(a, 1, np.where(sh, 2, 0))]).round().astype('u1'); out[o + '_' + n + '_at'] = np.array((ox, oy), '<i2')
    np.savez_compressed(sys.argv[1] if len(sys.argv) > 1 else 'art/doors/people.npz', **out)
    print(len(out) // 2, 'pictures')
