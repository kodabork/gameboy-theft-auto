# The club dancers' routines, choreographed move by move -> tools/dance_loops.json, read by tools/mh_dance.py.
#   python3 tools/dance_steps.py tools/dance_loops.json
# A routine is an eight-count: keys on the beat for the feet, the weight, the turn and the two arms. The rest of a dancer's line follows from
# the weight: the hip goes out and up over the standing leg, the free knee gives and its heel comes up, ribs and shoulders answer against the
# hips a little later, arms and then head later still. Between keys the moves arrive and settle (no overshoot), so the beat can be seen.
# Axes: x to the front, y to the dancer's left, z up; metres.
import json
import sys
import numpy as np
PER_BEAT, BEATS = 12, 8
NAMES = ['Hips', 'Spine', 'Spine1', 'Neck', 'Head', 'LeftUpLeg', 'LeftLeg', 'LeftFoot', 'LeftToeBase', 'RightUpLeg', 'RightLeg', 'RightFoot', 'RightToeBase',
         'LeftArm', 'LeftForeArm', 'LeftHand', 'RightArm', 'RightForeArm', 'RightHand']
# the hand from the shoulder: outwards, forwards, up; and where the elbow points
ARM = dict(hip=((.01, .03, -.36), (1, -.5, 0)), low=((.17, .10, -.43), (.6, -.8, 0)), side=((.46, .12, -.02), (.3, -.4, -1)), open=((.42, .14, -.22), (.4, -.6, -.6)), up=((.05, .08, .45), (1, .1, 0)),
           point=((.33, .12, .37), (.5, .2, -.8)), cross=((-.24, .24, -.24), (.8, .2, -.6)), chest=((-.10, .28, -.06), (1, .1, -.3)), hair=((-.02, -.02, .22), (1, .3, .1)))
# beat: value, each
ROUTINES = [
    dict(name='salsa', feet=[(0, .02, -.22), (1, .22, -.22), (2, .22, .00), (3, .40, .00), (4, .40, .17), (5, .40, -.04), (6, .18, -.04), (7, .18, -.22)],
         weight=[(0, -1), (1, 1), (2, -1), (3, 1), (4, 1.15), (5, -1), (6, 1), (7, -1)], dip=[(0, .035), (1, .01), (2, .02), (3, .0), (3.5, .0), (4, .035), (5, .01), (6, .02), (7, .0), (7.5, .0)],
         turn=[(0, -.30), (1, .10), (2, .28), (3, .34), (4, .30), (5, -.10), (6, -.28), (7, -.34)], rise=[(0, 0)],
         left=[(0, 'hip'), (1, 'open'), (2, 'side'), (3.2, 'up'), (4.3, 'up'), (5.3, 'side'), (6.4, 'hip'), (7, 'hip')], right=[(0.3, 'up'), (1.3, 'side'), (2.4, 'hip'), (3, 'hip'), (4, 'hip'), (5, 'open'), (6, 'side'), (7.2, 'up')]),
    dict(name='disco', feet=[(0, .19, -.19), (2, .19, -.19), (3, .19, -.05), (4, .19, -.19), (6, .19, -.19), (7, .05, -.19)],
         weight=[(0, 1.2), (1, .5), (1.5, 1.2), (2.2, -1), (3, .9), (4, -1.2), (5, -.5), (5.5, -1.2), (6.2, 1), (7, -.9)], dip=[(0, 0), (1, .03), (1.5, .0), (2.2, .05), (3, .02), (4, 0), (5, .03), (5.5, 0), (6.2, .05), (7, .02)],
         turn=[(0, -.25), (1.5, -.25), (2.3, .35), (3, .15), (4, .25), (5.5, .25), (6.3, -.35), (7, -.15)], rise=[(0, 0)],
         left=[(0, 'hip'), (2.6, 'hip'), (3.2, 'open'), (4, 'point'), (5.5, 'point'), (6.3, 'cross'), (7.2, 'hip')], right=[(0, 'point'), (1.5, 'point'), (2.3, 'cross'), (3.2, 'hip'), (6.6, 'hip'), (7.2, 'open')]),
    dict(name='jazz', feet=[(0, .07, -.46), (.6, .07, -.46), (1, .10, -.12), (2, .46, -.07), (2.6, .46, -.07), (3, .12, -.10), (4, .16, -.16), (4.6, .10, -.08), (6.6, .08, -.08), (7.3, .10, -.14)],
         weight=[(0, 1), (.6, 1), (1, -.3), (2, -1), (2.6, -1), (3, .3), (4, -1.1), (4.7, 0), (6.5, 0), (7.2, 1.2)], dip=[(0, .0), (1, .03), (2, 0), (3, .03), (4, .06), (4.8, -.0), (6.5, .0), (7.2, .04)],
         turn=[(0, -.25), (.6, -.22), (2, .25), (2.6, .22), (4, -.45), (4.4, -.40), (6.9, 2 * np.pi + .05), (7.3, 2 * np.pi)], spin=1, rise=[(0, 0), (4, 0), (4.8, 1), (6.4, 1), (7.1, 0)],
         left=[(0, 'up'), (.6, 'up'), (1.3, 'side'), (2, 'side'), (2.6, 'side'), (4, 'side'), (4.9, 'chest'), (5.6, 'up'), (6.5, 'up'), (7.3, 'open')],
         right=[(0, 'side'), (.6, 'side'), (1.3, 'side'), (2, 'up'), (2.6, 'up'), (3.3, 'side'), (4, 'chest'), (4.9, 'chest'), (5.6, 'up'), (6.5, 'up'), (7.3, 'hip')])]


