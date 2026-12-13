# The street people (pedestrians, cops, story characters and the player) on MakeHuman bodies:
# mh_pose.MHPosed plus what the game's sprite set needs on top of it: guns in the hands, lying on the
# ground and the ragdoll tumble (the same turns as humanmesh.MeshHuman), the cop's cap brim and the
# older man's heavier build. CAST gives each outfit its body.
import sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mh_pose import MHPosed, joints, BONES, axis_rot
from humanmesh import MeshHuman, Loft

M, F = 'male-young', 'female-young'
MUSC, FAT = 'universal-male-young-maxmuscle-averageweight', 'universal-male-young-averagemuscle-maxweight'
# outfit: (body targets, sleeves, hairstyle, height in m)
CAST = {
    'player':  ([('caucasian-' + M, 1.0), (MUSC, 0.42)], 'long', 'short', 1.78),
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
        self.street = True
        tg, sl, hs, ht = CAST[outfit]
        MHPosed.__init__(self, outfit, tg, phase, mode=mode, sleeves=sl, height=ht,
                         hairstyle='short' if hs == 'bald' else hs, **kw)
        self.bald = hs == 'bald'
        self.key = 'street' + self.key + repr(hs)

    def build(self):
        H = self.H
        # build upright: the game skeleton is upright in its own frame, lying down and tumbling are turns afterwards
        down, tumble = H.down, H.tumble
        if self.name == "player" and not down and tumble is None:
            # Lift the gaze around the neck while retaining the stride and torso lean.
            neck = H.J["neck0"]
            H.J["head"] = neck + axis_rot((0, 1, 0), np.radians(-11)) @ (H.J["head"] - neck)
        MHPosed.build(self)
        T = list(self.tris); G = list(self.tags); VN = list(self.vn)
        if self.bald:                                         # a bald crown: hair only round the sides and back
            HD = self.H.J['head']
            c = self.tris.mean(1)
            top = c[:, 2] > HD[2] + 0.07
            for i in np.nonzero(top & (np.array(G) == 'hair'))[0]: G[i] = 'face' if c[i, 0] > HD[0] + 0.04 else 'skin'
        extra_T, extra_G = [], []
        if self.name in ('player','red','marta'):
            # Folded hood carried by the upper spine, including in side views.
            center = self.rest.mean(1)
            anchor = (np.abs(center[:,1]) < .055) & (np.abs(center[:,2]-self.height*.82) < .03)
            neck = self.tris[:len(center)][anchor].mean((0,1))
            forward, _, up = self._head_rot().T
            hood = Loft(extra_T, extra_G)
            hood.add([neck-.127*forward-.18*up, neck-.053*forward+.05*up],
                     [(0,.035,.023),(.25,.108,.069),(.65,.149,.098),
                      (.78,.151,.106),(1,.112,.066)], 'hood', fwd=forward)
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
            # Preserve the folded hood already attached to this pose.
            extra_T.extend(gt); extra_G.extend(['gun'] * len(gt))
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
            # Seat the back and heels on the road instead of clipping through it.
            Tn[...,2] = np.maximum(.003, Tn[...,2])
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

    def render_mesh(self, yaw, elev, s, w_sq, rows_up, rows_down, shadow=True):
        if not self._built:
            self.build()
            self._built = True
        return self.render_studio(yaw, elev, s, w_sq, rows_up, rows_down, shadow)

    def shade(self, p, n, view, tag, ao):
        rgb = super().shade(p, n, view, tag, ao)
        if self.name != 'player':
            return self.street_clothes(rgb, n, view, tag, ao)
        x, y, z = self.cloth_xyz.T
        side = np.abs(y)
        # Waterfront workwear. Keep the yoke, patch and cuffs attached to
        # the original fabric as the shoulders and elbows bend.
        fabric = (tag == 'top') | (tag == 'legs')
        jacket = fabric & (z > .88)
        body = jacket & (side < .205)
        front = body & (x > .04)
        rgb[jacket] = (.55,.332,.174)
        rgb[jacket & (z > 1.35-.24*side)] = (.335,.19,.105)
        rgb[body & (z < .95)] = (.20,.13,.092)
        rgb[front & (side < .082)] = (.063,.28,.29)
        rgb[front & (side < .041)] = (.77,.72,.60)
        rgb[front & (np.abs(side-.09)<.009)] = (.82,.65,.37)
        rgb[front & (y > .105) & (y < .19) & (np.abs(z-1.24)<.022)] = (.29,.16,.08)
        rgb[jacket & (y > .218) & (np.abs(z-1.25)<.053) & (np.abs(x)<.052)] = (.082,.31,.32)
        rgb[body & (x < 0) & (np.abs(z-1.33+.24*side)<.011)] = (.76,.50,.25)
        folds = np.sin(54*z+10*y+2*np.sin(19*y))
        rgb[body] *= (1+.23*folds*np.exp(-((z-1.03)/.10)**2))[body,None]
        hood = tag == 'hood'
        rgb[hood] = (.075,.33,.34)
        rgb[hood & (n[:,2] > .7)] *= .62
        denim = fabric & ~jacket
        rgb[denim] = (.18,.246,.31)
        rgb[denim & (side > .167)] *= .69
        rgb[denim] *= (1+.17*np.sin(77*z+15*side)*np.exp(-((z-.44)/.13)**2))[denim,None]
        shoe = tag == 'shoes'
        rgb[shoe] = (.253,.157,.096)
        rgb[shoe & (z < .048)] = (.082,.066,.055)
        rgb[shoe & (x < -.046)] = (.35,.218,.135)
        rgb[tag == 'hair'] = (.115,.079,.058)
        rgb[(tag == 'face') & (z < 1.60) & (x > .055)] *= .67
        return self.street_light(rgb, n, view, ao)

    def street_clothes(self, rgb, n, view, tag, ao):
        # Use rest coordinates so hems, stripes and lapels move with the cloth.
        x, y, z = self.cloth_xyz.T
        z = z * (1.78/self.height)
        side = np.abs(y)
        cloth = (tag == 'top') | (tag == 'legs')
        top = cloth & (z > (.94 if self.sleeves == 'short' else .89))
        leg = cloth & ~top
        body = top & (side < .205)
        front = body & (x > .04)
        shoe = tag == 'shoes'
        rgb[tag == 'hood'] = self.o['top']*.82
        rgb[top] = self.o['top']*1.16
        rgb[leg] = self.o['legs']*1.2 + .035
        rgb[body & (z < .96)] *= .65
        rgb[shoe] = self.o['shoes'] + .05
        rgb[shoe & (z < .043)] = .12 if self.name in ('suit','cop','dee','bohdan') else .81
        if self.name in ('grey','green','dee','bohdan','woman_b','suit'):
            opening = np.clip((z-.94)*.18,.014,.084) if self.name == 'suit' else .065
            rgb[front & (side < opening)] = self.o['shirt']
            rgb[front & (np.abs(side-opening)<.013)] *= .56
            if self.name == 'suit':
                rgb[front & (side < .019)] = (.61,.09,.07)
            if self.name == 'green':
                rgb[top & (np.abs(z-1.3)<.022)] = (.76,.66,.42)
            if self.name == 'bohdan':
                rgb[front & (np.abs(side-.126)<.046) & (np.abs(z-1.25)<.055)] *= .72
        elif self.name == 'cop':
            rgb[top] = (.17,.23,.37)
            rgb[body & (z < 1.01)] = (.07,.07,.095)
            rgb[front & (np.abs(y-.103)<.034) & (np.abs(z-1.32)<.04)] = (.97,.77,.24)
            rgb[top & (side>.205) & (np.abs(z-1.32)<.022)] = (.81,.66,.28)
        elif self.name in ('red','marta'):
            rgb[front & (side < .013)] = .73
            rgb[body & (z<.98)] *= .72
        elif self.name in ('navy','white'):
            rgb[top & (np.abs(z-1.28)<.048)] = (.86,.78,.62) if self.name=='navy' else (.17,.33,.52)
        rgb[leg & (side > .165)] *= .79
        rgb[top] *= (1+.14*np.cos(53*z+12*y)*np.exp(-((z-1.06)/.13)**2))[top,None]
        return self.street_light(rgb, n, view, ao)

    @staticmethod
    def street_light(rgb, n, view, ao):
        # Broad key light from upper left and a cool grazing highlight.
        vx, vy, _ = view[0]
        key = n @ np.array([-.58*vy-.4*vx, .58*vx-.4*vy, .72])
        rim = (1-np.clip(-(n*view).sum(1),0,1))**3
        light = (.58+.65*np.maximum(0,key)+.15*n[:,2])*ao
        return np.clip(rgb*light[:,None]+rim[:,None]*[.115,.14,.17],0,1)
