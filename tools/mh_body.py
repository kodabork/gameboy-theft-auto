# MakeHuman (CC0) base body in the game's mesh renderer (test; run tools/fetch_cc0.py first). Usage: python3 tools/mh_body.py out.png
import sys, json, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
os.environ.setdefault('CAR_HDRI', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'art', 'hdri', 'wide_street_01_1k.hdr'))
import carmesh
from humanmesh import MeshHuman
from sprites_people import OUTFITS

MH = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'build', 'dl', 'mh') + '/'

def load_obj():
    V, F, grp = [], [], None
    for l in open(MH + 'base.obj'):
        if l.startswith('v '): V.append([float(x) for x in l.split()[1:4]])
        elif l.startswith('g '): grp = l.split()[1]
        elif l.startswith('f ') and grp == 'body':
            F.append([int(t.split('/')[0]) - 1 for t in l.split()[1:]])
    return np.array(V), F

def load_target(name):
    d = {}
    for l in open(MH + name + '.target'):
        if l.startswith('#') or not l.strip(): continue
        a = l.split(); d[int(a[0])] = np.array([float(x) for x in a[1:4]])
    return d

V0, F0 = load_obj()
SK = json.load(open(MH + 'default.mhskel'))
WT = json.load(open(MH + 'default_weights.mhw'))['weights']

def body(targets):
    V = V0.copy()
    for name, w in targets:
        for i, dv in load_target(name).items(): V[i] += w * dv
    return V

def region_of_vertex():
    """dominant bone per vertex -> clothing region"""
    best = np.zeros(len(V0)); reg = np.array(['skin'] * len(V0), dtype=object)
    for bone, lst in WT.items():
        b = bone.split('.')[0]
        if b.startswith(('spine', 'pelvis', 'clavicle', 'breast', 'shoulder')): r = 'top'
        elif b.startswith(('upperarm', 'lowerarm')): r = 'sleeve'
        elif b.startswith(('upperleg', 'lowerleg')): r = 'legs'
        elif b.startswith(('foot', 'toe')): r = 'shoes'
        else: r = 'skin'
        for i, w in lst:
            if w > best[i]: best[i] = w; reg[i] = r
    return reg

REG = region_of_vertex()

class MHBody(MeshHuman):
    def __init__(self, outfit, targets, sleeves='long'):
        MeshHuman.__init__(self, outfit, 0.0, mode='idle')
        self.targets = targets; self.sleeves = sleeves
        self.key = repr(('mh', outfit, targets, sleeves))
    def points(self):
        V = body(self.targets)
        return np.stack([V[:, 2], V[:, 0], V[:, 1]], 1) * 0.1      # x forward, y side, z up; dm -> m
    def build(self):
        Pr = MHBody.points(self); Pr = Pr - np.array((0.0, 0.0, Pr[:, 2].min()))   # standing: tags are found here
        P = self.points()
        self.z0 = P[:, 2].min()
        P = P - np.array((0.0, 0.0, self.z0))
        T, Tr, G = [], [], []
        for f in F0:
            rs = [REG[i] for i in f]
            r = max(set(rs), key=rs.count)
            if r == 'sleeve': r = 'top' if self.sleeves == 'long' else 'skin'
            if r == 'skin':
                zc = np.mean([Pr[i, 2] for i in f])
                r = 'face' if zc > 1.35 else 'skin'
            for k in range(1, len(f) - 1):
                T.append((P[f[0]], P[f[k]], P[f[k + 1]])); Tr.append((Pr[f[0]], Pr[f[k]], Pr[f[k + 1]])); G.append(r)
        self.H.J['head'] = np.array((0.0, 0.0, P[:, 2].max() - 0.12))
        self.tris = np.array(T, np.float32); self.tags = np.array(G)
        # hair cap: faces of the scalp (top and back of the head)
        c = np.array(Tr, np.float32).mean(1)
        top = Pr[:, 2].max()
        hair = (self.tags == 'face') & (c[:, 2] > top - 0.10) & (c[:, 0] < 0.06)
        hair |= (self.tags == 'face') & (c[:, 2] > top - 0.17) & (c[:, 0] < -0.02)
        self.tags[hair] = 'hair'
        nrm_ = np.cross(self.tris[:, 1] - self.tris[:, 0], self.tris[:, 2] - self.tris[:, 0])
        fn = nrm_ / np.maximum(np.linalg.norm(nrm_, axis=1, keepdims=True), 1e-9)
        # smooth normals by shared vertex index
        vid = []
        for f in F0:
            for k in range(1, len(f) - 1): vid.append((f[0], f[k], f[k + 1]))
        vid = np.array(vid)
        acc = np.zeros((len(V0), 3)); np.add.at(acc, vid.reshape(-1), np.repeat(fn, 3, 0))
        acc /= np.maximum(np.linalg.norm(acc, axis=1, keepdims=True), 1e-9)
        self.vn = acc[vid].astype(np.float32)
        self.fn = fn

if __name__ == '__main__':
    from frame_render import render_frame
    from PIL import Image
    out = sys.argv[1]
    models = [
        ('cur man', MeshHuman('grey', 0.0, mode='idle')),
        ('MH man', MHBody('grey', [('caucasian-male-young', 1.0)])),
        ('MH man fit', MHBody('navy', [('african-male-young', 1.0), ('universal-male-young-maxmuscle-averageweight', 0.6)], 'short')),
        ('cur woman', MeshHuman('woman_a', 0.0, mode='idle')),
        ('MH woman', MHBody('woman_a', [('caucasian-female-young', 1.0)], 'short')),
        ('MH woman 2', MHBody('woman_b', [('asian-female-young', 1.0), ('universal-female-young-averagemuscle-minweight', 0.5)])),
    ]
    big, small = [], []
    for nm, m in models:
        for scale, lst, w, up, dn, ss in ((0.006, big, 200, 330, 20, 2), (0.022, small, 100, 96, 8, 3)):
            rgb, a, sh, ox, oy, upx = render_frame(m, np.radians(-30 + 180), np.radians(17), scale, w, up, dn, ss=ss)
            im = np.zeros(rgb.shape, np.float32) + 0.45
            im[a] = rgb[a]; im[sh & ~a] = 0.3
            lst.append(Image.fromarray((np.clip(im, 0, 1) * 255).astype(np.uint8)))
        print(nm, flush=True)
    W = sum(i.size[0] for i in big) + 10 * len(big); H = max(i.size[1] for i in big)
    sh_ = max(i.size[1] for i in small) * 4
    sheet = Image.new('RGB', (W, H + sh_ + 10), (115, 115, 115)); x = 0
    for b, s in zip(big, small):
        sheet.paste(b, (x, H - b.size[1]))
        s4 = s.resize((s.size[0] * 4, s.size[1] * 4), Image.NEAREST)
        sheet.paste(s4, (x, H + 10 + sh_ - s4.size[1]))
        x += b.size[0] + 10
    sheet.save(out)
