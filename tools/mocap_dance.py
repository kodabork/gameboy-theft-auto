# Cuts the club dancers' loops out of motion capture files (BVH) -> tools/dance_mocap.json, read by tools/mh_dance.py.
#   python3 -I tools/mocap_dance.py <folder with the .bvh files> tools/dance_mocap.json
# From the CMU Graphics Lab database (mocap.cs.cmu.edu, free for any use; made with funding from NSF EIA-0196217), BVH
# conversion at github.com/una-dinosauria/cmu-mocap: subject 60 (salsa) takes 8 and 1, subject 15 take 4 (the twist).
# A loop is a whole number of beats at the club's 126 a minute; what start and end differ by is spread over the loop.
import json
import os
import sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mocap_run import load, KEEP, LEG

BEAT, PER_BEAT = 60 / 126, 6                 # seconds; pictures a beat
CLIPS = [('60_08', 5.0, 3.8, 8), ('15_04', 110.8, 3.0, 6), ('60_01', 12.3, 3.0, 6)]      # take, from, seconds, beats


def cut(path, t0, sec, beats):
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
    B, yaw, H = pick(B), pick(yaw), pick(H)
    yaw = yaw - (np.median(yaw) if not turns else yaw[0]); B[..., 2] -= B[..., 2].min()
    return dict(beats=beats, yaw=np.round(yaw, 3).tolist(), at=np.round(H - H.mean(0), 3).tolist(), frames=np.round(B, 3).tolist())


if __name__ == '__main__':
    json.dump(dict(joints=KEEP, clips=[cut(os.path.join(sys.argv[1], c + '.bvh'), a, s, b) for c, a, s, b in CLIPS]), open(sys.argv[2], 'w'), separators=(',', ':'))
