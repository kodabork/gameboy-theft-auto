# Street, park and beach furniture (v2.35), drawn in the same light as the cars and people (carmesh.render_pr).
# Hydrant, trash can, utility box, bench, picnic table and trash bags are Poly Haven scans (CC0, tools/fetch_cc0.py);
# the rest is built here from boxes, tubes and leaf clumps. Runs once, after tree_light.py, on a fresh
# build/assets.bin: replaces the pictures of PROP_TLIGHT, PROP_HYDRANT, PROP_TRASH and PROP_BENCH and appends the ST_* frames.
# Uses the existing sprite palette, so no other picture changes.
#   python3 tools/street_props.py build/base/assets.c build/base/assets.h build/assets.bin [preview.png]
import sys, os, re, numpy as np
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ph_props
from ph_props import Prop, load_gltf
from frame_render import render_frame
from borough import lookup                              # the cars' colour match: keeps hues true

GREEN, DARK = (0.27, 0.52, 0.20), (0.09, 0.09, 0.10)

class Mesh(Prop):
    """triangles with a flat colour each; x is the way the object faces, z is up"""
    def __init__(self):
        self.T, self.C = [], []
    def add(self, tris, col):
        tris = np.asarray(tris, float).reshape(-1, 3, 3); self.T.append(tris)
        col = np.asarray(col, float); self.C.append(np.tile(col, (len(tris), 1)) if col.ndim == 1 else col)
        return self
    def quad(self, a, b, c, d, col): return self.add([a, b, c, a, c, d], col)
    def box(self, x0, x1, y0, y1, z0, z1, col):
        p = lambda i: (x1 if i & 1 else x0, y1 if i & 2 else y0, z1 if i & 4 else z0)
        for f in ((0, 2, 6, 4), (1, 5, 7, 3), (0, 4, 5, 1), (2, 3, 7, 6), (4, 6, 7, 5), (0, 1, 3, 2)):
            self.quad(*[p(i) for i in f], col)
        return self
    def tube(self, a, b, r0, r1, col, n=14):
        """a (tapered) cylinder from a to b with closed ends; col may be a list: one colour per side in turn"""
        a, b = np.array(a, float), np.array(b, float); w = (b - a) / np.linalg.norm(b - a)
        u = np.cross(w, (0, 1, 0) if abs(w[1]) < 0.9 else (1, 0, 0)); u /= np.linalg.norm(u); v = np.cross(w, u)
        t = np.arange(n + 1) * 2 * np.pi / n; ring = np.cos(t)[:, None] * u + np.sin(t)[:, None] * v
        many = isinstance(col, list)
        for i in range(n):
            k = col[i * len(col) // n if len(col) == n else i % len(col)] if many else col
            self.quad(a + ring[i] * r0, a + ring[i + 1] * r0, b + ring[i + 1] * r1, b + ring[i] * r1, k)
            self.add([a, a + ring[i + 1] * r0, a + ring[i] * r0, b, b + ring[i] * r1, b + ring[i + 1] * r1], k)
        return self
    def leaves(self, c, rad, n, rng, tint=GREEN, size=0.13, blooms=()):
        """a clump of leaves: small tilted triangles over the skin of an ellipsoid, blooms: colours of a few of them"""
        d = rng.normal(size=(n, 3)); d /= np.linalg.norm(d, axis=1, keepdims=True); d[:, 2] = np.abs(d[:, 2]) * 1.1 - 0.15
        p = np.array(c) + d * np.array(rad) * rng.uniform(0.86, 1.06, (n, 1))
        a = np.cross(d, rng.normal(size=(n, 3))); a /= np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-6)
        b = np.cross(d, a) + d * rng.uniform(-0.5, 0.5, (n, 1))
        k = np.array(tint) * rng.uniform(0.65, 1.45, (n, 1))
        for i in np.flatnonzero((rng.random(n) < 0.20) & (d[:, 2] > 0.25)) if blooms else (): k[i] = blooms[rng.integers(len(blooms))]
        self.add(np.stack([p - a * size, p + a * size, p + b * size * 1.6], 1), k)
        t = Mesh(); s = 10                                       # a dark core, so no light shows through
        for i in range(s):
            for j in range(4):
                q = lambda ii, jj: np.array(c) + 0.84 * np.array(rad) * (np.cos(ii * 2 * np.pi / s) * np.cos(jj * np.pi / 8), np.sin(ii * 2 * np.pi / s) * np.cos(jj * np.pi / 8), np.sin(jj * np.pi / 8))
                self.quad(q(i, j), q(i + 1, j), q(i + 1, j + 1), q(i, j + 1), np.array(tint) * 0.45)
        return self
    def scan(self, name, keep=None, scale=1.0, rot=0.0, at=(0, 0, 0), gain=1.0):
        """a Poly Haven scan; keep(centre of each triangle) picks one object out of a set. Centred on the ground"""
        T, C = load_gltf(name)
        if keep is not None: k = keep(T.mean(1)); T, C = T[k], C[k]
        lo, hi = T.reshape(-1, 3).min(0), T.reshape(-1, 3).max(0)
        T = (T - ((lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2])) * scale
        c, s = np.cos(rot), np.sin(rot); x, y = T[..., 0].copy(), T[..., 1].copy()
        T[..., 0], T[..., 1] = c * x - s * y, s * x + c * y
        self.T.append(T + np.array(at)); self.C.append(np.clip(C * gain, 0, 1)); return self
    round = False
    def footprint(self, gx, gy):
        if self.half[2] > 2.5 and self.half[1] < 0.3: return np.hypot(gx, gy) - 0.12          # a pole
        if not self.round: return super().footprint(gx, gy)
        k = np.hypot((gx - self.c[0]) / self.half[0], (gy - self.c[1]) / self.half[1])
        return (k - 0.96) * min(self.half[0], self.half[1])
    def done(self, round=False):
        self.round = round
        self.tris = np.concatenate(self.T).astype(np.float32); self.cols = np.concatenate(self.C).astype(np.float32)
        self.tags = np.arange(len(self.tris))
        fn = np.cross(self.tris[:, 1] - self.tris[:, 0], self.tris[:, 2] - self.tris[:, 0])
        fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
        self.fn = fn; self.vn = np.repeat(fn[:, None], 3, 1)
        p = self.tris.reshape(-1, 3); mn, mx = p.min(0), p.max(0)
        self.c, self.half = (mn + mx) / 2, (mx - mn) / 2
        return self

