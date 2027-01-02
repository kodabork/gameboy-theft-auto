# Cuts the club dancers' loops out of motion capture files (BVH) -> tools/dance_mocap.json, read by tools/mh_dance.py.
#   python3 -I tools/mocap_dance.py <folder with the .bvh files> tools/dance_mocap.json
# From the CMU Graphics Lab database (mocap.cs.cmu.edu, free for any use; made with funding from NSF EIA-0196217), BVH
# conversion at github.com/una-dinosauria/cmu-mocap: subject 55 take 2 (lambada), subject 15 take 4 (the twist).
# A loop is a whole number of beats at the club's 126 a minute; what start and end differ by is spread over the loop.
import json
import os
import sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mocap_run import load, KEEP, LEG

BEAT, PER_BEAT = 60 / 126, 12                # seconds; pictures a beat
# take, from, seconds, beats, more of the recorded sway, left and right arm, lead()
CLIPS = [('55_02', 14.0, 3.2, 8, .0, ('low', 'low'), (.35, .070, .020, 2, .030)), ('15_04', 119.2, 3.7, 8, 1.3, ('low', 'hip')),
         ('55_02', 11.2, 3.8, 8, .0, ('hip', 'low'), (.35, .040, .012, 1, .030))]
ARMS = dict(low=((-.03, .11, -.25), (.14, .15, -.41)), hip=((-.07, .21, -.19), (.05, .07, -.37)))      # elbow and hand from the shoulder (forwards, outwards, up): hands low and soft, or on the hip


def hips(B, more):
    """carry the recorded sway of the hips (against feet and shoulders) and their tilt further; knees follow, feet and shoulders stay"""
    I = KEEP.index; B = B.copy(); legs = [I(s + n) for s in ('Left', 'Right') for n in ('UpLeg', 'Leg', 'Foot')]
    d = B[:, 0, 1] - (B[:, I('LeftFoot'), 1] + B[:, I('RightFoot'), 1]) / 4 - (B[:, I('LeftArm'), 1] + B[:, I('RightArm'), 1]) / 4
    d = np.clip((d - d.mean()) * more, -.08, .08); up = (B[:, legs[0], 2] - B[:, legs[3], 2]) / 2; up = np.clip((up - up.mean()) * more * .5, -.025, .025)
    for j, w in ((0, 1.), (I('LowerBack'), .9), (I('Spine'), .5), (legs[0], 1.), (legs[3], 1.), (legs[1], .5), (legs[4], .5)): B[:, j, 1] += d * w
    B[:, legs[0], 2] += up; B[:, legs[3], 2] -= up
    return B


def arms(B, pose):
    """the hips do the dancing (owner): the arms keep a quiet pose and only give a little with the recorded movement"""
    I = KEEP.index; B = B.copy()
    for side, sg, k in (('Left', 1, pose[0]), ('Right', -1, pose[1])):
        sh = B[:, I(side + 'Arm')]
        for part, p in zip(('ForeArm', 'Hand'), ARMS[k]):
            q = I(side + part); d = B[:, q] - sh; B[:, q] = sh + np.array(p) * (1, sg, 1) + (d - d.mean(0)) * (.12 if k == 'low' else 0)
    return B


def lead(B, step, side, fore, cycle, tilt):
    """the hips lead (owner): a sway on the beat that the dancer's hips draw as an eight or a circle; the steps get smaller, the knees give,
    the shoulders stay quiet. step: part of the recorded steps that is left; side, fore: metres; cycle: beats for left and right; tilt: metres"""
    I = KEEP.index; B = B.copy(); a = np.arange(len(B)) / PER_BEAT / cycle * 2 * np.pi
    for s in ('Left', 'Right'):
        for j in ('Foot', 'ToeBase', 'ToeBase_end'): q = I(s + j); B[:, q] = B[:, q].mean(0) + (B[:, q] - B[:, q].mean(0)) * step
    dy = side * np.sin(a) * (1 if cycle > 1 else .8 + .2 * np.cos(a / 8)) + (0 if cycle > 1 else .035 * np.sin(a / 4)); dx = fore * (np.sin(2 * a) if cycle <= 2 else np.cos(a)); dz = -.018 - .012 * min(1, cycle / 2) ** 2 * np.cos(2 * a)
    for j, w in (('Hips', 1.), ('LowerBack', .9), ('Spine', .35), ('Spine1', -.12), ('Neck', -.15), ('LeftArm', -.15), ('RightArm', -.15), ('LeftForeArm', -.15), ('RightForeArm', -.15),
                 ('LeftHand', -.15), ('RightHand', -.15), ('Neck1', -.1), ('Head', -.05), ('Head_end', -.05)):
        q = I(j); B[:, q] += np.stack([dx * max(w, 0), dy * w, dz], -1)
    u = B[:, I('LeftUpLeg')] - B[:, I('RightUpLeg')]; u[:, 2] = u[:, 2] * .5 + 2 * tilt * np.sin(a); u /= np.linalg.norm(u, axis=1, keepdims=True); A, C = .43, .415      # the hip over the standing leg goes up
    for s, sg in (('Left', 1), ('Right', -1)):
        h = B[:, 0] + sg * .09 * u - (0, 0, .045); f = B[:, I(s + 'Foot')]; d = f - h; L = np.linalg.norm(d, axis=1, keepdims=True); n = d / L; L = np.minimum(L, (A + C) * .972); f = h + n * L
        x = (A * A - C * C + L * L) / (2 * L); b = np.array([1., .22 * sg, 0]) - n * (n @ np.array([1., .22 * sg, 0]))[:, None]; b /= np.linalg.norm(b, axis=1, keepdims=True)
        move = f - B[:, I(s + 'Foot')]; B[:, I(s + 'UpLeg')] = h; B[:, I(s + 'Leg')] = h + n * x + b * np.sqrt(np.maximum(A * A - x * x, 0)); B[:, I(s + 'Foot')] = f
        for j in ('ToeBase', 'ToeBase_end'): B[:, I(s + j)] += move
    return B


