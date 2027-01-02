# Cuts the club dancers' loops out of motion capture files (BVH) -> tools/dance_mocap.json, read by tools/mh_dance.py.
#   python3 -I tools/mocap_dance.py <folder with the .bvh files> tools/dance_mocap.json
# From the CMU Graphics Lab database (mocap.cs.cmu.edu, free for any use; made with funding from NSF EIA-0196217), BVH
# conversion at github.com/una-dinosauria/cmu-mocap: subject 60 (salsa) take 8, subject 94 (Indian dance) takes 13 and 6.
# A loop is a whole number of beats at the club's 126 a minute; what start and end differ by is spread over the loop.
import json
import os
import sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mocap_run import load, KEEP, LEG

BEAT, PER_BEAT = 60 / 126, 6                 # seconds; pictures a beat
CLIPS = [('60_08', 23.6, 3.88, 8, .9), ('94_13', 6.0, 4.04, 8, .45), ('94_06', 3.7, 3.96, 8, .45)]      # take, from, seconds, beats, how much more hip sway


def hips(B, more):
    """carry the recorded sway of the hips (against feet and shoulders) and their tilt further; knees follow, feet and shoulders stay"""
    I = KEEP.index; B = B.copy(); legs = [I(s + n) for s in ('Left', 'Right') for n in ('UpLeg', 'Leg', 'Foot')]
    d = B[:, 0, 1] - (B[:, I('LeftFoot'), 1] + B[:, I('RightFoot'), 1]) / 4 - (B[:, I('LeftArm'), 1] + B[:, I('RightArm'), 1]) / 4
    d = np.clip((d - d.mean()) * more, -.07, .07); up = (B[:, legs[0], 2] - B[:, legs[3], 2]) / 2; up = np.clip((up - up.mean()) * more * .5, -.025, .025)
    for j, w in ((0, 1.), (I('LowerBack'), .9), (I('Spine'), .5), (legs[0], 1.), (legs[3], 1.), (legs[1], .5), (legs[4], .5)): B[:, j, 1] += d * w
    B[:, legs[0], 2] += up; B[:, legs[3], 2] -= up
    return B


def cut(path, t0, sec, beats, more=0.):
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
    B, yaw, H = hips(pick(B), more), pick(yaw), pick(H)
    yaw = yaw - (np.median(yaw) if not turns else yaw[0]); B[..., 2] -= B[..., 2].min()
    return dict(beats=beats, yaw=np.round(yaw, 3).tolist(), at=np.round(H - H.mean(0), 3).tolist(), frames=np.round(B, 3).tolist())


if __name__ == '__main__':
    json.dump(dict(joints=KEEP, clips=[cut(os.path.join(sys.argv[1], c + '.bvh'), a, s, b, m) for c, a, s, b, m in CLIPS]), open(sys.argv[2], 'w'), separators=(',', ':'))