def track(keys, late=0., whole=0.):
    """a closed curve through the keys that never overshoots: it arrives, settles and leaves again"""
    t = np.array([k[0] for k in keys], float); v = np.array([np.atleast_1d(np.array(k[1:], float).squeeze()) for k in keys]); n = len(t)
    T = np.concatenate([t - BEATS, t, t + BEATS]); W = np.concatenate([v - whole, v, v + whole]); h = np.diff(T)[:, None]; d = np.diff(W, axis=0) / h; m = np.zeros_like(W)
    a, b, h0, h1 = d[:-1], d[1:], h[:-1], h[1:]; p = 2 * h1 + h0; q = h1 + 2 * h0
    with np.errstate(divide='ignore', invalid='ignore'): g = (p + q) / (p / a + q / b)
    m[1:-1] = np.where(a * b > 0, g, 0)
    x = np.arange(BEATS * PER_BEAT) / PER_BEAT - late; i = np.clip(np.searchsorted(T, x, 'right') - 1, 0, 3 * n - 2); s = ((x - T[i]) / h[i, 0])[:, None]
    return (1 + 2 * s) * (1 - s) ** 2 * W[i] + s * (1 - s) ** 2 * h[i] * m[i] + s * s * (3 - 2 * s) * W[i + 1] + s * s * (s - 1) * h[i] * m[i + 1]


def soft(v, r=1.1, turn=0.):
    """round the corners: a short bell over time, closed like the loop"""
    k = np.exp(-.5 * (np.arange(-4, 5) / r) ** 2); k /= k.sum(); n = len(v); full = np.concatenate([v[-4:] - turn, v, v[:4] + turn]); return sum(w * full[i:i + n] for i, w in enumerate(k))


def unit(v): return v / np.linalg.norm(v, axis=-1, keepdims=True)


def bend(a, b, l1, l2, pole, most):
    """the middle joint of a limb from a to b; b comes back in reach"""
    d = b - a; L = np.linalg.norm(d, axis=1, keepdims=True); n = d / L; L = np.clip(L, abs(l1 - l2) + .05, (l1 + l2) * most); x = (l1 * l1 - l2 * l2 + L * L) / (2 * L)
    p = unit(pole - n * (pole * n).sum(1, keepdims=True)); return a + n * x + p * np.sqrt(np.maximum(l1 * l1 - x * x, 0)), a + n * L