def hydrant(): return Mesh().scan('fire_hydrant', lambda c: c[:, 1] < c[:, 1].mean(), 1.1, gain=1.25).done(True)
def trash(): return Mesh().scan('metal_trash_can', lambda c: c[:, 1] > c[:, 1].mean(), 1.05, gain=1.5).done(True)
def utility(): return Mesh().scan('utility_box_01', None, 1.05, gain=1.15).done()
def bench():
    return Mesh().scan('modular_street_seating', lambda c: c[:, 1] < c[:, 1].min() + 2.10, 1.0, gain=1.5).done()     # the unburnt one
def picnic(): return Mesh().scan('wooden_picnic_table', None, 0.80, gain=1.35).done()
def bags():
    return Mesh().scan('trashbag', None, 1.1, 0.3, (0, 0, 0), 1.9).scan('trashbag', None, 0.9, 2.1, (0.1, 0.62, 0), 1.9) \
        .scan('trashbag', None, 0.75, 4.0, (-0.42, 0.25, 0), 1.9).done(True)
def mailbox():
    m = Mesh(); b, d = (0.13, 0.30, 0.66), (0.06, 0.13, 0.32)
    for x in (-0.2, 0.2):
        for y in (-0.2, 0.2): m.box(x - 0.03, x + 0.03, y - 0.03, y + 0.03, 0, 0.18, d)
    m.box(-0.27, 0.27, -0.27, 0.27, 0.15, 1.0, b)
    m.tube((0, -0.27, 1.0), (0, 0.27, 1.0), 0.27, 0.27, b, 24)
    m.box(0.27, 0.30, -0.19, 0.19, 0.98, 1.10, d)                 # the slot's flap
    m.box(0.27, 0.285, -0.17, 0.17, 0.55, 0.78, (0.85, 0.86, 0.88))   # a white label
    return m.done()
