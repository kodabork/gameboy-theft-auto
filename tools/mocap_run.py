# Cuts one stride out of a motion capture file (BVH) for the player's run: tools/run_mocap.json, read by tools/mh_run.py.
#   python3 -I tools/mocap_run.py <file.bvh> <first frame> <frames> tools/run_mocap.json
# The one in the game: subject 78, take 12 ("RunningNoBall") of the CMU Graphics Lab database, first frame 4, 76 frames, from
# the BVH conversion at github.com/una-dinosauria/cmu-mocap (data/078/78_12.bvh). Left and right are averaged, so that the
# mirrored pictures fit, and the ends are joined.
import json
import sys
import numpy as np

KEEP = ['Hips', 'LowerBack', 'Spine', 'Spine1', 'Neck', 'Neck1', 'Head', 'Head_end', 'LeftUpLeg', 'LeftLeg', 'LeftFoot', 'LeftToeBase', 'LeftToeBase_end',
        'RightUpLeg', 'RightLeg', 'RightFoot', 'RightToeBase', 'RightToeBase_end', 'LeftArm', 'LeftForeArm', 'LeftHand', 'RightArm', 'RightForeArm', 'RightHand']
OTHER = [KEEP.index(n.replace('Left', '#').replace('Right', 'Left').replace('#', 'Right')) for n in KEEP]
LEG = .845                        # Niko's thigh and shin


def load(path):
    """names, places (frame, joint, xyz), seconds a frame"""
    t = open(path).read().split(); i = 0; names, par, off, ch, open_ = [], [], [], [], []
    while t[i] != 'MOTION':
        w = t[i]
        if w in ('ROOT', 'JOINT', 'End'):
            names.append(t[i + 1] if w != 'End' else names[-1] + '_end'); par.append(open_[-1] if open_ else -1); off.append(None); ch.append([]); i += 2; continue
        if w == '{': open_.append(len(names) - 1)
        elif w == '}': open_.pop()
        elif w == 'OFFSET': off[open_[-1]] = [float(v) for v in t[i + 1:i + 4]]; i += 4; continue
        elif w == 'CHANNELS': n = int(t[i + 1]); ch[open_[-1]] = t[i + 2:i + 2 + n]; i += 2 + n; continue
        i += 1
    n, dt = int(t[i + 2]), float(t[i + 5]); D = np.array(t[i + 6:], float).reshape(n, -1)
    P, R, k = np.zeros((n, len(names), 3)), np.zeros((n, len(names), 3, 3)), 0
    for j in range(len(names)):
        L, T = np.tile(np.eye(3), (n, 1, 1)), np.tile(np.array(off[j], float), (n, 1))
        for c in ch[j]:
            v = D[:, k]; k += 1; x = 'XYZ'.index(c[0]); y, z = (x + 1) % 3, (x + 2) % 3
            if c.endswith('position'):
                if par[j] < 0: T[:, x] = v
                continue
            a = np.radians(v); M = np.zeros((n, 3, 3)); M[:, x, x] = 1; M[:, y, y] = M[:, z, z] = np.cos(a); M[:, z, y] = np.sin(a); M[:, y, z] = -np.sin(a); L = L @ M
        if par[j] < 0: P[:, j], R[:, j] = T, L
        else: P[:, j] = P[:, par[j]] + np.einsum('nij,nj->ni', R[:, par[j]], T); R[:, j] = R[:, par[j]] @ L
    return names, P, dt


def stride(path, first, count, harmonics=6):
    names, P, dt = load(path); at = lambda n: P[:, names.index(n)]; P = P[1:]
    leg = np.median(np.linalg.norm(at('LeftUpLeg') - at('LeftLeg'), axis=1) + np.linalg.norm(at('LeftLeg') - at('LeftFoot'), axis=1))
    Q = np.stack([P[..., 2], P[..., 0], P[..., 1]], -1) * (LEG / leg)             # ahead, left, up
    d = Q[-1, 0, :2] - Q[0, 0, :2]; a = np.arctan2(d[1], d[0]); x, y = Q[..., 0].copy(), Q[..., 1].copy()
    Q[..., 0] = x * np.cos(a) + y * np.sin(a); Q[..., 1] = -x * np.sin(a) + y * np.cos(a)
    Q = Q[first:first + count + 1][:, [names.index(k) for k in KEEP]]; H = Q[:, 0].copy(); t = np.arange(count + 1) / count; z = Q[..., 2].copy()
    far = (H[-1] - H[0])[0]; Q = Q - (H[0] + (H[-1] - H[0]) * t[:, None])[:, None]; Q[..., 2] = z - z.min()
    Q = (Q - (Q[-1] - Q[0])[None] * (t[:, None, None] - .5))[:-1]
    F = np.fft.rfft(Q, axis=0); k = np.arange(len(F))
    F = (F + (F * np.exp(1j * np.pi * k)[:, None, None])[:, OTHER] * np.array([1, -1, 1])) / 2       # with the other side, half a stride later
    at_ = lambda ph: np.stack([F[0].real / count + 2 / count * sum((F[h] * np.exp(2j * np.pi * h * p)).real for h in range(1, harmonics)) for p in ph])
    ph = np.arange(256) / 256; X = at_(ph); f, toe = X[:, KEEP.index('LeftFoot')], X[:, KEEP.index('LeftToeBase')]
    low = np.minimum(f[:, 2] - f[:, 2].min(), toe[:, 2] - toe[:, 2].min())
    land = next(i for i in range(256) if low[i] < .022 <= low[i - 1] and f[i, 0] > 0)                # the left foot comes down in front of him
    return at_(np.arange(16) / 16 + ph[land]), far, count * dt


if __name__ == '__main__':
    X, far, sec = stride(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]))
    json.dump(dict(joints=KEEP, stride=round(float(far), 3), time=sec, frames=np.round(X, 3).tolist()), open(sys.argv[4], 'w'))
    print('a stride of %.2f m in %.2f s' % (far, sec))
