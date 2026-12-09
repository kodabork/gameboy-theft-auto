# Poly Haven (CC0) photo-scanned props in the game's sprite renderer (test; run tools/fetch_cc0.py first). Usage: python3 tools/ph_props.py out.png name...
import sys, json, os, base64
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
os.environ.setdefault('CAR_HDRI', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'art', 'hdri', 'wide_street_01_1k.hdr'))
import carmesh
from carmesh import MeshCar
from PIL import Image

PH = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'build', 'dl', 'ph') + '/'
CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}

def qmat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])

def load_gltf(name):
    d = PH + name + '/'
    g = json.load(open(d + name + '_1k.gltf'))
    bufs = [open(d + b['uri'], 'rb').read() for b in g['buffers']]
    def acc(i):
        a = g['accessors'][i]; bv = g['bufferViews'][a['bufferView']]
        off = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        n = NC[a['type']]; dt = CT[a['componentType']]
        stride = bv.get('byteStride', 0)
        raw = bufs[bv['buffer']]
        if stride and stride != n * np.dtype(dt).itemsize:
            arr = np.ndarray((a['count'], n), dt, raw, off, (stride, np.dtype(dt).itemsize))
        else:
            arr = np.frombuffer(raw, dt, a['count'] * n, off).reshape(a['count'], n)
        return arr.astype(np.float64) if dt == np.float32 else arr
    texs = {}
    def tex_of(mi):
        m = g['materials'][mi]
        t = m.get('pbrMetallicRoughness', {}).get('baseColorTexture')
        if t is None: return None, m.get('pbrMetallicRoughness', {}).get('baseColorFactor', [0.5] * 4)
        src = g['textures'][t['index']]['source']
        if src not in texs:
            fp = d + g['images'][src]['uri']
            if not os.path.exists(fp):
                import glob
                fp = sorted(f for f in glob.glob(d + 'textures/*diff*') if 'rust' not in f)[0]
            texs[src] = np.asarray(Image.open(fp).convert('RGB'), np.float32) / 255
        return texs[src], None
    T, C = [], []
    def walk(ni, M):
        n = g['nodes'][ni]
        L = np.eye(4)
        if 'matrix' in n: L = np.array(n['matrix']).reshape(4, 4).T
        else:
            if 'scale' in n: L = np.diag(list(n['scale']) + [1]) @ L
            if 'rotation' in n: R = np.eye(4); R[:3, :3] = qmat(n['rotation']); L = R @ L
            if 'translation' in n: Tt = np.eye(4); Tt[:3, 3] = n['translation']; L = Tt @ L
        W = M @ L
        if 'mesh' in n:
            for p in g['meshes'][n['mesh']]['primitives']:
                P = acc(p['attributes']['POSITION']); UV = acc(p['attributes']['TEXCOORD_0']) if 'TEXCOORD_0' in p['attributes'] else None
                I = acc(p['indices']).reshape(-1, 3).astype(np.int64)
                P = P @ W[:3, :3].T + W[:3, 3]
                tex, fac = tex_of(p.get('material', 0)) if 'material' in p else (None, [0.5] * 4)
                if tex is not None and UV is not None:
                    h, w = tex.shape[:2]
                    cols = []
                    for bc in ((1/3, 1/3, 1/3), (0.6, 0.2, 0.2), (0.2, 0.6, 0.2), (0.2, 0.2, 0.6)):   # a few samples per triangle
                        uv = UV[I[:, 0]] * bc[0] + UV[I[:, 1]] * bc[1] + UV[I[:, 2]] * bc[2]
                        x = (uv[:, 0] % 1 * w).astype(int).clip(0, w - 1); y = (uv[:, 1] % 1 * h).astype(int).clip(0, h - 1)
                        cols.append(tex[y, x])
                    col = np.mean(cols, 0)
                else:
                    col = np.tile(np.array(fac[:3], np.float32), (len(I), 1))
                T.append(P[I]); C.append(col)
        for c in n.get('children', []): walk(c, W)
    for ni in g['scenes'][g.get('scene', 0)]['nodes']: walk(ni, np.eye(4))
    T = np.concatenate(T); C = np.concatenate(C)
    T = T[..., [2, 0, 1]]                     # glTF y-up -> x forward, y side, z up
    T[..., 2] -= T[..., 2].min()
    return T, C

class Prop(MeshCar):
    shadow_off = (0.0, 0.0)
    core_shadow = -9.0
    expo_k = 1.3
    def __init__(self, name, rot=0.0):
        T, C = load_gltf(name)
        if rot:
            c, s = np.cos(rot), np.sin(rot); x, y = T[..., 0].copy(), T[..., 1].copy()
            T[..., 0] = c * x - s * y; T[..., 1] = s * x + c * y
        self.tris = T.astype(np.float32); self.cols = C.astype(np.float32)
        self.tags = np.arange(len(T))
        fn = np.cross(self.tris[:, 1] - self.tris[:, 0], self.tris[:, 2] - self.tris[:, 0])
        fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
        self.fn = fn; self.vn = np.repeat(fn[:, None], 3, 1)
        mn, mx = T.reshape(-1, 3).min(0), T.reshape(-1, 3).max(0)
        self.c = (mn + mx) / 2; self.half = (mx - mn) / 2
    def footprint(self, gx, gy):
        return np.maximum(np.abs(gx - self.c[0]) - self.half[0], np.abs(gy - self.c[1]) - self.half[1])
    def shade(self, p, n, view, tag, ao):
        return self.cols[tag], np.full(len(p), 2, np.int32)
    def render_mesh(self, yaw, elev, s, w_sq, rows_up, rows_down, shadow=True):
        return self.render_pr(yaw, elev, s, w_sq, rows_up, rows_down, shadow)
    def cache_key(self): return b'prop'

if __name__ == '__main__':
    from frame_render import render_frame
    names = sys.argv[2:]
    big, small = [], []
    for nm in names:
        m = Prop(nm)
        print(nm, len(m.tris), m.half * 2, flush=True)
        ext = float(max(m.half[2] * 2, m.half[0] * 2, m.half[1] * 2))
        for scale, lst, ss in ((ext / 150, big, 2), (0.022, small, 3)):
            w = int(ext * 1.8 / scale) + 8; up = int(ext * 1.3 / scale) + 8
            rgb, a, sh, ox, oy, upx = render_frame(m, np.radians(150), np.radians(17), scale, w, up, 12, ss=ss)
            im = np.zeros(rgb.shape, np.float32) + 0.45
            im[a] = rgb[a]; im[sh & ~a] = 0.3
            lst.append(Image.fromarray((np.clip(im, 0, 1) * 255).astype(np.uint8)))
    W = sum(max(b.size[0], s.size[0] * 4) for b, s in zip(big, small)) + 12 * len(big); H = max(i.size[1] for i in big)
    sh_ = max(i.size[1] for i in small) * 4
    sheet = Image.new('RGB', (W, H + sh_ + 12), (115, 115, 115)); x = 0
    for b, s in zip(big, small):
        sheet.paste(b, (x, H - b.size[1]))
        s4 = s.resize((s.size[0] * 4, s.size[1] * 4), Image.NEAREST)
        sheet.paste(s4, (x, H + 12 + sh_ - s4.size[1]))
        x += max(b.size[0], s4.size[0]) + 12
    sheet.save(sys.argv[1])