def flow(B, pose, cycle):
    """living arms, not waving ones: shoulders roll against the hips, elbow and then hand follow a little later each, a hand on the hip goes where the hip goes"""
    I = KEEP.index; B = B.copy(); c = max(cycle, 2); a = np.arange(len(B)) / PER_BEAT / c * 2 * np.pi; slow = np.arange(len(B)) / len(B) * 2 * np.pi; hip = B[:, 0] - B[:, 0].mean(0)
    for side, sg, k in (('Left', 1, pose[0]), ('Right', -1, pose[1])):
        sh, el, ha = (B[:, I(side + j)] for j in ('Arm', 'ForeArm', 'Hand')); roll = -.016 * sg * np.sin(a - .3); sh[:, 2] += roll; w = .75 + .25 * np.sin(slow + sg)
        if k == 'hip': ha += hip * (1, 1, .6); el += hip * (.5, .45, .3); el[:, 0] += .018 * np.sin(a - .8); el[:, 2] += roll + .012 * np.sin(a - .8)
        else:
            e, h = np.sin(a - .7) * w, np.sin(a - 1.5) * w                    # out on the side the hips leave, in again when they come
            el += np.stack([.030 * np.cos(a - .7) * w, sg * .018 - .030 * e, .010 * sg * e], -1); ha += np.stack([.055 * np.cos(a - 1.5) * w, sg * .030 - .055 * h, .035 - .040 * sg * h], -1)
    return B


def smooth(V, keep):
    """only the slow waves of a loop: it flows, and its end meets its start"""
    f = np.fft.rfft(V, axis=0); w = np.clip((keep + 2 - np.arange(len(f))) / 2, 0, 1); return np.fft.irfft(f * w.reshape((-1,) + (1,) * (V.ndim - 1)), len(V), axis=0)


def cut(path, t0, sec, beats, more, pose, led=None):
    names, P, dt = load(path); P = P[1:]; at = lambda n: P[:, names.index(n)]
    leg = np.median(np.linalg.norm(at('LeftUpLeg') - at('LeftLeg'), axis=1) + np.linalg.norm(at('LeftLeg') - at('LeftFoot'), axis=1))
    Q = np.stack([P[..., 2], P[..., 0], P[..., 1]], -1)[:, [names.index(k) for k in KEEP]] * (LEG / leg)
    a, n = int(t0 / dt), int(sec / dt); k = np.ones(7) / 7                                # a light smoothing: the camera shake of the markers
    Q = np.stack([np.convolve(c, k, 'same') for c in Q.reshape(len(Q), -1).T], 1).reshape(Q.shape)[a:a + n + 1]
    s = Q[:, KEEP.index('LeftUpLeg')] - Q[:, KEEP.index('RightUpLeg')]; yaw = np.unwrap(np.arctan2(-s[:, 0], s[:, 1]))      # where the hips face
    Q[..., :2] -= Q[:, :1, :2].mean(0); t = np.arange(n + 1) / n
    H = Q[:, 0, :2] - (Q[-1, 0, :2] - Q[0, 0, :2]) * t[:, None]
    c, s_ = np.cos(yaw)[:, None], np.sin(yaw)[:, None]; X = Q - np.concatenate([Q[:, :1, :2], np.zeros((n + 1, 1, 1))], 2)
    B = np.stack([X[..., 0] * c + X[..., 1] * s_, -X[..., 0] * s_ + X[..., 1] * c, X[..., 2]], -1)      # the body, hips to the front
    B -= (B[-1] - B[0])[None] * t[:, None, None]
    turns = round((yaw[-1] - yaw[0]) / (2 * np.pi)); yaw = yaw - (yaw[-1] - yaw[0] - 2 * np.pi * turns) * t
    at_ = np.arange(beats * PER_BEAT) * n / (beats * PER_BEAT); pick = lambda V: np.stack([np.interp(at_, np.arange(n + 1), c) for c in V.reshape(n + 1, -1).T], 1).reshape((-1,) + V.shape[1:])
    B, yaw, H = smooth(arms(hips(pick(B), more), pose), 6), pick(yaw), smooth(pick(H), 4)
    B = smooth(flow(lead(B, *led) if led else B, pose, led[3] if led else 2), 16)
    yaw = smooth(yaw - at_ / n * 2 * np.pi * turns, 4) + at_ / n * 2 * np.pi * turns
    yaw = yaw - (np.median(yaw) if not turns else yaw[0]); B[..., 2] -= B[..., 2].min()
    return dict(beats=beats, yaw=np.round(yaw, 3).tolist(), at=np.round(H - H.mean(0), 3).tolist(), frames=np.round(B, 3).tolist())


if __name__ == '__main__':
    json.dump(dict(joints=KEEP, clips=[cut(os.path.join(sys.argv[1], c + '.bvh'), *x) for c, *x in CLIPS]), open(sys.argv[2], 'w'), separators=(',', ':'))