def routine(r):
    full = 2 * np.pi if r.get('spin') else 0.; N = BEATS * PER_BEAT; X = {}; col = lambda *c: np.stack(np.broadcast_arrays(*c, np.zeros(N))[:-1], -1)
    yaw = soft(track(r['turn'], 0, full), 1.3, full)[:, 0]; feet = soft(track(r['feet'])); w = soft(track(r['weight']))[:, 0]; dip = soft(track(r['dip']))[:, 0]; rise = soft(track(r['rise']))[:, 0]
    late = soft(track(r['weight'], .22))[:, 0]; later = soft(track(r['weight'], .40))[:, 0]; s = np.clip((1 + w) / 2, 0, 1); push = .060 * w
    mid = feet[:, 0] * (.14 + .72 * s) + feet[:, 1] * (.86 - .72 * s); px = mid + push
    speed = np.abs(np.roll(feet, -1, 0) - np.roll(feet, 1, 0)) * 126 / 60 * PER_BEAT / 2
    heel = np.stack([np.clip(1 - s * 1.5, 0, 1), np.clip(1 - (1 - s) * 1.5, 0, 1)], 1) * .075; heel = np.maximum(heel, rise[:, None] * .085); lift = soft(np.minimum(speed * .05, .05))
    pz = .966 - dip - .010 * (1 - np.abs(np.clip(w, -1, 1))) * (1 - rise) + .085 * rise; P = X['Hips'] = col(.012 * np.sin(np.pi * late / 2), px, pz)
    twist = .16 * w; roll = .20 * w; u = unit(col(-np.sin(twist), np.cos(twist), roll)); X['LeftUpLeg'], X['RightUpLeg'] = (P + q * .09 * u - (0, 0, .045) for q in (1, -1))
    for i, (side, q) in enumerate((('Left', 1), ('Right', -1))):
        free = np.clip(1 - 1.4 * (s if q > 0 else 1 - s), 0, 1); a = col(.02 + .035 * free * (1 - rise), feet[:, i], .09 + heel[:, i] + lift[:, i])
        out = np.clip((np.abs(feet[:, i] - feet[:, 1 - i]) - .28) / .15, 0, 1)                    # a leg put out to the side: long, toes pointed
        pole = col(1., q * (.30 * (1 - free) - .18 * free + .5 * out), 0.)
        knee, ank = bend(X[side + 'UpLeg'], a, .43, .415, pole, .992); X[side + 'Leg'], X[side + 'Foot'] = knee, ank; X[side + 'ToeBase'] = ank + col(np.sqrt(.17 ** 2 - (heel[:, i] * 1.1) ** 2), 0., -.05 - heel[:, i] - lift[:, i] * .6)
    cy = px - .030 * late - push * .55; lean = -.10 * late * .6      # ribs over the middle, shoulders against the hips
    X['Spine'] = col(.0, px - push * .35, pz + .18); ch = col(-.006, cy, pz + .355); high = unit(col(-.02, lean * .35, 1.)); X['Spine1'] = ch; X['Neck'] = ch + high * .175; base = ch + high * .105
    ct = -.20 * late; sh = unit(col(-np.sin(ct), np.cos(ct), -.13 * late)); fw = unit(np.cross(sh, high))
    X['Head'] = X['Neck'] + unit(col(.10, .10 * later, 1.)) * .17
    for side, q, key in (('Left', 1, 'left'), ('Right', -1, 'right')):
        at = lambda j, late: soft(track([(b,) + tuple(ARM[n][j]) for b, n in r[key]], late), 1.6)
        ha, po = at(0, .18), at(1, .05); a = base + q * .18 * sh; X[side + 'Arm'] = a; breathe = .018 * np.sin(np.arange(N) / PER_BEAT * np.pi + q)
        tip = a + sh * (q * ha[:, :1]) + fw * ha[:, 1:2] + high * (ha[:, 2:] + breathe[:, None]); onhip = np.exp(-(np.linalg.norm(ha - ARM['hip'][0], axis=1) / .10) ** 2)[:, None]
        tip = tip * (1 - onhip) + onhip * (P + col(-.005, q * .185, .07 + q * .07 * w))
        X[side + 'ForeArm'], X[side + 'Hand'] = bend(a, tip, .28, .25, sh * (q * po[:, :1]) + fw * po[:, 1:2] + high * po[:, 2:], .975)
    F = np.stack([X[n] for n in NAMES], 1); off = F[:, 0, :2].copy(); F[..., :2] -= off[:, None]; c, n = np.cos(yaw), np.sin(yaw); H = np.stack([off[:, 0] * c - off[:, 1] * n, off[:, 0] * n + off[:, 1] * c], 1)
    if not full: H[:, 1] = off[:, 1]
    return dict(beats=BEATS, yaw=np.round(yaw, 3).tolist(), at=np.round(H - (H.max(0) + H.min(0)) / 2, 3).tolist(), frames=np.round(F, 3).tolist())


if __name__ == '__main__':
    json.dump(dict(joints=NAMES, clips=[routine(r) for r in ROUTINES]), open(sys.argv[1], 'w'), separators=(',', ':'))
