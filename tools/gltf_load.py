"""Minimal glTF 2.0 / GLB reader for the fleet models: world-space triangles with per-triangle
base colour (texture sampled at a few points), alpha, smooth vertex normals and the material index.
Coordinates come back as the game's: x forward, y left, z up (glTF: +Z forward, +Y up, +X left)."""
import json, struct, os, io
import numpy as np

CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}
NORM = {5121: 255.0, 5123: 65535.0, 5120: 127.0, 5122: 32767.0}

def qmat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])

def read(path):
    d = os.path.dirname(path)
    if path.endswith('.glb'):
        b = open(path, 'rb').read()
        assert b[:4] == b'glTF'
        o = 12; g = None; bin_ = None
        while o < len(b):
            n, t = struct.unpack('<II', b[o:o + 8]); c = b[o + 8:o + 8 + n]; o += 8 + n
            if t == 0x4E4F534A: g = json.loads(c)
            elif t == 0x004E4942: bin_ = c
        bufs = [bin_ if 'uri' not in bf else open(os.path.join(d, os.path.basename(bf['uri'])), 'rb').read() for bf in g['buffers']]
    else:
        g = json.load(open(path))
        bufs = [open(os.path.join(d, os.path.basename(bf['uri'])), 'rb').read() for bf in g['buffers']]
    return g, bufs, d

