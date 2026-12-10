# The street people (pedestrians, cops, story characters and the player) on MakeHuman bodies:
# mh_pose.MHPosed plus what the game's sprite set needs on top of it: guns in the hands, lying on the
# ground and the ragdoll tumble (the same turns as humanmesh.MeshHuman), the cop's cap brim and the
# older man's heavier build. CAST gives each outfit its body.
import sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mh_pose import MHPosed, joints, BONES
from humanmesh import MeshHuman, Loft

M, F = 'male-young', 'female-young'
MUSC, FAT = 'universal-male-young-maxmuscle-averageweight', 'universal-male-young-averagemuscle-maxweight'
# outfit: (body targets, sleeves, hairstyle, height in m)
CAST = {
    'player':  ([('caucasian-' + M, 1.0), (MUSC, 0.2)], 'long', 'short', 1.78),
    'grey':    ([('african-' + M, 1.0)], 'long', 'short', 1.80),
    'red':     ([('caucasian-' + M, 1.0), (FAT, 0.4)], 'long', 'short', 1.76),
    'navy':    ([('asian-' + M, 1.0), (MUSC, 0.6)], 'short', 'short', 1.74),
    'suit':    ([('caucasian-' + M, 1.0)], 'long', 'short', 1.80),
    'green':   ([('caucasian-' + M, 0.6), ('african-' + M, 0.4)], 'long', 'short', 1.77),
    'white':   ([('caucasian-' + M, 1.0), (MUSC, 0.3)], 'short', 'short', 1.79),
    'cop':     ([('african-' + M, 1.0), (MUSC, 0.4)], 'short', 'short', 1.82),
    'bohdan':  ([('caucasian-' + M, 1.0), (FAT, 0.8)], 'long', 'bald', 1.74),
    'dee':     ([('african-' + F, 1.0)], 'long', 'bob', 1.68),
    'marta':   ([('asian-' + F, 1.0)], 'long', 'long', 1.65),
    'woman_a': ([('caucasian-' + F, 1.0)], 'short', 'long', 1.66),
    'woman_b': ([('african-' + F, 1.0), ('universal-female-young-averagemuscle-minweight', 0.5)], 'long', 'long', 1.67),
}
MH_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'build', 'dl', 'mh')
def available(): return os.path.exists(os.path.join(MH_DIR, 'base.obj'))

def _hand(J, s):
    return J[BONES['finger3-1.' + s]['head']] * 0.6 + J[BONES['wrist.' + s]['head']] * 0.4

class StreetMH(MHPosed):
    """a street person on the MakeHuman body, posed by sprites_people.Human"""
    def __init__(self, outfit, phase=0.0, mode='idle', **kw):
        tg, sl, hs, ht = CAST[outfit]
        MHPosed.__init__(self, outfit, tg, phase, mode=mode, sleeves=sl, height=ht,
                         hairstyle='short' if hs == 'bald' else hs, **kw)
        self.bald = hs == 'bald'
        self.key = 'street' + self.key + repr(hs)

    def build(self):
        H = self.H
        # build upright: the game skeleton is upright in its own frame, lying down and tumbling are turns afterwards
        down, tumble = H.down, H.tumble
        MHPosed.build(self)
        T = list(self.tris); G = list(self.tags); VN = list(self.vn)
        if self.bald:                                         # a bald crown: hair only round the sides and back
            HD = self.H.J['head']
            c = self.tris.mean(1)
            top = c[:, 2] > HD[2] + 0.07
            for i in np.nonzero(top & (np.array(G) == 'hair'))[0]: G[i] = 'face' if c[i, 0] > HD[0] + 0.04 else 'skin'
        extra_T, extra_G = [], []
        if H.weapon or H.gun:                                 # the gun from the mesh person, moved into the MakeHuman hand
            mh = MeshHuman(self.name, human=H); mh.build()
            gun = mh.tags == 'gun'
            gt = mh.tris[gun].astype(np.float64)
            J = joints(self.Q)
            (shL, elL, wrL, hnL), (shR, elR, wrR, hnR) = H.arms
            ga = np.array(H.gun_a) if H.gun else gt.reshape(-1, 3).mean(0)
            # pick the game hand nearest the gun, then the MakeHuman hand on the same side
            gh = min((hnL, hnR), key=lambda h: np.linalg.norm(np.array(h) - ga))
            s = min(('L', 'R'), key=lambda s: np.linalg.norm(_hand(J, s) - np.array(gh)))
            gt += _hand(J, s) - np.array(gh)
            extra_T = list(gt); extra_G = ['gun'] * len(gt)
        if self.cap:                                          # cap brim over the forehead
            lf = Loft(extra_T, extra_G)
            HD = self.H.J['head']; R = self._head_rot(); fw = R[:, 0]
            hc = self.tris[np.array(G) == 'hair'].mean(1)
            hc = hc[hc[:, 2] > HD[2] + 0.02]                    # the cap's front edge, above the brow
            root = hc[np.argmax(hc @ fw)]
            a = root - 0.015 * fw; b = root + 0.085 * fw - 0.012 * R[:, 2]
            lf.add([a, b], [(0, 0.078, 0.006), (1, 0.066, 0.005)], 'hair', fwd=R @ np.array((0, 0, 1.0)), e=2.0)
        Tn = np.concatenate([np.array(T, np.float64)] + ([np.array(extra_T, np.float64)] if extra_T else []))
        G = G + extra_G
        n_extra = len(Tn) - len(T)
        if tumble is not None:
            c_, s_ = np.cos(tumble), np.sin(tumble)
            qx, qz = Tn[..., 0].copy(), Tn[..., 2] - 0.95
            Tn[..., 0] = qx * c_ + qz * s_; Tn[..., 2] = -qx * s_ + qz * c_ + 1.0
            L = np.array([[c_, 0, s_], [0, 1, 0], [-s_, 0, c_]])
        elif down:
            qx, qz = Tn[..., 0].copy(), Tn[..., 2].copy()
            Tn[..., 2] = qx + 0.115; Tn[..., 0] = qz - 0.90
            L = np.array([[0, 0, 1.0], [0, 1, 0], [1.0, 0, 0]])
        else: L = np.eye(3)
        self.tris = Tn.astype(np.float32); self.tags = np.array(G)
        nrm = np.cross(self.tris[:, 1] - self.tris[:, 0], self.tris[:, 2] - self.tris[:, 0])
        fn = nrm / np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)
        vn = np.array(VN, np.float64) @ L.T
        if np.linalg.det(L) < 0: vn = -vn                     # a mirror turn flips the winding: keep normals with the faces
        if n_extra: vn = np.concatenate([vn, np.repeat(fn[-n_extra:, None], 3, 1)])
        self.vn = vn.astype(np.float32); self.fn = fn

    def _head_rot(self):
        J = self.H.J
        up = J['head'] - J['neck0']; up /= np.linalg.norm(up)
        fw = np.array((1.0, 0, 0)); fw -= (fw @ up) * up; fw /= np.linalg.norm(fw)
        return np.stack([fw, np.cross(up, fw), up], 1)
