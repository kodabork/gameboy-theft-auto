# Cars, fourth generation (next version): lofted meshes. Each car is a series of cross-sections from
# nose to tail (lower body tube + greenhouse tube), so panels can be flat, creases crisp, bumpers proud
# and wheel arches cut where real cars have them. Rendered by tools/raster (C, orthographic, same camera
# as sprites_sdf.render), shaded here with the street-panorama reflections from cars3.
# Frame: x forward, y left, z up, metres, origin at the ground under the car's centre.
import os, subprocess, tempfile, numpy as np
from cars3 import HDRI, env_hdri
from sprites_sdf import nrm, f32

HERE = os.path.dirname(os.path.abspath(__file__))
LOOK = bool(os.environ.get('LOOK'))                 # test switch for the look pass
LOOK2 = bool(os.environ.get('LOOK2'))               # look pass 2 (photo comparison): bigger rims in tighter arches, sculpted sides, low spoiler
PR = bool(os.environ.get('CAR_PR'))                  # photoreal path: image-based lighting with real shadows
RASTER = os.path.join(HERE, 'raster')

def curve(pts):
    xs, zs = zip(*sorted(pts))
    return lambda x: np.interp(x, xs, zs)

class MeshCar:
    shadow_off = (0.15, 0.0)
    core_shadow = -0.22
    def __init__(self, spec, paint, **kw):
        self.S = S = dict(spec); S.update(kw)
        self.paint = np.array(paint, f32)
        self.L, self.hw = S['L'], S['W'] / 2
        L2 = self.L / 2
        self.wx = (S['xf'], S['xf'] - S['wb']); self.wr, self.tw = S['wr'] * (1.05 if LOOK2 else 1.0), S['tw']
        self.body = curve(S['body']); self.bot = curve(S['bot'])
        self.roof = curve(S['roof']) if 'roof' in S else None
        self.cowl, self.blx = S['roof'][0][0], S['roof'][-1][0]
        self.build()

    # ------------------------------------------------------------ geometry
    def halfw(self, x):
        """plan half-width: square from above, tight rounded corners, slight nose taper"""
        S, L2 = self.S, self.L / 2
        rc = np.where(x > 0, S.get('rc_f', 0.38), S.get('rc_r', 0.28))
        d = np.clip(np.abs(x) - (L2 - rc), 0, None) / rc
        taper = 1 - S.get('taper', 0.03) * np.clip((x - 0.6) / (L2 - 0.6), 0, 1) ** 2
        return self.hw * taper * np.sqrt(np.clip(1 - d ** 2, 0, 1)) ** 0.9

    def arch_z(self, x):
        """lower edge of the side panel: rises in an arc over each wheel"""
        z = self.bot(x) + 0.0 * x
        for wx in self.wx:
            r = self.wr + self.S.get('arch_gap', 0.018 if LOOK2 else 0.035)
            dx = x - wx
            a = np.where(np.abs(dx) < r, self.wr + np.sqrt(np.clip(r * r - dx * dx, 0, None)), -9)
            z = np.maximum(z, a)
        return z

    def section_low(self, x):
        """lower body cross-section, half (y >= 0), bottom centre -> top centre. returns [(y, z, tag)]"""
        S = self.S
        hw = float(self.halfw(x)); zb = float(self.bot(x)); zt = float(self.body(x)); za = float(self.arch_z(x))
        tuck = S.get('tuck', 0.10 if LOOK2 else 0.05)
        zsh = zb + (zt - zb) * S.get('shoulder', 0.72 if LOOK2 else 0.78)
        well = hw - 0.30
        pts = [(0.0, zb, 'under'), (max(well, 0.02), zb, 'under')]
        za = max(za, zb)                                    # wheel arch: inner liner up to the arch, then out to the lip
        well = max(min(well, hw - tuck - 0.01), 0.0)
        pts[1] = (well, zb, 'under')
        pts += [(well, za, 'liner'), (max(hw - tuck, well), za, 'liner' if za > zb + 0.005 else 'body')]
        zs0 = za
        lo = min(zsh - 0.02, max(zs0 + 0.06, zb + 0.10))
        if LOOK2:                                       # flank curving out to a crisp shoulder line, then rolling in to the belt
            zs_ = max(zsh, lo + 0.04)
            pts += [(hw - tuck * 0.45, lo, 'body'), (hw - tuck * 0.12, (lo + zs_) / 2, 'body'), (hw, zs_ - 0.012, 'body'), (hw - 0.006, zs_ + 0.010, 'body'),
                    (hw - S.get('roll', 0.07) * 0.55, (zs_ + zt) / 2 + 0.01, 'body'), (hw - S.get('roll', 0.07), zt - 0.015, 'body')]
        else:
            pts += [(hw - tuck * 0.2, lo, 'body'), (hw, max(zsh, lo + 0.02), 'body'),          # flank, shoulder crease
                    (hw - S.get('roll', 0.05), zt - 0.015, 'body')]
        bed = S.get('bed')
        if bed and bed[0] <= x <= bed[1] and hw > 0.2:      # open pickup bed: thin side rails, floor lower down
            pts += [(hw - 0.075, zt, 'body'), (hw - 0.085, bed[2], 'bed'), (0.0, bed[2], 'bed')]
        else:
            cr = S.get('crown', 0.012)
            pts += [(hw * 0.55, zt, 'body'), (hw * 0.25, zt + cr * 0.8, 'body'), (0.0, zt + cr, 'body')]
        return pts

    def section_cab(self, x):
        S = self.S
        zr = float(self.roof(x)); zt = float(self.body(x)); hw = float(self.halfw(x))
        if zr < zt + 0.02: return None
        gb, gr = S.get('gh_belt', 0.88), S.get('gh_roof', 0.70)
        return [(0.0, zt - 0.06, 'cab'), (hw * gb, zt - 0.005, 'under'), (hw * gr, zr - 0.06, 'cab'), (hw * gr * 0.80, zr - 0.012, 'roof'), (0.0, zr, 'roof')]

    def build(self):
        L2 = self.L / 2
        t = np.linspace(-1, 1, 140)
        xs = np.sign(t) * np.abs(t) ** 0.8 * L2                # denser near the ends; end rings collapse to zero width
        V, T, TAG = [], [], []
        def loft(sections, xs_):
            # sections: half rings [(y, z, tag)]; a point's tag names the segment that ends at it.
            # Mirrored to full rings (the mirrored segments keep their tags); consecutive rings joined.
            rings, stags = [], []
            for x, sec in zip(xs_, sections):
                half = [(x, y, z) for y, z, tg in sec]
                tg = [t_ for _, _, t_ in sec]
                ring = half + [(x, -y, z) for (x_, y, z) in reversed(half[1:-1])]
                n_h = len(half)
                seg = [tg[i + 1] for i in range(n_h - 1)]                     # half: segment i -> i+1
                seg += [tg[n_h - 1 - i] for i in range(n_h - 1)]             # mirrored side, walking back down
                rings.append(ring); stags.append(seg)
            for a, b, seg in zip(rings[:-1], rings[1:], stags[:-1]):
                n = len(a)
                for k in range(n):
                    k2 = (k + 1) % n
                    p = [a[k], b[k], b[k2], a[k2]]
                    T.append((p[0], p[1], p[2])); TAG.append(seg[k])
                    T.append((p[0], p[2], p[3])); TAG.append(seg[k])
            for ring in (rings[0], rings[-1]):                                # end caps (fan)
                c = tuple(np.mean(ring, 0))
                for k in range(len(ring)):
                    T.append((c, ring[k], ring[(k + 1) % len(ring)])); TAG.append('body')
        loft([self.section_low(x) for x in xs], xs)
        cx = [x for x in xs if self.blx - 0.01 <= x <= self.cowl + 0.01]
        secs = [self.section_cab(x) for x in cx]
        keep = [(x, s) for x, s in zip(cx, secs) if s is not None]
        if keep: loft([s for _, s in keep], [x for x, _ in keep])
        # wheels: 24-sided tyres
        for wx in self.wx:
            for sg in (1, -1):
                yc = sg * (self.hw - self.tw / 2 - self.S.get('inset', 0.02))
                a = np.linspace(0, 2 * np.pi, 25)
                for k in range(24):
                    p0 = (wx + self.wr * np.cos(a[k]), self.wr + self.wr * np.sin(a[k])); p1 = (wx + self.wr * np.cos(a[k + 1]), self.wr + self.wr * np.sin(a[k + 1]))
                    yo, yi = yc + sg * self.tw / 2, yc - sg * self.tw / 2
                    T.append(((p0[0], yo, p0[1]), (p1[0], yo, p1[1]), (wx, yo, self.wr))); TAG.append('wheel')        # outer face
                    T.append(((p0[0], yo, p0[1]), (p0[0], yi, p0[1]), (p1[0], yi, p1[1]))); TAG.append('tread')
                    T.append(((p0[0], yo, p0[1]), (p1[0], yi, p1[1]), (p1[0], yo, p1[1]))); TAG.append('tread')
        def boxm(xa, xb, ya, yb, za, zb, tg):
            q = [(xa, ya, za), (xb, ya, za), (xb, yb, za), (xa, yb, za), (xa, ya, zb), (xb, ya, zb), (xb, yb, zb), (xa, yb, zb)]
            for f in ((0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
                T.append((q[f[0]], q[f[1]], q[f[2]])); TAG.append(tg); T.append((q[f[0]], q[f[2]], q[f[3]])); TAG.append(tg)
        S = self.S
        bx_ = self.wx[0] - S['wb'] * 0.47
        if self.roof is not None:
            rz = float(self.roof(bx_))
            if S.get('police'): boxm(bx_ - 0.12, bx_ + 0.12, -self.hw * 0.60, self.hw * 0.60, rz - 0.01, rz + 0.09, 'lightbar')
            if S.get('taxi'): boxm(bx_ - 0.10, bx_ + 0.10, -0.24, 0.24, rz - 0.01, rz + 0.16, 'taxisign')
            if S.get('ambulance'): pass
            if S.get('rails'):
                gx_ = np.linspace(self.blx, self.cowl, 200); sl_ = np.abs(np.gradient(self.roof(gx_), gx_))
                flat = gx_[sl_ < 0.12]
                if len(flat) > 2:
                    xa_, xb_ = flat.min() + 0.05, flat.max() - 0.05
                    segs = np.linspace(xa_, xb_, 7)
                    for sg in (1, -1):
                        yr = sg * self.hw * S.get('gh_roof', 0.70) * 0.78
                        for a_, b_ in zip(segs[:-1], segs[1:]):
                            rz_ = float(self.roof((a_ + b_) / 2)) - 0.01
                            boxm(a_, b_, min(yr, yr + sg * 0.035), max(yr, yr + sg * 0.035), rz_, rz_ + 0.05, 'trim')
        if S.get('scoop'):
            hz_ = float(self.body(self.cowl + 0.55))
            boxm(self.cowl + 0.25, self.cowl + 0.85, -0.22, 0.22, hz_ - 0.02, hz_ + 0.06, 'body')
        if S.get('lip'):
            if self.L / 2 + self.blx < 0.30:                # hatch: spoiler over the rear window, at the roof edge
                xr_ = self.blx + 0.18; rz_ = float(self.roof(xr_)); wv = float(self.halfw(xr_)) * S.get('gh_roof', 0.70)
                boxm(xr_ - 0.10, xr_ + 0.12, -wv, wv, rz_ - 0.02, rz_ + 0.03, 'body')
            else:
                xl_ = -self.L / 2 + 0.12; dz = float(self.body(xl_)); wv = float(self.halfw(xl_)) - 0.08
                boxm(xl_ - 0.08, xl_ + 0.06, -wv, wv, dz, dz + 0.035, 'body')
        if S.get('bullbar'):
            boxm(self.L / 2 + 0.02, self.L / 2 + 0.10, -self.hw * 0.55, self.hw * 0.55, 0.30, 0.75, 'trim')
        if S.get('wing'):
            dz = float(self.body(-self.L / 2 + 0.25))
            if LOOK2:                                     # a low spoiler on the boot lid, as real tuners have
                boxm(-self.L / 2 + 0.06, -self.L / 2 + 0.26, -self.hw + 0.10, self.hw - 0.10, dz + 0.07, dz + 0.10, 'body')
                for sg in (1, -1): boxm(-self.L / 2 + 0.12, -self.L / 2 + 0.20, sg * self.hw * 0.62 - 0.02, sg * self.hw * 0.62 + 0.02, dz - 0.02, dz + 0.08, 'body')
            else:
                boxm(-self.L / 2 + 0.08, -self.L / 2 + 0.30, -self.hw + 0.06, self.hw - 0.06, dz + 0.20, dz + 0.24, 'trim')
                for sg in (1, -1): boxm(-self.L / 2 + 0.15, -self.L / 2 + 0.22, sg * self.hw * 0.62 - 0.02, sg * self.hw * 0.62 + 0.02, dz - 0.02, dz + 0.21, 'trim')
        if self.S.get('box'):                              # cargo box (box truck / ambulance body)
            (xa, xb), (za, zb) = self.S['box']; ya, yb = -self.hw + 0.01, self.hw - 0.01
            q = [(xa, ya, za), (xb, ya, za), (xb, yb, za), (xa, yb, za), (xa, ya, zb), (xb, ya, zb), (xb, yb, zb), (xa, yb, zb)]
            for f in ((0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
                T.append((q[f[0]], q[f[1]], q[f[2]])); TAG.append('box'); T.append((q[f[0]], q[f[2]], q[f[3]])); TAG.append('box')
        # mirrors
        mx = self.cowl - 0.12; mz = float(self.body(mx)) + 0.07
        for sg in (1, -1):
            y0, y1 = sg * (self.hw * self.S.get('gh_belt', 0.88) - 0.02), sg * (self.hw + 0.10)
            box = [(mx - 0.05, mx + 0.05), (min(y0, y1), max(y0, y1)), (mz - 0.05, mz + 0.05)]
            (xa, xb), (ya, yb), (za, zb) = box
            q = [(xa, ya, za), (xb, ya, za), (xb, yb, za), (xa, yb, za), (xa, ya, zb), (xb, ya, zb), (xb, yb, zb), (xa, yb, zb)]
            for f in ((0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
                T.append((q[f[0]], q[f[1]], q[f[2]])); TAG.append('mirror'); T.append((q[f[0]], q[f[2]], q[f[3]])); TAG.append('mirror')
        self.tris = np.array(T, np.float32)
        self.tags = np.array(TAG)
        # smooth vertex normals within a tag (creases between tags stay sharp)
        n = np.cross(self.tris[:, 1] - self.tris[:, 0], self.tris[:, 2] - self.tris[:, 0])
        self.fn = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        key = {}
        vn = np.zeros((len(self.tris), 3, 3), np.float32)
        for i in range(len(self.tris)):
            for j in range(3):
                k = (tuple(np.round(self.tris[i, j], 4)), self.tags[i])
                key.setdefault(k, []).append((i, j))
        for k, lst in key.items():
            acc = np.zeros(3, np.float32)
            for i, j in lst:
                if np.dot(self.fn[i], self.fn[lst[0][0]]) > 0.5 or True: acc += self.fn[i]
            acc /= max(np.linalg.norm(acc), 1e-9)
            for i, j in lst:
                vn[i, j] = acc if np.dot(acc, self.fn[i]) > 0.80 else self.fn[i]     # keep hard edges sharp
        self.vn = vn

    def cache_key(self):
        return repr(('MeshCar', sorted((k, v) for k, v in self.S.items() if not callable(v)), self.paint.tolist())).encode()
    def top_z(self): return float(self.tris[..., 2].max())

    def footprint(self, gx, gy):
        q = np.stack([np.abs(gx) - (self.L / 2 - 0.12), np.abs(gy) - (self.hw - 0.05)], -1)
        return np.sqrt((np.maximum(q, 0) ** 2).sum(-1)) + np.minimum(q.max(-1), 0)

    # ------------------------------------------------------------ render
    def render_mesh(self, yaw, elev, s, w_sq, rows_up, rows_down, shadow=True):
        if PR: return self.render_pr(yaw, elev, s, w_sq, rows_up, rows_down, shadow)
        return self.render_studio(yaw, elev, s, w_sq, rows_up, rows_down, shadow)

    def render_studio(self, yaw, elev, s, w_sq, rows_up, rows_down, shadow=True):
        H = rows_up + rows_down
        with tempfile.TemporaryDirectory() as td:
            tp, vp, op = os.path.join(td, 't.bin'), os.path.join(td, 'v.txt'), os.path.join(td, 'o.bin')
            with open(tp, 'wb') as f:
                np.array([len(self.tris)], np.int32).tofile(f); self.tris.reshape(-1).astype(np.float32).tofile(f)
            open(vp, 'w').write('%.10g %.10g %.10g %d %d %d' % (float(yaw), float(elev), float(s), w_sq, rows_up, rows_down))
            subprocess.run([RASTER, tp, vp, op], check=True)
            buf = np.fromfile(op, np.float32)
        N = H * w_sq
        tri = buf[:N].view(np.int32).reshape(H, w_sq)
        b1, b2 = buf[N:2 * N].reshape(H, w_sq), buf[2 * N:3 * N].reshape(H, w_sq)
        depth = buf[3 * N:4 * N].reshape(H, w_sq)
        hit = tri >= 0
        rgb = np.zeros((H, w_sq, 3), f32)
        ce, se = np.cos(elev), np.sin(elev)
        d = np.array((ce, 0, -se), f32)
        cy, sy = np.cos(-yaw), np.sin(-yaw)
        R = np.array(((cy, -sy, 0), (sy, cy, 0), (0, 0, 1)), f32)
        dl = R @ d                                            # view direction in the model frame
        if hit.any():
            ti = tri[hit]; w1 = b1[hit][:, None]; w2 = b2[hit][:, None]; w0 = 1 - w1 - w2
            P = self.tris[ti, 0] * w0 + self.tris[ti, 1] * w1 + self.tris[ti, 2] * w2
            Nn = nrm(self.vn[ti, 0] * w0 + self.vn[ti, 1] * w1 + self.vn[ti, 2] * w2)
            Nn = np.where(((Nn * dl).sum(-1) > 0)[:, None], -Nn, Nn)       # face the camera
            # screen-space ambient occlusion from the depth buffer
            ao = np.ones((H, w_sq), f32)
            dz = np.where(hit, depth, depth[hit].max() + 0.5)
            for r_ in (2, 4, 8):
                acc = np.zeros_like(ao)
                for ox, oy in ((r_, 0), (0, r_), (r_, r_), (r_, -r_)):
                    a_ = np.roll(np.roll(dz, oy, 0), ox, 1); b_ = np.roll(np.roll(dz, -oy, 0), -ox, 1)
                    acc += np.clip((dz - (a_ + b_) / 2) / (r_ * s * 1.5), 0, 1)     # concave only: both sides nearer
                ao -= acc / 4 * 0.30
            ao = np.clip(ao, 0.35, 1)
            ao[tri >= 0] = np.where(self.tags[tri[tri >= 0]] == 'box', 1.0, ao[tri >= 0])
            ao = ao[hit]
            if hasattr(self, "rest"):
                # Bind garment patterns to the undeformed surface, including in a tumble.
                uv = self.rest[np.minimum(ti, len(self.rest)-1)]
                self.cloth_xyz = uv[:,0]*w0 + uv[:,1]*w1 + uv[:,2]*w2
            rgb[hit] = self.shade(P, Nn, np.tile(dl, (len(P), 1)), self.tags[ti], ao)
        # ground shadow like sprites_sdf.render
        j, i = np.mgrid[0:H, 0:w_sq].astype(f32)
        u = (i - w_sq / 2 + 0.5) * s; v = (rows_up - j - 0.5) * s
        right = np.array((0, -1, 0), f32); up = np.array((se, 0, ce), f32)
        o = (u[..., None] * right + v[..., None] * up - d * 15).reshape(-1, 3) @ R.T
        tg = o[:, 2] / max(-dl[2], 1e-4); g = o + dl * tg[:, None]
        fd = self.footprint(g[:, 0] + self.shadow_off[0], g[:, 1] + self.shadow_off[1]).reshape(H, w_sq)
        shad = (~hit) & (fd < 0.12) if shadow else np.zeros_like(hit)
        cshad = (~hit) & (fd < self.core_shadow) if shadow else np.zeros_like(hit)
        return rgb, hit, shad, cshad

    # ------------------------------------------------------------ surface
    def shade(self, p, n, view, tag, ao):
        S = self.S
        x, y, z = p[:, 0], p[:, 1], p[:, 2]; ay = np.abs(y)
        nx, ny, nz = n[:, 0], n[:, 1], n[:, 2]
        N = len(x); L2 = self.L / 2
        alb = np.tile(self.paint, (N, 1)); mat = np.zeros(N, np.int32)
        zb = self.bot(x); zt = self.body(x); hwx = self.halfw(x)
        CH, DARK, LENS, BULB, AMBER = (0.78, 0.79, 0.82), (0.03, 0.03, 0.035), (0.20, 0.22, 0.26), (1.0, 1.0, 0.96), (1.0, 0.56, 0.10)
        def put(m, col, mt): alb[m] = col; mat[m] = mt
        cab = tag == 'cab'
        put(tag == 'liner', (0.02, 0.02, 0.02), 5); put(tag == 'under', (0.03, 0.03, 0.03), 5)
        put(tag == 'bed', (0.07, 0.07, 0.075), 5)
        put(tag == 'trim', (0.04, 0.04, 0.045), 5)
        lb = tag == 'lightbar'; put(lb & (y > 0), (0.95, 0.12, 0.10), 4); put(lb & (y <= 0), (0.15, 0.30, 0.98), 4)
        put(tag == 'taxisign', (0.96, 0.92, 0.70), 4)
        if S.get('box_col') is not None: put(tag == 'box', np.array(S['box_col'], f32), 9)        # matte cargo box
        # greenhouse: glass with dark pillars (A at the windscreen edges, B between the doors, C at the back)
        side = np.abs(ny) > 0.5
        b_x = self.wx[0] - S['wb'] * 0.47
        pillar_b = cab & side & (np.abs(x - b_x) < 0.055) & (S.get('doors', 4) == 4)
        c_len = S.get('c_pillar', 0.30)
        pillar_c = cab & side & (x < self.blx + c_len)
        put(cab, (0.02, 0.025, 0.03), 1)
        # windscreen and rear window: the steep parts of the roof surface
        gx_ = np.linspace(self.blx, self.cowl, 400); gz_ = self.roof(gx_)
        slope = np.interp(x, gx_, np.gradient(gz_, gx_))
        roofz = self.roof(x)
        screen = (tag == 'roof') & (np.abs(slope) > 0.30) & (z > zt + 0.03) & (ay < hwx * S.get('gh_roof', 0.7) * 0.92)
        put(screen, (0.02, 0.025, 0.03), 1)
        put((tag == 'roof') & (np.abs(slope) > 0.30) & ~screen, DARK, 5)
        # interior through the side glass: seat backs and headrests
        hz = z - zt
        for sx in ([self.cowl - 0.75, self.cowl - 1.55] if S.get('doors', 4) == 4 else [self.cowl - 0.80]):
            alb[cab & side & (np.abs(x - sx) < 0.17) & (hz < 0.20)] = (0.10, 0.10, 0.11)
            alb[cab & side & ((((x - sx - 0.02) / 0.09) ** 2 + ((hz - 0.27) / 0.075) ** 2) < 1)] = (0.12, 0.12, 0.13)
        put(pillar_b, DARK, 5)
        if S.get('blind'): put(cab & side & (x < L2 - S['blind']), self.paint, 0)      # cargo van: blind sides
        if S.get('vinyl'): put((tag == 'roof') & (np.abs(slope) <= 0.30), (0.05, 0.04, 0.035), 5)
        if S.get('sunroof'): put((tag == 'roof') & (np.abs(slope) <= 0.12) & (ay < 0.38) & (x < self.cowl - 0.85) & (x > self.cowl - 1.55), (0.03, 0.035, 0.04), 1)
        put(pillar_c, self.paint, 0)
        frame = cab & side & ((z - zt) < 0.035)
        put(frame, CH if S.get('chrome_trim') else DARK, 7 if S.get('chrome_trim') else 5)
        # body: front and rear faces
        body = tag == 'body'
        front = body & (nx > 0.45) & (x > L2 - 0.6); rear = body & (nx < -0.45) & (x < -L2 + 0.6)
        fz = z - zb
        hood = float(self.body(L2 - 0.15)) - float(self.bot(L2 - 0.15)); deck = float(self.body(-L2 + 0.15)) - float(self.bot(-L2 + 0.15))
        # ---- headlights (style 'hl')
        hls = S.get('hl', 'rect')
        lh = S.get('lamp_h', 0.11); lz1 = hood - S.get('lamp_top', 0.06); lz0 = lz1 - lh
        y0, y1 = self.hw * S.get('lamp_y0', 0.45), self.hw * S.get('lamp_y1', 0.90)
        uu = (ay - y0) / (y1 - y0)
        sw = {'swept': 0.09, 'slim': 0.05}.get(hls, 0.03)
        vv = (fz - lz0 - sw * np.clip(uu, 0, 1)) / lh
        inbox = front & (uu > 0) & (uu < 1) & (vv > 0) & (vv < 1)
        def disc(cu, cv, r): return np.sqrt(((uu - cu) * (y1 - y0)) ** 2 + ((vv - cv) * lh) ** 2) < r
        hl = np.zeros_like(front)
        if hls in ('rect', 'swept', 'slim'):
            hl = inbox & (vv > (0.35 * uu if hls == 'swept' else 0))
            put(hl, LENS, 1)
            put(hl & disc(0.30, 0.55, lh * 0.28), BULB, 4)
            if hls != 'slim': put(hl & disc(0.62, 0.55, lh * 0.22), (0.80, 0.81, 0.84), 7)
            put(hl & (uu > 0.84), AMBER, 8)
            if hls == 'slim': put(front & (uu > -0.05) & (uu < 1.0) & (np.abs(vv + 0.25) < 0.18), (0.95, 0.97, 1.0), 4)
        elif hls == 'round2':
            hl = front & disc(0.5, 0.5, lh * 0.55)
            put(front & disc(0.5, 0.5, lh * 0.66) & ~hl, CH, 7); put(hl, (0.80, 0.82, 0.86), 7); put(front & disc(0.5, 0.5, lh * 0.22), BULB, 4)
        elif hls == 'round4':
            for cu in (0.26, 0.74):
                d_ = front & disc(cu, 0.5, lh * 0.48); hl |= d_
                put(front & disc(cu, 0.5, lh * 0.58) & ~d_, CH, 7); put(d_, (0.80, 0.82, 0.86), 7); put(front & disc(cu, 0.5, lh * 0.18), BULB, 4)
        elif hls == 'square4':
            for c0, c1 in ((0.02, 0.48), (0.52, 0.98)):
                m_ = inbox & (uu > c0) & (uu < c1) & (vv > 0.08) & (vv < 0.92); hl |= m_
                put(m_, (0.82, 0.84, 0.88), 7); put(m_ & disc((c0 + c1) / 2, 0.5, lh * 0.18), BULB, 4)
            put(inbox & ~hl, CH, 7)
        elif hls == 'stack':
            hl = inbox; put(inbox & (vv > 0.40), (0.82, 0.84, 0.88), 7); put(inbox & disc(0.45, 0.70, lh * 0.16), BULB, 4); put(inbox & (vv <= 0.34), AMBER, 8)
        elif hls == 'popup':                                # closed pop-ups: seams on the hood, slim bumper lamps
            seam = body & (nz > 0.55) & (x > L2 - 0.55) & (x < L2 - 0.12) & (np.abs(ay - self.hw * 0.66) < self.hw * 0.21) & \
                   ~((x > L2 - 0.54) & (x < L2 - 0.13) & (np.abs(ay - self.hw * 0.66) < self.hw * 0.21 - 0.014))
            put(seam, DARK, 5)
            hl = front & (uu > 0.1) & (uu < 1) & (fz > 0.18) & (fz < 0.23); put(hl, (0.85, 0.86, 0.88), 4); put(hl & (uu > 0.6), AMBER, 8)
        elif hls == 'hidden':                               # lamps tucked behind the grille bars
            hl = inbox; put(inbox, DARK, 5); put(inbox & (((fz * 60).astype(np.int32) & 1) == 0), (0.25, 0.25, 0.27), 7)
        # ---- grille (style 'gr')
        grs = S.get('gr', 'bars')
        gy = self.hw * S.get('grille_w', 0.40); gh_ = S.get('grille_h', 0.26)
        gz0, gz1 = hood - gh_ - 0.04, hood - 0.05
        gr = front & (ay < gy) & (fz > gz0) & (fz < gz1) & ~hl
        if grs == 'twin': gr &= ay > 0.05
        if grs != 'none':
            put(gr, DARK, 5)
            if grs in ('bars', 'big', 'twin'): alb[gr & ((((fz * (45 if grs != 'big' else 25)).astype(np.int32)) & 1) == 0)] = (0.14, 0.14, 0.15) if grs != 'big' else CH
            elif grs == 'vbars': put(gr & ((((ay * 40).astype(np.int32)) & 1) == 0), CH, 7)
            elif grs == 'mesh': alb[gr & (((((fz * 60).astype(np.int32)) + ((ay * 60).astype(np.int32))) & 1) == 0)] = (0.13, 0.13, 0.14)
            elif grs == 'egg': alb[gr & (((((fz * 22).astype(np.int32)) & 1) == 0) | ((((ay * 22).astype(np.int32)) & 1) == 0))] = (0.55, 0.56, 0.58)
            elif grs == 'slot': put(gr & (fz > gz1 - 0.05), DARK, 5); put(gr & (fz <= gz1 - 0.05), self.paint, 0)
            if S.get('grille_chrome') or grs == 'big':
                ring = front & (ay < gy + 0.025) & (fz > gz0 - 0.025) & (fz < gz1 + 0.02) & ~gr & ~hl
                put(ring, CH, 7)
        lower = front & (ay < self.hw * S.get('intake_w', 0.62)) & (fz > 0.05) & (fz < 0.16)
        put(lower, DARK, 5)
        if S.get('fog'): put(front & (np.abs(ay - self.hw * 0.72) < 0.05) & (np.abs(fz - 0.11) < 0.035), (0.90, 0.90, 0.85), 4)
        put(front & (nx > 0.85) & (ay < 0.26) & (fz > 0.17) & (fz < 0.28) & ~gr & ~hl & (S.get('front_plate', True)), (0.86, 0.86, 0.82), 9)
        # ---- tail lights (style 'tl')
        tls = S.get('tl', 'corner')
        th = S.get('tail_h', 0.20); tz1 = deck - 0.04; tz0 = tz1 - th
        RED, BRIGHT = (0.55, 0.03, 0.03), (0.85, 0.10, 0.08)
        band = rear & (fz > tz0) & (fz < tz1)
        if tls == 'bar': tl = band & (ay < self.hw * 0.97)
        elif tls == 'thin': tl = rear & (np.abs(fz - tz1 + 0.03) < 0.022)
        elif tls == 'corner': tl = band & (ay > self.hw * S.get('tail_y0', 0.50))
        elif tls == 'vertical': tl = rear & (ay > self.hw * 0.80) & (fz > deck * 0.40) & (fz < tz1 + 0.02)
        elif tls == 'L': tl = band & (ay > self.hw * 0.55) & ((fz > tz1 - 0.06) | (ay > self.hw * 0.82))
        elif tls in ('round4', 'round2'):
            cs = (0.62, 0.84) if tls == 'round4' else (0.76,)
            tl = np.zeros_like(rear)
            for c_ in cs: tl |= rear & (np.sqrt((ay - self.hw * c_) ** 2 + (fz - (tz0 + tz1) / 2) ** 2) < min(th * 0.55, 0.075))
        elif tls == 'strip3': tl = band & (ay > self.hw * 0.15) & ((((ay / self.hw) * 7).astype(np.int32) % 2) == 0)
        else: tl = band & (ay > self.hw * 0.5)
        put(tl, RED, 6)
        alb[tl & (np.abs(fz - (tz0 + tz1) / 2) < max(th * 0.18, 0.012))] = BRIGHT
        if tls in ('corner', 'L', 'bar', 'wrap'):
            put(body & side & (x < -L2 + 0.16) & (fz > tz0) & (fz < tz1), RED, 6)            # wraps round the corner
        if tls == 'bar': put(tl & (ay < self.hw * 0.45) & (np.abs(fz - (tz0 + tz1) / 2) > th * 0.2), (0.30, 0.02, 0.02), 6)
        put(rear & (nx < -0.85) & (ay < 0.27) & (fz > deck * 0.42) & (fz < deck * 0.42 + 0.12) & ~tl, (0.88, 0.88, 0.84), 9)
        if S.get('pipes'):
            for sg in ((1, -1) if S['pipes'] == 2 else (1,)):
                put(rear & (np.sqrt((y * sg - self.hw * 0.55) ** 2 + (fz - 0.09) ** 2) < 0.035), (0.70, 0.70, 0.72), 7)
        # bumpers: lower black lip, optional chrome strip
        lip = body & (fz < 0.06)
        put(lip, DARK, 5)
        if S.get('chrome_bumper'):
            put((front | rear) & (fz > 0.14) & (fz < 0.20), CH, 7)
        # side: rocker, door seams, handles, crease
        sideb = body & side
        put(sideb & (z < zb + S.get('rocker', 0.06)), DARK, 5)
        seams = [self.cowl - 0.05, b_x + 0.02, self.blx + 0.10] if S.get('doors', 4) == 4 else [self.cowl - 0.05, self.cowl - 1.25]
        for sx in seams:
            m = sideb & (np.abs(x - sx) < (0.016 if LOOK else 0.011)) & (z > zb + 0.08)
            alb[m] *= 0.15 if LOOK else 0.35
        for hx in seams[:2]:
            put(sideb & (np.abs(x - (hx - 0.24)) < 0.055) & (np.abs(z - (zt - 0.10)) < 0.017), CH if S.get('chrome_trim') else DARK, 7 if S.get('chrome_trim') else 5)
        if S.get('police'):
            put(body & side & (x > self.blx + 0.05) & (x < self.cowl - 0.10) & (z > zb + 0.12) & (z < zt - 0.05), (0.86, 0.86, 0.86), 0)
        if S.get('taxi'):
            chk = body & side & (np.abs(z - (zt - 0.20)) < 0.03) & (((x * 10).astype(np.int32) & 1) == 0)
            put(chk, (0.08, 0.08, 0.08), 0)
        if S.get('ambulance'):
            bxt = tag == 'box'
            put(bxt & (np.abs(z - 1.55) < 0.10), (0.85, 0.10, 0.08), 0)
        if S.get('stripe') is not None:
            put(body & (nz > 0.3) & (ay > 0.08) & (ay < 0.24), np.array(S['stripe'], f32), 0)
        # mirrors: body-coloured shell, dark glass facing back
        mir = tag == 'mirror'
        put(mir & (nx < -0.3), (0.06, 0.06, 0.07), 1)
        # ---- wheels (style 'wh')
        wh = (tag == 'wheel') | (tag == 'tread')
        put(wh, (0.045, 0.045, 0.05), 2)
        wxs = np.array(self.wx, f32)
        k = np.argmin(np.abs(x[:, None] - wxs[None, :]), 1)
        dx = x - wxs[k]; dz = z - self.wr; rad = np.sqrt(dx ** 2 + dz ** 2)
        face = tag == 'wheel'
        whs = S.get('wh', 'spoke5')
        rim_r = self.wr * S.get('rim', {'steel': 0.62, 'hubcap': 0.64, 'dish': 0.74, 'truck': 0.62}.get(whs, 0.70)) * (1.09 if LOOK2 and whs not in ('steel', 'hubcap', 'truck') else 1.0)
        rim = face & (rad < rim_r)
        ang = np.arctan2(dz, dx)
        def spokes(n_, w_): return np.abs(((ang * n_ / (2 * np.pi)) % 1.0) - 0.5) < (w_ * 1.4 if LOOK else w_)
        SIL, DK = np.array(S.get('alloy', (0.62, 0.63, 0.66)), f32), ((0.20, 0.20, 0.22) if LOOK else (0.10, 0.10, 0.11))
        put(rim, DK, 5)
        if whs == 'steel':
            put(rim, (0.12, 0.12, 0.13), 3); put(rim & (rad < rim_r * 0.40), (0.62, 0.63, 0.66), 7)
            put(rim & (np.abs(rad - rim_r * 0.65) < rim_r * 0.06) & spokes(6, 0.22), (0.02, 0.02, 0.02), 5)
        elif whs == 'hubcap':
            put(rim, (0.70, 0.71, 0.73), 3); put(rim & spokes(8, 0.10) & (rad > rim_r * 0.35), (0.40, 0.40, 0.42), 3); put(rim & (rad < rim_r * 0.20), (0.30, 0.30, 0.32), 3)
        elif whs == 'spoke5': put(rim & (spokes(5, 0.20) | (rad < rim_r * 0.28) | (rad > rim_r * 0.86)), SIL, 3)
        elif whs == 'multi': put(rim & (spokes(10, 0.15) | (rad < rim_r * 0.25) | (rad > rim_r * 0.88)), SIL, 3)
        elif whs == 'mesh': put(rim & ((spokes(14, 0.14) & spokes(7, 0.45)) | (rad < rim_r * 0.22) | (rad > rim_r * 0.88) | (np.abs(rad - rim_r * 0.55) < 0.008)), SIL, 3)
        elif whs == 'rally':
            put(rim, (0.75, 0.76, 0.79), 7); put(rim & spokes(5, 0.14) & (rad > rim_r * 0.45) & (rad < rim_r * 0.82), DK, 5); put(rim & (rad < rim_r * 0.18), (0.20, 0.20, 0.22), 5)
        elif whs == 'dish':
            put(rim & (rad > rim_r * 0.62), (0.82, 0.83, 0.86), 7); put(rim & (rad <= rim_r * 0.62) & spokes(6, 0.22), SIL, 3)
        elif whs == 'truck':
            put(rim, (0.60, 0.61, 0.63), 3); put(rim & (rad < rim_r * 0.35), (0.25, 0.25, 0.27), 5)
            put(rim & (np.abs(rad - rim_r * 0.48) < 0.012) & spokes(8, 0.18), (0.80, 0.81, 0.83), 7)
        elif whs == 'turbine': put(rim & (spokes(16, 0.30) | (rad > rim_r * 0.88)), SIL, 3); put(rim & (rad < rim_r * 0.24), (0.15, 0.15, 0.17), 5)
        put(rim & (rad > rim_r * 0.92) & (whs not in ('steel', 'hubcap')), (0.80, 0.81, 0.84), 7)
        put(face & (rad > rim_r) & (rad < self.wr - 0.03), (0.075, 0.075, 0.08), 2)
        if S.get('whitewall'): put(face & (rad > rim_r + 0.02) & (rad < rim_r + 0.07), (0.80, 0.80, 0.78), 4)
        # ---- extras
        if S.get('two_tone') is not None: put(body & side & (z < zb + 0.32) & (z > zb + S.get('rocker', 0.06)), np.array(S['two_tone'], f32), 0)
        if S.get('moulding'): put(body & side & (np.abs(z - (zb + 0.36)) < 0.03) & (np.abs(x) < L2 - 0.25), (0.05, 0.05, 0.055), 5)
        if S.get('wood'): put(body & side & (z > zb + 0.14) & (z < zt - 0.08) & (np.abs(x) < L2 - 0.30), (0.42, 0.25, 0.12), 5)
        if S.get('vent'): put(body & side & (np.abs(x - (self.wx[0] - self.wr - 0.25)) < 0.09) & (np.abs(z - (zb + 0.38)) < 0.04) & ((((x * 40).astype(np.int32)) & 1) == 0), DARK, 5)
        if S.get('louvres'): put(screen & (x < 0) & ((((x * 25).astype(np.int32)) & 1) == 0), DARK, 5)
        if S.get('hood_black'): put(body & (nz > 0.6) & (x > self.cowl) & (ay < self.hw * 0.75), (0.04, 0.04, 0.045), 5)
        # road grime low on the paint
        low = mat == 0
        g_ = np.clip(1 - (z - zb) / 0.35, 0, 1) * (0.08 if LOOK else 0.20)
        for wx in self.wx:
            rr = np.sqrt((x - wx) ** 2 + (z - self.wr) ** 2)
            g_ = np.maximum(g_, np.clip(1 - (rr - self.wr) / 0.22, 0, 1) * (0.10 if LOOK else 0.26))
        alb[low] = alb[low] * (1 - g_[low, None]) + np.array((0.30, 0.27, 0.22), f32) * g_[low, None]
        if getattr(self, '_pr', False): return alb, mat
        return self.light(n, view, alb, mat, ao, z)

    def light(self, n, view, alb, mat, ao, z):
        vh = view[0].copy(); vh[2] = 0; vh = vh / max(np.linalg.norm(vh), 1e-6)
        Ls = nrm(-vh * 0.55 + np.array((0, 0, 0.85), f32))
        diff = np.clip((n * Ls).sum(-1), 0, 1)[:, None]
        ao = ao[:, None]
        gnd = np.clip(z[:, None] / 0.35, 0, 1)
        sky = 0.55 + 0.45 * n[:, 2:3]
        sunc = np.array((1.00, 0.95, 0.86), f32); skyc = np.array((0.55, 0.64, 0.80), f32); bnc = np.array((0.34, 0.31, 0.27), f32)
        amb = (0.32 * sky * skyc + 0.10 * (1 - n[:, 2:3]) * bnc) * (0.5 + 0.5 * gnd)
        base = alb * (amb * ao + 0.86 * diff * sunc * (0.6 + 0.4 * ao))
        r = view - 2 * (view * n).sum(-1)[:, None] * n
        cosv = np.clip(-(view * n).sum(-1), 0, 1)
        F = (0.04 + 0.96 * (1 - cosv) ** 5)[:, None]
        envc = env_hdri(r, vh) if HDRI is not None else np.full_like(r, 0.6)
        h = nrm(Ls - view); sp = np.clip((n * h).sum(-1), 0, 1)[:, None]
        m = mat[:, None]
        envp = envc * 0.6 + envc.mean(-1, keepdims=True) * 0.4          # clear coat: reflections a little less blue than the sky
        paint = base * 0.92 + envp * (0.05 + 0.45 * F) * ao + (1.0 * sp ** 150 + 0.18 * sp ** 14) * ao
        sky_t = np.clip(r[:, 2:3] * 2.0, 0, 1)
        glass = alb + (envc * (0.18 + 0.65 * F) * (0.5 + 0.5 * sky_t) + 0.9 * sp ** 200) * np.clip(n[:, 2:3] * 1.4, 0.30, 1)
        out = np.where(m == 0, paint, base + envc * 0.04)
        out = np.where(m == 1, glass, out)
        out = np.where(m == 2, base * 0.9 + 0.05 * sp ** 6, out)
        out = np.where(m == 3, base * 0.5 + envc * 0.45 * ao + 0.7 * sp ** 40, out)
        out = np.where(m == 4, alb * 0.85 + 0.15 + 0.5 * sp ** 30, out)
        out = np.where(m == 6, base * 1.15 + envc * (0.10 + 0.4 * F) + 0.6 * sp ** 60, out)
        out = np.where(m == 7, alb * 0.15 + envc * 0.75 * ao + 0.9 * sp ** 60, out)
        out = np.where(m == 8, alb * 0.8 + 0.1, out)
        out = np.where(m == 9, base * 1.1 + 0.05, out)
        return np.clip(out, 0, 1)

# ------------------------------------------------------------------ models (original designs, real proportions)
MODELS = {
    # 2010s mid-size sedan: long fast windscreen, short deck, high belt
    'sedan_modern': dict(L=4.88, W=1.85, wb=2.83, xf=1.43, wr=0.34, tw=0.23,
        body=[(2.44, 0.52), (2.40, 0.74), (2.25, 0.80), (1.80, 0.86), (1.05, 0.98), (0.95, 1.00), (-1.55, 1.07), (-2.15, 1.06), (-2.36, 1.03), (-2.44, 0.84)],
        bot=[(2.44, 0.24), (2.20, 0.17), (-2.20, 0.17), (-2.44, 0.26)],
        roof=[(0.95, 1.00), (0.60, 1.21), (0.15, 1.42), (-0.35, 1.45), (-0.85, 1.41), (-1.20, 1.25), (-1.55, 1.07)],
        gh_belt=0.86, gh_roof=0.66, lamp_h=0.10, lamp_y0=0.48, lamp_y1=0.92, drl=True, grille_w=0.42, grille_h=0.22, tail_h=0.16, c_pillar=0.38),
}


# ====================================================================== photoreal rendering
# Lighting comes from the street panorama in every direction (shadowed by the car itself, tested
# against orthographic depth maps rendered from each light direction), plus a sun placed above and
# behind the camera. Everything is computed in linear light and film-tone-mapped at the end.
# Directions are generated in mirror pairs about the view plane, so the frame for heading -a is still
# the mirror image of +a (the game stores only half the headings).
_PRE = {}
def hdri_level(k):
    """the panorama blurred for rougher reflections: level 0 sharp, 1 glossy, 2 rough, 3 diffuse-ish"""
    if k not in _PRE:
        from PIL import Image, ImageFilter
        base = np.minimum(HDRI, 4.0)
        if k == 0: _PRE[k] = base
        else:
            r = (0, 4, 14, 40)[k]
            Hh, Ww = base.shape[:2]; f_ = r                          # blur by shrinking and growing back
            ch = []
            for c in range(3):
                im = Image.fromarray(base[..., c].astype(np.float32), 'F')
                im = im.resize((max(4, Ww // f_), max(2, Hh // f_)), Image.BOX).resize((Ww, Hh), Image.BILINEAR)
                ch.append(np.asarray(im))
            _PRE[k] = np.stack(ch, -1).astype(np.float32)
    return _PRE[k]
def env_lvl(r, vh, k):
    H_ = hdri_level(k)
    right = np.array((-vh[1], vh[0], 0.0), np.float32)
    f = r @ vh.astype(np.float32); s_ = r @ right; z = np.clip(r[:, 2], -1, 1)
    H, W = H_.shape[:2]
    yy = np.clip(((0.5 - np.arcsin(z) / np.pi) * H).astype(int), 0, H - 1)
    out = 0
    for sg in (1, -1):
        xx = ((((np.arctan2(sg * s_, f)) / (2 * np.pi)) + 0.5) * W).astype(int) % W
        out = out + H_[yy, xx]
    return out * 0.5

def lin(c): return np.clip(c, 0, 1) ** 2.2
def aces(x):
    a, b, c, d, e = 2.51, 0.03, 2.43, 0.59, 0.14
    return np.clip((x * (a * x + b)) / (x * (c * x + d) + e), 0, 1)

def _dirs(vh, n_up=40, n_dn=8):
    """mirror-symmetric sample directions: upper sky hemisphere and lower (ground bounce)"""
    right = np.array((-vh[1], vh[0], 0.0)); up = np.array((0, 0, 1.0))
    out = []
    for n_, lo, hi in ((n_up, 0.04, 1.0), (n_dn, -1.0, -0.05)):
        half = n_ // 2
        for i in range(half):
            zc = lo + (hi - lo) * (i + 0.5) / half                    # uniform in z = uniform solid angle
            az = (i * 2.399963) % np.pi                                # golden-angle spread over one side
            rr = np.sqrt(max(0.0, 1 - zc * zc))
            for sg in (1, -1):
                out.append(vh * (rr * np.cos(az)) + right * (sg * rr * np.sin(az)) + up * zc)
    return np.array(out, np.float32), n_up

def _view_for(dirn):
    """raster view (yaw, elev) whose ray direction is -dirn (looking from the light toward the car)"""
    elev = float(np.arcsin(np.clip(dirn[2], -1, 1)))
    yaw = float(-np.arctan2(-dirn[1], -dirn[0]))
    return yaw, elev

def render_pr(self, yaw, elev, s, w_sq, rows_up, rows_down, shadow=True):
    H = rows_up + rows_down
    ce, se = np.cos(elev), np.sin(elev)
    d = np.array((ce, 0, -se), f32)
    cy, sy = np.cos(-yaw), np.sin(-yaw)
    R = np.array(((cy, -sy, 0), (sy, cy, 0), (0, 0, 1)), f32)
    dl = (R @ d).astype(f32)
    vh = dl.copy(); vh[2] = 0; vh /= max(np.linalg.norm(vh), 1e-6)
    dirs, n_up = _dirs(vh)
    Ls = nrm(-vh * 0.30 + np.array((0, 0, 0.95), f32))          # high sun, a little behind the camera
    rgt = np.array((-vh[1], vh[0], 0.0), f32)
    sun_dirs = [Ls] + [nrm(Ls + j) for j in (rgt * 0.04, -rgt * 0.04, np.array((0, 0, 0.04), f32) + vh * 0.03, np.array((0, 0, -0.03), f32) - vh * 0.03)]
    SMS, SMW, SMU = 0.03, 330, 180
    views = ['%.10g %.10g %.10g %d %d %d' % (float(yaw), float(elev), float(s), w_sq, rows_up, rows_down)]
    allL = list(dirs) + sun_dirs
    for dv in allL:
        y_, e_ = _view_for(dv)
        views.append('%.10g %.10g %.10g %d %d %d' % (y_, e_, SMS, SMW, SMU, SMU))
    with tempfile.TemporaryDirectory() as td:
        tp, vp, op = os.path.join(td, 't.bin'), os.path.join(td, 'v.txt'), os.path.join(td, 'o.bin')
        with open(tp, 'wb') as f:
            np.array([len(self.tris)], np.int32).tofile(f); self.tris.reshape(-1).astype(np.float32).tofile(f)
        open(vp, 'w').write('\n'.join(views) + '\n')
        subprocess.run([RASTER, tp, vp, op], check=True)
        buf = np.fromfile(op, np.float32)
    N0 = H * w_sq
    tri = buf[:N0].view(np.int32).reshape(H, w_sq)
    b1, b2 = buf[N0:2 * N0].reshape(H, w_sq), buf[2 * N0:3 * N0].reshape(H, w_sq)
    off = 4 * N0
    NS = SMW * 2 * SMU
    zmaps = [buf[off + k * 4 * NS + 3 * NS: off + k * 4 * NS + 4 * NS].reshape(2 * SMU, SMW) for k in range(len(allL))]
    hit = tri >= 0
    rgb = np.zeros((H, w_sq, 3), f32)
    if hit.any():
        ti = tri[hit]; w1 = b1[hit][:, None]; w2 = b2[hit][:, None]; w0 = 1 - w1 - w2
        P = self.tris[ti, 0] * w0 + self.tris[ti, 1] * w1 + self.tris[ti, 2] * w2
        Nn = nrm(self.vn[ti, 0] * w0 + self.vn[ti, 1] * w1 + self.vn[ti, 2] * w2)
        Nn = np.where(((Nn * dl).sum(-1) > 0)[:, None], -Nn, Nn)
        V = np.tile(dl, (len(P), 1))
        self._pr = True
        alb, mat = self.shade(P, Nn, V, self.tags[ti], np.ones(len(P), f32))
        self._pr = False
        Q = P + Nn * 0.025                                          # offset along the normal against self-shadow acne
        def vis(k, dv):
            y_, e_ = _view_for(dv)
            c2, s2 = np.cos(-y_), np.sin(-y_); ce2, se2 = np.cos(e_), np.sin(e_)
            px = c2 * Q[:, 0] + s2 * Q[:, 1]; py = -s2 * Q[:, 0] + c2 * Q[:, 1]; pz = Q[:, 2]
            a = -py; b = px * se2 + pz * ce2; c = px * ce2 - pz * se2
            col = np.clip((a / SMS + SMW / 2 - 0.5).round().astype(int), 0, SMW - 1)
            row = np.clip((SMU - 0.5 - b / SMS).round().astype(int), 0, 2 * SMU - 1)
            return (c <= zmaps[k][row, col] + 0.04).astype(f32)
        # light
        Lsky = env_lvl(dirs, vh, 3)                                  # radiance per sample direction (blurred: no hot spots)
        E_sky_h = (Lsky[:n_up] * np.clip(dirs[:n_up, 2:3], 0, 1)).sum(0) * (2 * np.pi / n_up)
        SUN = np.array((1.00, 0.95, 0.86), f32) * float(E_sky_h.mean()) * (6.5 if LOOK else 4.5) / max(float(Ls[2]), 0.3)   # sun : sky about 4.5 : 1 (clear day)
        G_ALB = 0.16
        Lg = (E_sky_h + SUN * float(Ls[2])) * G_ALB / np.pi          # light bounced up from the street
        E = np.zeros((len(P), 3), f32); vis_k = []
        for k, dv in enumerate(dirs):
            v_ = vis(k, dv); vis_k.append(v_)
            Lk = Lsky[k] if k < n_up else Lg
            w_ = (2 * np.pi / n_up) if k < n_up else (2 * np.pi / (len(dirs) - n_up))
            E += Lk[None] * (np.clip((Nn * dv).sum(-1), 0, 1) * v_ * w_)[:, None]
        vsun = np.mean([vis(len(dirs) + j, sd) for j, sd in enumerate(sun_dirs)], 0)
        ndl = np.clip((Nn * Ls).sum(-1), 0, 1)
        E += SUN[None] * (ndl * vsun)[:, None]
        vis_k = np.array(vis_k)                                       # (K, N)
        # reflections: panorama in the mirror direction, dimmed where the car itself is in the way
        Rr = V - 2 * (V * Nn).sum(-1)[:, None] * Nn
        best = np.argmax(Rr @ dirs.T, 1)
        rvis = vis_k[best, np.arange(len(P))]
        rvis = np.where(Rr[:, 2] < 0, 1.0, 0.25 + 0.75 * rvis)        # below the horizon the street is reflected anyway
        cosv = np.clip(-(V * Nn).sum(-1), 0, 1)
        F = (0.04 + 0.96 * (1 - cosv) ** 5)
        h = nrm(Ls - V); nh = np.clip((Nn * h).sum(-1), 0, 1)
        A = np.maximum(lin(alb), 0.03 if getattr(self, 'expo_k', 1.0) != 1.0 else 0.0)
        diff = A * E / np.pi
        m = mat
        out = diff.copy()
        def env(k): return env_lvl(Rr, vh, k) * rvis[:, None]
        e0, e1, e2 = env(0), env(1), env(2)
        sunspec = lambda p_, k_: (SUN[None] * (nh ** p_ * k_ * vsun)[:, None])
        # 0 paint: base coat (slightly metallic) under a clear coat
        pm = m == 0
        out[pm] = diff[pm] * 0.92 + (A[pm] * 0.12) * e2[pm] + (0.03 + F[pm] * 2.2)[:, None] * e0[pm] + sunspec(150, 0.18)[pm] + sunspec(20, 0.008)[pm]
        g = m == 1
        out[g] = A[g] * E[g] / np.pi * 0.25 + (0.12 + 0.90 * (1 - cosv[g]) ** 3)[:, None] * e0[g] * 1.8 + sunspec(300, 0.25)[g]
        r_ = m == 2; out[r_] = diff[r_] + 0.04 * e2[r_]
        al = m == 3
        if LOOK: out[al] = A[al] * 0.45 * e1[al] + diff[al] * 0.95 + sunspec(40, 0.05)[al]
        else: out[al] = A[al] * 0.9 * e1[al] + diff[al] * 0.15 + sunspec(80, 0.03)[al]
        ch = m == 7; out[ch] = (0.75 + 0.25 * A[ch]) * e0[ch] * 0.95 + sunspec(600, 0.08)[ch]
        pl = m == 5; out[pl] = diff[pl] + 0.6 * F[pl, None] * e2[pl] + sunspec(40, 0.005)[pl]
        for mm_ in (4, 6, 8):                                        # lamp lenses: glossy, a little self-lit
            q = m == mm_
            out[q] = diff[q] * 0.8 + A[q] * 0.12 * float(E_sky_h.mean()) + F[q, None] * e0[q] + sunspec(500, 0.06)[q]
        pt = m == 9; out[pt] = diff[pt] * 1.05
        # people: cloth with a soft sheen toward the silhouette, leather, skin with light glowing through the
        # edges, hair with a broad soft highlight
        cl = (m == 10) | (m == 11)
        out[cl] = diff[cl] + A[cl] * 0.5 * ((1 - cosv[cl]) ** 3)[:, None] * float(E_sky_h.mean()) / np.pi
        le = m == 12; out[le] = diff[le] + 0.07 * F[le, None] * 4 * e1[le] + sunspec(60, 0.05)[le]
        sk = m == 13
        if sk.any():
            ndl_s = (Nn[sk] * Ls).sum(-1)
            glow = np.clip(0.35 - np.abs(ndl_s), 0, 0.35) * vsun[sk]
            out[sk] = diff[sk] + A[sk] * np.array((1.0, 0.45, 0.30), f32) * (SUN[None] * glow[:, None]) / np.pi * 0.6 + (0.03 + F[sk, None] * 0.25) * e2[sk] + sunspec(40, 0.02)[sk]
        hr = m == 14; out[hr] = diff[hr] + sunspec(18, 0.035)[hr] + 0.03 * e2[hr]
        expo = 0.55 / max(float((E_sky_h + SUN * float(Ls[2])).mean()) / np.pi * 0.5, 1e-6) * 0.5
        col = aces(out * expo * getattr(self, 'expo_k', 1.0)) ** (1 / 2.2)
        rgb[hit] = col
    # ground shadow (same as the other paths)
    j, i = np.mgrid[0:H, 0:w_sq].astype(f32)
    u = (i - w_sq / 2 + 0.5) * s; v = (rows_up - j - 0.5) * s
    right = np.array((0, -1, 0), f32); upv = np.array((se, 0, ce), f32)
    o = (u[..., None] * right + v[..., None] * upv - d * 15).reshape(-1, 3) @ R.T
    tg = o[:, 2] / max(-dl[2], 1e-4); gq = o + dl * tg[:, None]
    fd = self.footprint(gq[:, 0] + self.shadow_off[0], gq[:, 1] + self.shadow_off[1]).reshape(H, w_sq)
    shad = (~hit) & (fd < 0.12) if shadow else np.zeros_like(hit)
    cshad = (~hit) & (fd < self.core_shadow) if shadow else np.zeros_like(hit)
    return rgb, hit, shad, cshad
MeshCar.render_pr = render_pr