def newsbox():
    m = Mesh(); r = (0.62, 0.07, 0.06)
    m.box(-0.2, 0.2, -0.22, 0.22, 0, 0.06, DARK).box(-0.06, 0.06, -0.06, 0.06, 0.05, 0.4, DARK)
    m.box(-0.22, 0.22, -0.24, 0.24, 0.38, 1.12, r)
    m.box(0.22, 0.235, -0.18, 0.18, 0.66, 1.04, (0.75, 0.80, 0.82)).box(0.235, 0.245, -0.15, 0.15, 0.70, 0.86, (0.28, 0.29, 0.32))
    m.box(0.22, 0.235, -0.18, 0.18, 0.44, 0.60, (0.92, 0.78, 0.20))
    return m.done(True)
def umbrella(col):
    m = Mesh(); W = (0.93, 0.92, 0.88)
    m.tube((0, 0, 0), (0.12, 0, 2.2), 0.035, 0.03, (0.80, 0.80, 0.78), 8)
    n = 16; t = np.arange(n + 1) * 2 * np.pi / n
    for r0, z0, r1, z1 in ((0.0, 2.45, 0.75, 2.28), (0.75, 2.28, 1.35, 1.92)):
        for i in range(n):
            p = lambda r, z, k: (0.12 + r * np.cos(t[k]), r * np.sin(t[k]), z)
            k = col if (i // 2) & 1 else W
            m.quad(p(r0, z0, i), p(r1, z1, i), p(r1, z1, i + 1), p(r0, z0, i + 1), k)
    for y in (-1.25, 1.25):                                      # two loungers with towels, out in the sun
        m.box(-0.75, 0.55, y - 0.30, y + 0.30, 0.24, 0.32, W).box(-0.70, 0.50, y - 0.22, y + 0.22, 0.32, 0.34, col)
        m.quad((-0.70, y - 0.30, 0.30), (-0.70, y + 0.30, 0.30), (-1.15, y + 0.30, 0.78), (-1.15, y - 0.30, 0.78), W)
        for x in (-0.6, 0.45): m.box(x - 0.03, x + 0.03, y - 0.28, y + 0.28, 0, 0.25, (0.72, 0.58, 0.40))
    return m.done(True)
def lifeguard():
    m = Mesh(); W, R = (0.93, 0.92, 0.88), (0.66, 0.08, 0.06)
    for x in (-0.6, 0.6):
        for y in (-0.6, 0.6): m.tube((x * 1.35, y * 1.2, 0), (x * 0.9, y * 0.9, 1.9), 0.06, 0.06, W, 6)
    m.box(-0.8, 0.8, -0.8, 0.8, 1.85, 1.97, W).box(-0.75, -0.65, -0.65, 0.65, 1.97, 3.0, R)
    m.box(-0.75, 0.55, -0.65, 0.65, 2.9, 3.0, R).box(-0.55, 0.15, -0.55, 0.55, 2.35, 2.45, R)
    for y in (-0.65, 0.65): m.box(-0.75, 0.55, y - 0.04, y + 0.04, 2.0, 2.5, R)
    for y in (-0.62, 0.62): m.tube((0.55, y, 1.97), (0.55, y, 2.95), 0.04, 0.04, W, 6)
    for k in range(5): m.box(0.88 + (4 - k) * 0.05, 0.94 + (4 - k) * 0.05, -0.35, 0.35, 0.25 + k * 0.35, 0.33 + k * 0.35, W)
    return m.done(True)
def bush(kind):
    r = np.random.default_rng(5 + kind); m = Mesh(); bl = ((0.85, 0.22, 0.28), (0.92, 0.55, 0.62), (0.94, 0.90, 0.86)) if kind else ()
    for c, rad in (((0, 0, 0.32), (0.62, 0.75, 0.62)), ((0.1, 0.7, 0.26), (0.5, 0.5, 0.44)), ((-0.1, -0.72, 0.24), (0.48, 0.52, 0.5))):
        m.leaves(c, rad, 520, r, GREEN if not kind else (0.28, 0.54, 0.21), 0.09, bl)
    return m.done(True)
def planter():
    r = np.random.default_rng(3); m = Mesh(); k = (0.55, 0.53, 0.49)
    m.box(-0.42, 0.42, -0.95, 0.95, 0, 0.50, k).box(-0.46, 0.46, -0.99, 0.99, 0.44, 0.56, (0.64, 0.62, 0.58))
    for y in (-0.55, 0, 0.55): m.leaves((0, y, 0.55), (0.36, 0.42, 0.42), 420, r, GREEN, 0.08, ((0.90, 0.70, 0.12), (0.85, 0.20, 0.18), (0.94, 0.90, 0.86)))
    return m.done()

def signal():
    """pole on the corner, mast arm along +x over the road; yellow heads face +y (the traffic it is for)"""
    m = Mesh(); P, Y, K = (0.36, 0.38, 0.39), (0.86, 0.60, 0.06), (0.05, 0.05, 0.06)
    m.tube((0, 0, 0), (0, 0, 0.45), 0.17, 0.15, P, 10).tube((0, 0, 0.4), (0, 0, 5.7), 0.10, 0.08, P, 10)
    m.tube((0, 0, 5.35), (3.5, 0, 5.62), 0.07, 0.05, P, 8)
    def head(x, z):
        m.box(x - 0.19, x + 0.19, -0.14, 0.14, z - 0.55, z + 0.55, Y).box(x - 0.15, x + 0.15, 0.14, 0.16, z - 0.50, z + 0.50, K)
        for dz, c in ((0.33, (0.30, 0.03, 0.03)), (0, (0.30, 0.20, 0.03)), (-0.33, (0.10, 1.0, 0.45))):
            m.box(x - 0.11, x + 0.11, 0.16, 0.18, z + dz - 0.11, z + dz + 0.11, c)
    head(3.32, 5.2); head(0.30, 3.2)
    return m.done(True)

# name, model, number of stored views over half a turn (0..180 degrees, the rest is drawn mirrored) or 1, camera elevation, m/px
JOBS = [('PROP_TLIGHT', signal, (), 8, 9, 0.045),
        ('PROP_HYDRANT', hydrant, (), 1, 13, 0.024), ('PROP_TRASH', trash, (), 1, 13, 0.026),
        ('ST_UTIL', utility, (), 1, 13, 0.030), ('ST_BAGS', bags, (), 1, 14, 0.030),
        ('ST_BENCH', bench, (), 5, 13, 0.032), ('ST_MAIL', mailbox, (), 5, 13, 0.028), ('ST_NEWS', newsbox, (), 5, 13, 0.028),
        ('ST_PLANTER', planter, (), 3, 13, 0.034), ('ST_BUSH', bush, (0,), 1, 12, 0.036), ('ST_FLOWER', bush, (1,), 1, 12, 0.036),
        ('ST_PICNIC', picnic, (), 3, 12, 0.038), ('ST_GUARD', lifeguard, (), 3, 9, 0.040),
        ('ST_UMBRELLA', umbrella, ((0.72, 0.09, 0.08),), 1, 10, 0.040), ('ST_UMBRELLA1', umbrella, ((0.08, 0.26, 0.62),), 1, 10, 0.040),
        ('ST_UMBRELLA2', umbrella, ((0.92, 0.66, 0.10),), 1, 10, 0.040)]
YAW1 = {'PROP_TRASH': 200, 'ST_UTIL': 150, 'ST_BUSH': 90, 'ST_FLOWER': 90, 'ST_BAGS': 200, 'PROP_HYDRANT': 150,
        'ST_UMBRELLA': 205, 'ST_UMBRELLA1': 155, 'ST_UMBRELLA2': 180}

def shot(job):
    (name, fn, args, n, elev, s), i = job
    m = fn(*args)
    step = {8: 45, 5: 45, 3: 90, 1: 0}[n]
    if name in ('ST_PICNIC', 'ST_PLANTER'): step = 45          # the same from behind
    yaw = np.radians(YAW1.get(name, 180) if n == 1 else i * step)
    ext = float(np.hypot(*(np.abs(m.c[:2]) + m.half[:2]))); w = int(ext * 2.2 / s) // 2 * 2 + 8; up = int((m.half[2] * 2 + ext) / s) + 8
    return name, i, render_frame(m, yaw, np.radians(elev), s, w, up, int(ext / s) + 8, ss=3)

if __name__ == '__main__':
    cfile, hfile, bfile = sys.argv[1:4]
    csrc, hsrc = open(cfile).read(), open(hfile).read()
    if 'ST_BENCH' in hsrc and len(sys.argv) < 5: print('street props already added'); sys.exit(0)
    if not os.path.isdir(os.path.join(ph_props.PH, 'modular_street_seating')):
        sys.exit('run first: python3 tools/fetch_cc0.py fire_hydrant metal_trash_can utility_box_01 modular_street_seating trashbag wooden_picnic_table')
    table = [tuple(int(v) for v in r) for r in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+)\}', csrc.split('spr_frames')[1].split('};')[0])]
    pal15 = [int(v) for v in re.search(r'spr_palette\[\d+\] = \{\s*(.*?)\};', csrc, re.S).group(1).replace('\n', '').split(',') if v.strip()]
    pal = np.array([((c & 31) / 31.0, ((c >> 5) & 31) / 31.0, ((c >> 10) & 31) / 31.0) for c in pal15], np.float32); NCOL = len(pal)
    blob = bytearray(open(bfile, 'rb').read())
    with ProcessPoolExecutor(4) as ex: got = list(ex.map(shot, [(j, i) for j in JOBS for i in range(j[3])]))
    near = lookup(pal[:NCOL - 1] * 31)
    defs, sheet = [], []
    for name, i, (rgb, a, sh, ox, oy, upx) in got:
        q = (np.clip(rgb, 0, 0.999) * 64).astype(int); lab = near[q[..., 0], q[..., 1], q[..., 2]] - 103
        lab[~a] = 0; lab[sh & ~a] = NCOL
        while len(blob) % 4: blob.append(0)
        rec = (lab.shape[1], lab.shape[0], ox, oy, upx, len(blob)); blob += lab.T.tobytes()
        if name.startswith('PROP_'): table[int(re.search(r'#define %s (\d+)' % name, hsrc).group(1)) + i] = rec
        else:
            if i == 0: defs.append((name, len(table)))
            table.append(rec)
        sheet.append((name, lab))
    if len(sys.argv) > 4:
        from PIL import Image
        P = np.vstack([[(0.45, 0.46, 0.48)], pal, np.zeros((256 - NCOL, 3))]); P[NCOL] = (0.2, 0.2, 0.24)
        im = Image.new('RGB', (1500, 1000), (115, 117, 122)); x = y = hh = 0
        for name, lab in sheet:
            t = Image.fromarray((P[lab] * 255).astype(np.uint8)); t = t.resize((t.width * 3, t.height * 3), 0)
            if x + t.width > 1500: x, y, hh = 0, y + hh + 6, 0
            im.paste(t, (x, y)); x += t.width + 8; hh = max(hh, t.height)
        im.save(sys.argv[4]); print(len(table), 'frames', {n: l.shape for n, l in sheet}); sys.exit(0)
    assert len(table) + 3000 < 0x4000, 'frame numbers use 14 bits (borough.py adds 30 cars)'
    while len(blob) % 4: blob.append(0)
    open(bfile, 'wb').write(blob)
    head, rest = csrc.split('const SprFrame spr_frames', 1)
    open(cfile, 'w').write(head + '\n'.join(['const SprFrame spr_frames[%d] = {' % len(table)] + ['  {%d,%d,%d,%d,%d,%d},' % t for t in table]) + '\n};' + rest.split('};', 1)[1])
    hsrc = re.sub(r'#define SPR_NFRAMES \d+', '#define SPR_NFRAMES %d' % len(table), hsrc)
    open(hfile, 'w').write(hsrc.replace('#endif', ''.join('#define %s %d\n' % d for d in defs) + '#endif'))
    print('street props added:', [d[0] for d in defs])