def load(path, extra=None):
    """extra: a dict that gets 'uv' (per corner), 'tex' (image number per triangle, -1 = none) and 'images' (uint8, at most 1024 px)"""
    from PIL import Image
    g, bufs, d = read(path)
    def view(i):
        bv = g['bufferViews'][i]; o = bv.get('byteOffset', 0)
        return bufs[bv['buffer']][o:o + bv['byteLength']]
    def acc(i):
        a = g['accessors'][i]
        n = NC[a['type']]; dt = CT[a['componentType']]; sz = np.dtype(dt).itemsize
        if 'bufferView' not in a: return np.zeros((a['count'], n), np.float64)
        bv = g['bufferViews'][a['bufferView']]
        off = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        stride = bv.get('byteStride', 0) or n * sz
        raw = bufs[bv['buffer']]
        arr = np.ndarray((a['count'], n), dt, raw, off, (stride, sz)).astype(np.float64)
        if a.get('normalized') and a['componentType'] in NORM: arr /= NORM[a['componentType']]
        return arr
    imgs = {}
    def image(src):
        if src not in imgs:
            im = g['images'][src]
            data = view(im['bufferView']) if 'bufferView' in im else open(os.path.join(d, os.path.basename(im['uri'])), 'rb').read()
            imgs[src] = np.asarray(Image.open(io.BytesIO(data)).convert('RGBA'), np.float32) / 255
        return imgs[src]
    T, C, A, N, MI, CR = [], [], [], [], [], []
    XU, XT, XI = [], [], {}
    def walk(ni, M):
        n = g['nodes'][ni]
        L = np.eye(4)
        if 'matrix' in n: L = np.array(n['matrix'], np.float64).reshape(4, 4).T
        else:
            S = np.diag(list(n.get('scale', [1, 1, 1])) + [1])
            R = np.eye(4); R[:3, :3] = qmat(n.get('rotation', [0, 0, 0, 1]))
            Tt = np.eye(4); Tt[:3, 3] = n.get('translation', [0, 0, 0])
            L = Tt @ R @ S
        W = M @ L
        if 'mesh' in n:
            for p in g['meshes'][n['mesh']]['primitives']:
                if p.get('mode', 4) != 4: continue
                at = p['attributes']
                P = acc(at['POSITION'])
                I = acc(p['indices']).reshape(-1, 3).astype(np.int64) if 'indices' in p else np.arange(len(P)).reshape(-1, 3)
                Pw = P @ W[:3, :3].T + W[:3, 3]
                if np.linalg.det(W[:3, :3]) < 0: I = I[:, ::-1]
                if 'NORMAL' in at:
                    Nm = acc(at['NORMAL']) @ np.linalg.inv(W[:3, :3]).T
                    Nm /= np.maximum(np.linalg.norm(Nm, axis=1, keepdims=True), 1e-12)
                else: Nm = None
                mi = p.get('material', -1)
                m = g['materials'][mi] if mi >= 0 else {}
                pb = m.get('pbrMetallicRoughness', {})
                fac = np.array(pb.get('baseColorFactor', [1, 1, 1, 1]), np.float64)
                fac_raw = fac.copy()                             # as stored (linear): what the part sorting is tuned on
                fac[:3] = np.clip(fac[:3], 0, 1) ** (1 / 2.2)      # glTF factors are linear; textures and our albedo are sRGB
                col = np.tile(fac, (len(I), 1)); craw = np.tile(fac_raw, (len(I), 1))
                t = pb.get('baseColorTexture')
                uvk = 'TEXCOORD_%d' % (t.get('texCoord', 0) if t else 0)
                if t is not None and uvk in at:
                    tex = image(g['textures'][t['index']]['source'])
                    UV = acc(at[uvk])
                    tr = t.get('extensions', {}).get('KHR_texture_transform')
                    if tr:
                        o_ = np.array(tr.get('offset', [0, 0])); s_ = np.array(tr.get('scale', [1, 1])); r_ = tr.get('rotation', 0.0)
                        c_, sn = np.cos(r_), np.sin(r_)
                        UV = UV * s_; UV = np.stack([c_ * UV[:, 0] + sn * UV[:, 1], -sn * UV[:, 0] + c_ * UV[:, 1]], 1) + o_
                    h, w = tex.shape[:2]; cs = []
                    for bc in ((1/3, 1/3, 1/3), (0.6, 0.2, 0.2), (0.2, 0.6, 0.2), (0.2, 0.2, 0.6)):
                        uv = UV[I[:, 0]] * bc[0] + UV[I[:, 1]] * bc[1] + UV[I[:, 2]] * bc[2]
                        x = (uv[:, 0] % 1 * w).astype(int).clip(0, w - 1); y = (uv[:, 1] % 1 * h).astype(int).clip(0, h - 1)
                        cs.append(tex[y, x])
                    col = col * np.mean(cs, 0); craw = craw * np.mean(cs, 0)
                if 'COLOR_0' in at:
                    vc = acc(at['COLOR_0'])
                    if vc.shape[1] == 3: vc = np.concatenate([vc, np.ones((len(vc), 1))], 1)
                    col = col * vc[I].mean(1); craw = craw * vc[I].mean(1)
                if extra is not None:
                    has = t is not None and uvk in at
                    XU.append(UV[I] if has else np.zeros((len(I), 3, 2)))
                    k = g['textures'][t['index']]['source'] if has else -1
                    XT.append(np.full(len(I), k))
                    if has and k not in XI:
                        q = Image.fromarray((tex[..., :3] * 255).astype(np.uint8)); q.thumbnail((1024, 1024), Image.BOX); XI[k] = np.asarray(q)
                T.append(Pw[I]); C.append(col[:, :3]); A.append(col[:, 3]); CR.append(craw[:, :3])
                N.append(Nm[I] if Nm is not None else np.full((len(I), 3, 3), np.nan))
                MI.append(np.full(len(I), mi))
        for c in n.get('children', []): walk(c, W)
    for ni in g['scenes'][g.get('scene', 0)]['nodes']: walk(ni, np.eye(4))
    T = np.concatenate(T)[..., [2, 0, 1]]; N = np.concatenate(N)[..., [2, 0, 1]]
    if extra is not None: extra.update(uv=np.concatenate(XU), tex=np.concatenate(XT), images=XI)
    return T, np.concatenate(C), np.concatenate(A), N, np.concatenate(MI), g['materials'], np.concatenate(CR)
