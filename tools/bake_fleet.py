"""Optional offline rebuild of the original CC BY mesh renders for cars 40–69.
Run from the project root. The game build uses the checked-in views.
"""

import ctypes
import hashlib
import json
import os
import subprocess
import sys
from math import sin, cos, pi, radians
from pathlib import Path
import numpy as np
from scipy import ndimage
import gltf_load
import car_camera
import fleet

folder = Path("art/borough")
cars = json.loads((folder / "catalog.json").read_text())
cache = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/glb")
cache.mkdir(exist_ok=True, parents=True)
Path("build").mkdir(exist_ok=True)
so = Path("build/fleet_raster.so")
if not so.exists() or so.stat().st_mtime < Path("tools/fleet_raster.c").stat().st_mtime:
    tmp = so.with_suffix(".%d" % os.getpid())           # several runs may start at once
    subprocess.run(["cc", "-O3", "-shared", "-fPIC", "tools/fleet_raster.c", "-lm", "-o", tmp], check=True)
    tmp.rename(so)
raster = ctypes.CDLL("build/fleet_raster.so").raster
raster.restype = None


# Degrees each model is still turned after the alignment by its narrowest outline, which rounded corners and one-sided parts
# throw off by up to 4.6: such a car showed one flank from straight behind (v3.13). Measured by tools/car_symmetry.py: the
# angle of the plane in which the car mirrors itself best.
YAW = {6: -0.56, 9: -2.2, 17: -0.81, 40: 2.5, 42: 2.5, 43: 3.5, 44: 2.5, 45: 4.5, 49: 3.0, 50: -3.5, 56: 3.0, 57: -2.5, 58: 2.5,
       63: -0.44, 67: -4.0, 68: -3.62}


def panes(num):
    """flat glass for empty window holes (PANES), side ones on both sides, as triangles"""
    quads = [np.array(q, float) for q in PANES.get(num, [])]
    quads += [q * (1, -1, 1) for q in quads if q[:, 1].min() > 0.3]
    return np.concatenate([np.zeros((0, 3, 3))] + [q[[[0, 1, 2], [0, 2, 3]]] for q in quads])


def steady(vn, face):
    """the file's corner normals, or the flat face's where they are missing or point somewhere else entirely"""
    return np.where(np.abs(np.einsum("ijk,ik->ij", vn, face)).min(1)[:, None, None] < 0.35, face[:, None], vn)


def load(car):
    path = cache / Path(car["path"]).name
    if not path.exists():
        url = (
            "https://huggingface.co/datasets/allenai/objaverse/resolve/main/"
            + car["path"]
        )
        subprocess.run(["curl", "-fLsS", url, "-o", path], check=True)
    assert hashlib.sha256(path.read_bytes()).hexdigest() == car["sha256"]
    ex = {}
    t, col, alpha, n, mi, mats, _ = gltf_load.load(str(path), ex)
    keep = ~np.isin(mi, car["remove"])
    t, col, n, mi, uv, tex = t[keep], col[keep], n[keep], mi[keep], ex["uv"][keep], ex["tex"][keep]
    source = col.copy()
    L, W, H, wb = car["size"]
    # Align the long axis even when the mesh was posed on a rotating plinth.
    vertices = t.reshape(-1, 3)[::7, :2]

    def width(angle):
        return np.ptp(vertices @ np.array([-sin(angle), cos(angle)]))

    a = min(np.radians(np.arange(-90, 90, 0.5)), key=width)
    if abs(a) > pi * 0.49:
        a = pi / 2
    if abs(a) < 0.04:
        a = 0
    a += radians(YAW.get(car["id"], 0))
    if car["reverse"]:
        a += pi
    rot = np.array([[cos(a), -sin(a), 0], [sin(a), cos(a), 0], [0, 0, 1]])
    t = t @ rot
    # The listed sizes are the real car's: length over all, width of the body without its mirrors, height
    # of the roof without an aerial. Measure the model the same way (by surface area), or a car with a tall
    # aerial comes out squashed.
    low, span = t.min((0, 1)), np.ptp(t, axis=(0, 1))
    area = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1)
    mid = t.mean(1)

    def reach(v, a, q):
        o = np.argsort(v)
        c = np.cumsum(a[o])
        return v[o][np.minimum(np.searchsorted(c, np.array(q) * c[-1]), len(v) - 1)]

    roof = reach(mid[:, 2], area, [0.998])[0] - low[2]
    door = (mid[:, 2] - low[2] > 0.15 * roof) & (mid[:, 2] - low[2] < 0.55 * roof)
    y0, y1 = reach(mid[door, 1], area[door], [0.003, 0.997])
    scale = np.array([L / span[0], W / (y1 - y0), H / roof])
    if os.environ.get("SIZES"):
        print(car["id"], "stretch y %.2f z %.2f" % (scale[1] / scale[0], scale[2] / scale[0]))
    t = (t - [low[0], (y0 + y1) / 2, low[2]]) * scale - [L / 2, 0, 0]
    norm = np.nan_to_num(n.mean(1) @ rot) / scale
    bad = np.linalg.norm(norm, axis=1) < 1e-7
    norm[bad] = np.cross(t[bad, 1] - t[bad, 0], t[bad, 2] - t[bad, 0])
    norm /= np.maximum(np.linalg.norm(norm, axis=1, keepdims=True), 1e-12)
    x, y, z = t.mean(1).T
    body = np.isin(mi, car["paint"])
    glass = np.isin(mi, car["glass"])
    # panes the catalogue does not list: black or mirror-white outer sheets over the real glass
    glass |= np.isin(mi, {43: [1], 57: [16], 61: [37]}.get(car["id"], [])) & (z > H * 0.55)
    names = [m.get("name", "").lower() for m in mats]
    tag = np.zeros(len(t), np.uint8)
    num = car["id"]
    # Preserve texture-baked trim, lights and windows on single-atlas models.
    if num in (48, 49, 51, 69):
        body &= (col.max(1) - col.min(1) > 0.085) & (col.max(1) > 0.22)
    if num in (49, 51):
        glass |= (z > H * 0.56) & (col.max(1) < 0.29) & (abs(norm[:, 2]) < 0.82)
    color = np.array(list(bytes.fromhex(car["color"]))) / 255
    if num == 43:
        body |= (mi == 6) & (z > H * 0.33) & (abs(y) > W * 0.41)
        # The exporter included a second shell over the outer body panels.
        body |= (mi == 6) & (z > H * 0.31) & (col.mean(1) > 0.2)
    if num == 58:
        body |= (mi == 3) & (z > H * 0.25) & ((col.min(1) > 0.63) | ((col.mean(1) > 0.16) & (abs(x) < 0.46 * L)))
    col[body] = color
    tag[body] = 1
    col[glass] = [0.19, 0.265, 0.345]
    tag[glass] = 0
    # Isolate the alloy from the rubber on each wheel. Preserve the source spokes.
    radius = min(0.42, max(0.28, H * 0.225))
    wheels = (
        (np.hypot(abs(x) - wb * 0.5, z - radius) < radius * 0.72)
        & (abs(y) > W * 0.405)
        & ~body
    )
    tag[wheels] = np.where(col[wheels].mean(1) > 0.25, 5, 4)
    if num == 44:
        alloy = wheels & (abs(y) > W * 0.47)
        tag[alloy] = 5
        col[alloy] = [0.51, 0.52, 0.54]
    lamps = np.zeros(len(t), bool)
    for i in np.unique(mi):
        name = names[i]
        if (
            any(
                word in name
                for word in (
                    "light",
                    "lamp",
                    "beam",
                    "lens",
                    "phare",
                    "fanali",
                    "ligth",
                )
            )
            and "steering" not in name
        ):
            lamps |= mi == i
    lamps |= glass & (abs(x) > L * 0.412) & (z < H * 0.67)
    lens_ids = {
        41: [12, 14, 15, 16],
        46: [1, 7],
        52: [7],
        54: [3],
        55: [8],
        57: [8, 10, 11],
        58: [13],
        60: [6],
        66: [3, 5],
        68: [0, 5],
    }
    lamps |= np.isin(mi, lens_ids.get(num, []))
    lamps &= (
        (abs(x) > L * 0.39) & (abs(y) > W * 0.185) & (z > H * 0.23) & (z < H * 0.74)
    )
    col[lamps & (x < 0)] = [0.93, 0.105, 0.06]
    col[lamps & (x > 0)] = [0.95, 0.925, 0.825]
    tag[lamps] = 0
    # Tiny details that share a material with the body need separate tags.
    tail = {
        45: (0.53, 0.08, 0.42),
        46: (0.43, 0.035, 0.37),
        47: (0.43, 0.065, 0.34),
        49: (0.53, 0.10, 0.40),
        51: (0.51, 0.055, 0.41),
        52: (0.43, 0.05, 0.37),
        53: (0.53, 0.043, 0.36),
        55: (0.55, 0.055, 0.37),
        60: (0.34, 0.038, 0.36),
        62: (0.48, 0.08, 0.40),
        64: (0.43, 0.07, 0.44),
        69: (0.30, 0.04, 0.37),
    }
    if num in tail:
        ht, half, side = tail[num]
        lenses = (
            (x < -0.445 * L)
            & (abs(abs(y) - side * W) < 0.073 * W)
            & (abs(z / H - ht) < half)
        )
        col[lenses] = [0.91, 0.09, 0.04]
        lamps |= lenses
        tag[lenses] = 0
    # Corner normals, for smooth curves
    face = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    face /= np.maximum(np.linalg.norm(face, axis=1, keepdims=True), 1e-12)
    vn = np.nan_to_num(n @ rot) / scale
    size = np.linalg.norm(vn, axis=2, keepdims=True)
    vn = steady(vn / np.maximum(size, 1e-12), face)
    # Surface kinds: 0 matte, 1 paint, 2 glass, 3 metal, 4 lamp
    kind = np.zeros(len(t), np.uint8)
    shiny = [i for i, q in enumerate(names) if any(k in q for k in ("chrome", "rim", "alumin", "metal", "alloy", "wheel", "jante")) and "black" not in q and "interior" not in q]
    kind[np.isin(mi, shiny) | (tag == 5)] = 3
    kind[body] = 1
    kind[glass] = 2
    kind[lamps] = 4
    # Untouched surfaces read their texture per pixel. Textured paint keeps the drawn seams and grilles
    # as shading: its brightness against the body's usual brightness.
    plain = np.abs(col - source).max(1) < 1e-6
    use = np.where((tex >= 0) & (plain | (kind == 1)), tex, -1)
    # One texture for the whole car: sort paint from trim per pixel, not per triangle
    atlas = np.zeros(len(t), bool)
    if num in (48, 49, 51, 69):
        atlas = np.isin(mi, car["paint"]) & (use >= 0) & np.isin(kind, (0, 1))
    ref = float(np.median(source[body].mean(1))) if body.any() else 1.0
    if num == 58:                                         # a real team's sponsor livery: plain white instead
        use[kind == 1] = -1
    cap = panes(num)
    if len(cap):
        k = len(cap)
        f = np.cross(cap[:, 1] - cap[:, 0], cap[:, 2] - cap[:, 0])
        f /= np.linalg.norm(f, axis=1, keepdims=True)
        t, vn, col = np.concatenate((t, cap)), np.concatenate((vn, np.repeat(f[:, None], 3, 1))), np.concatenate((col, np.zeros((k, 3))))
        tag, kind = np.concatenate((tag, np.zeros(k, np.uint8))), np.concatenate((kind, np.full(k, 2, np.uint8)))
        uv, use, atlas = np.concatenate((uv, np.zeros((k, 3, 2)))), np.concatenate((use, np.full(k, -1))), np.concatenate((atlas, np.zeros(k, bool)))
    return dict(t=t.astype("f"), col=col.astype("f"), vn=vn.astype("f"), tag=tag, kind=kind, uv=uv, tex=use, num=num, atlas=atlas, color=color.astype("f"),
                images=ex["images"], ref=max(ref, 0.05), sky=None)


W3 = np.array((0.30, 0.59, 0.11), "f")
SS = 3                  # samples per sprite pixel, each way


def shoot(tri, view, step, low, w, h):
    p = tri @ view.T
    p[:, :, :2] = p[:, :, :2] / step - low - 0.5
    p = np.ascontiguousarray(p, np.float32)
    out = np.empty((h, w), np.int32)
    u, v, z = (np.zeros((h, w), np.float32) for _ in range(3))
    raster(w, h, len(p), *[ctypes.c_void_p(a.ctypes.data) for a in (p, out, u, v, z)])
    return out, u, v, z


def frame_of(d):
    """view matrix looking along -d (from the light toward the car)"""
    d = np.asarray(d, float) / np.linalg.norm(d)
    r = np.cross(d, [0, 0, 1.0])
    r = r / np.linalg.norm(r) if np.linalg.norm(r) > 1e-6 else np.array([1.0, 0, 0])
    return np.stack([r, np.cross(r, d), -d]).astype("f")


class DepthMap:
    """what a far light in direction d can see, 2.5 cm a sample"""
    STEP = 0.025

    def __init__(self, tri, d):
        self.view = frame_of(d)
        q = tri.reshape(-1, 3) @ self.view.T
        self.low = np.floor(q[:, :2].min(0) / self.STEP) - 2
        w, h = (np.ceil(q[:, :2].max(0) / self.STEP) - self.low + 3).astype(int)
        self.z = shoot(tri, self.view, self.STEP, self.low, int(w), int(h))[3]

    def __call__(self, P, bias=0.035):
        q = P @ self.view.T
        x, y = np.rint(q[:, :2] / self.STEP - self.low - 0.5).astype(int).T
        h, w = self.z.shape
        ok = (x >= 0) & (y >= 0) & (x < w) & (y < h)
        lit = np.ones(len(P), bool)
        lit[ok] = q[ok, 2] <= self.z[y[ok], x[ok]] + bias
        return lit


SKY = [np.array((cos(a) * cos(e), sin(a) * cos(e), sin(e))) for e, k, o in ((0.25, 8, 0.0), (0.7, 6, 0.3), (1.15, 4, 0.1), (1.57, 1, 0)) for a in (np.arange(k) + o) * 2 * pi / k]


# --------------------------------------------------- the first 39 cars (art/fleet), from the same archive
# Paint for the ones whose own texture is dull, dirty or carries real liveries (sRGB); the rest keep their own.
REPAINT = {8: "e89a1e", 10: "3a74e8", 17: "e8661a", 18: "cc2420", 19: "d02a22", 24: "3a74e8", 25: "5f86b4",
           29: "36a046", 31: "2f66d8", 33: "c22622", 35: "f2c640",
           37: "62665f", 38: "5c6650"}
MATS = {0: 1, 1: 2, 2: 0, 3: 3, 4: 4, 5: 0, 6: 0, 7: 3, 8: 4, 9: 0}     # fleet_mesh material -> surface kind


def is_window(name):
    name = name.lower()
    return any(w in name for w in ("glass", "window", "windsh", "windscr", "vidro", "cristal")) and not any(
        w in name for w in ("light", "lamp", "tl_", "hl_", "lens", "black_glass"))


def coupe_panes(P, N):
    """the wide-body coupe's file has no windows or lamps of their own: 1 glass, 2 tail lamp, 3 headlamp"""
    x, y, z = P[:, 0], np.abs(P[:, 1]), P[:, 2]
    out = np.zeros(len(P), np.uint8)
    # side glass, as an outline in length and height
    X, lo, hi = (-1.18, -1.02, -0.70, -0.30, -0.05, 0.45), (0.93, 0.90, 0.88, 0.87, 0.86, 0.85), (0.94, 1.02, 1.11, 1.15, 1.13, 0.86)
    side = (y > 0.45) & (np.abs(N[:, 1]) > 0.55) & (x > X[0]) & (x < X[-1]) & (z > np.interp(x, X, lo)) & (z < np.interp(x, X, hi))
    out[side & (np.abs(x + 0.66) > 0.03)] = 1
    bow = (y / 0.65) ** 2
    front = (x < 0.80 - 0.18 * bow) & (x > 0.08 - 0.10 * bow) & (y < np.interp(x, (0.0, 0.8), (0.54, 0.66))) & (N[:, 2] > 0.3) & (z > 0.8)
    rear = (x > -1.60 + 0.08 * bow) & (x < -0.80 + 0.05 * bow) & (y < np.interp(x, (-1.6, -0.8), (0.50, 0.57))) & (N[:, 2] > 0.3) & (z > 0.9)
    out[front | rear] = 1
    for c in (0.47, 0.70):
        out[(x < -1.9) & (np.hypot(y - c, z - 0.70) < 0.085)] = 2
    out[(x > 1.62) & (x < 1.98) & (y > 0.56) & (z > 0.60) & (z < 0.70) & (N[:, 2] > -0.2)] = 3
    return out


def load_first(slot, path):
    import fleet_mesh
    ex = {}
    t, col, alpha, n, mi, mats, raw = gltf_load.load(str(path), ex)
    W, H, L = slot["dims_m"]
    # long axis along x, then the way round whose side view matches the car's present sprite
    keep = ~np.isin(mi, REMOVE.get(slot["id"], []))
    t, col, alpha, n, mi, raw = (a[keep] for a in (t, col, alpha, n, mi, raw))
    ex["uv"], ex["tex"] = ex["uv"][keep], ex["tex"][keep]
    e = np.ptp(t, axis=(0, 1))
    if slot["id"] == 15:                                  # a tall aerial the fleet's sizes leave out
        keep = t[:, :, 2].max(1) < t[:, :, 2].min() + e[:2].max() * H / L * 1.01
        t, col, alpha, n, mi, raw = (a[keep] for a in (t, col, alpha, n, mi, raw))
        ex["uv"], ex["tex"] = ex["uv"][keep], ex["tex"][keep]
    if slot["id"] in SKEWED:                              # posed at an angle: the narrowest outline is square on
        q = t.reshape(-1, 3)[::11, :2]
        a = min(np.radians(np.arange(-90, 90, 0.25)), key=lambda a: np.ptp(q @ np.array([-sin(a), cos(a)])))
    else:
        a = 0 if e[0] >= e[1] else pi / 2
    a += radians(YAW.get(slot["id"], 0))
    rot = np.array([[cos(a), -sin(a), 0], [sin(a), cos(a), 0], [0, 0, 1]])
    if slot["id"] in FLIP:
        rot = rot @ np.diag([-1.0, -1, 1])
    t = t @ rot
    scale = [L, W, H] / np.ptp(t, axis=(0, 1))
    t = (t - t.min((0, 1))) * scale - [L / 2, W / 2, 0]
    vn = np.nan_to_num(n @ rot) / scale
    size = np.linalg.norm(vn, axis=2, keepdims=True)
    face = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    face /= np.maximum(np.linalg.norm(face, axis=1, keepdims=True), 1e-12)
    vn = steady(vn / np.maximum(size, 1e-12), face)
    mat, feats = fleet_mesh.classify(t, raw, alpha, n, mi, mats, slot["id"])
    uv, tex, images = ex["uv"], ex["tex"], ex["images"]
    if slot["id"] in OPEN:
        box = OPEN[slot["id"]]
        s = (np.abs(t[:, :, 1]).max(1) < box[4]) & (t[:, :, 2].max(1) < box[3] + 0.06)      # no mirrors, no aerial
        cap = fleet_mesh.cabin_caps(t[s], box[:4], inset=box[5])
        cap = np.concatenate([cap, panes(slot["id"])])
        k = len(cap)
        f = np.cross(cap[:, 1] - cap[:, 0], cap[:, 2] - cap[:, 0])
        f /= np.maximum(np.linalg.norm(f, axis=1, keepdims=True), 1e-12)
        t, vn = np.concatenate((t, cap)), np.concatenate((vn, np.repeat(f[:, None], 3, 1)))
        mat, col = np.concatenate((mat, np.ones(k, mat.dtype))), np.concatenate((col, np.zeros((k, 3))))
        uv, tex = np.concatenate((uv, np.zeros((k, 3, 2)))), np.concatenate((tex, np.full(k, -1)))
    kind = np.array([MATS[i] for i in range(10)], np.uint8)[mat]
    tag = (mat + 1).astype(np.uint8)
    full = np.concatenate((mi, np.full(len(t) - len(mi), -1)))
    window = np.isin(full, [i for i, m in enumerate(mats) if is_window(m.get("name", ""))]) & (t[:, :, 2].mean(1) > 0.5 * H)
    kind[window], tag[window] = 2, 2
    if slot["id"] == 4:                                   # the van's dark paint is not glass
        s = (kind == 2) & (full == 4)
        kind[s], tag[s] = 1, 1
    if slot["id"] == 25:                                  # one grey material: sorted by its separate pieces
        piece = fleet_mesh._components(t, 0.0004)
        _, piece, count = np.unique(piece, return_inverse=True, return_counts=True)
        area = np.bincount(piece, np.linalg.norm(face * np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1)[:, None], axis=1))
        body, count = piece == area.argmax(), count[piece]
        tex[:] = -1
        kind[:], tag[:], col[:] = 0, 6, 0.13
        s = body
        kind[s], tag[s], col[s] = 1, 1, 0.6
        s = np.isin(count, range(27300, 27400))
        kind[s], tag[s], col[s] = 0, 3, 0.09
        s = np.isin(count, (596, 734)) | (count > 39000)      # spokes and rims
        s &= ~body
        kind[s], tag[s], col[s] = 3, 4, 0.62
    for m, (k, part, c) in FIX.get(slot["id"], {}).items():
        s = full == m
        if k == 2:
            s &= t[:, :, 2].mean(1) > 0.5 * H
        kind[s], tag[s] = k, part
        if c:
            col[s], tex[s] = np.array(list(bytes.fromhex(c))) / 255, -1
    color = REPAINT.get(slot["id"])
    if color:                                             # black trim filed under paint stays black
        s = (kind == 1) & (tex < 0) & (col @ W3 < 0.14)
        kind[s], tag[s] = 0, 6
    paint = kind == 1
    g = kind == 2                                         # glass 4 mm out: it wins over a panel in the same place
    d = t[g] - np.array((0, 0, H * 0.5))
    t[g] += 0.004 * d / np.maximum(np.linalg.norm(d, axis=-1, keepdims=True), 1e-9)
    rear = (kind == 4) & (t[:, :, 0].mean(1) < 0)
    lens = (kind == 4) & (np.abs(t[:, :, 0].mean(1)) > L * 0.36)
    if slot["id"] == 32:                                  # the starter car's black bumpers were filed under glass
        s = g & (t[:, :, 2].mean(1) < H * 0.5)
        kind[s], tag[s], col[s], g[s] = 0, 6, 0.13, False
    lens |= g & (np.abs(t[:, :, 0].mean(1)) > L * 0.40) & (t[:, :, 2].mean(1) < H * 0.58)      # clear lamp covers
    kind[lens], tag[lens] = 4, 5
    g &= ~lens
    rear = t[:, :, 0].mean(1) < 0
    col[lens & rear] = (0.93, 0.105, 0.06)
    col[lens & ~rear] = (0.95, 0.925, 0.825)
    tex = np.where(g | lens, -1, tex)
    ref = float(np.median(col[paint].mean(1))) if paint.any() else 1.0
    if color:
        col[paint] = np.array(list(bytes.fromhex(color))) / 255
    return dict(t=t.astype("f"), col=col.astype("f"), vn=vn.astype("f"), tag=tag, kind=kind,
                uv=uv, tex=tex, images=images, ref=max(ref, 0.05), sky=None, atlas=np.zeros(len(t), bool),
                color=np.zeros(3, "f"), num=slot["id"], own=not color, rubber=3)


FLIP = {3, 5, 11, 16, 29, 30, 31}
# Materials the sorting gets wrong in the archive files: {car: {material: (kind, part number, colour)}}
FIX = {2: {35: (2, 2, None), 0: (4, 5, "e02018"), 5: (4, 5, "f03020"), 1: (4, 5, "2050e0"), 7: (4, 5, "3060f0")},
       7: {6: (1, 1, "3f78a8")},
       17: {2: (0, 6, "26262a"), 3: (2, 2, None), 4: (0, 6, "1c1c1e"), 6: (4, 5, "c81810"), 8: (0, 3, "181818")},
       23: {i: (1, 1, None) for i in (16, 17, 18, 19, 20, 28)},
       24: {1: (0, 6, None)},
       29: {2: (2, 2, None)},
       30: {2: (2, 2, None), 7: (2, 2, None)},
       37: {12: (1, 1, "62665f")},
       32: {10: (1, 1, "f8f8f4"), 11: (0, 6, "2a2a2c")},       # the white body was filed as chrome
       35: {i: (1, 1, "f2c640") for i in (6, 9, 11, 12)}}
# Open or empty window holes, closed with glass a little inside the cabin's outline:
# x from, x to, belt height, roof height, half width without mirrors, how far inside
OPEN = {3: (-1.35, 0.45, 0.84, 1.24, 0.86, 0.03), 15: (-1.30, 0.80, 0.95, 1.40, 0.98, 0.04),
        23: (-0.60, 1.30, 0.68, 1.06, 0.95, 0.02), 37: (-1.62, 0.28, 1.13, 1.66, 0.80, 0.03)}
PANES = {3: [[(0.46, 0.81, 0.86), (0.12, 0.63, 1.20), (-0.45, 0.63, 1.20), (-0.50, 0.81, 0.86)]],
         37: [[(-1.66, 0.62, 1.12), (-1.66, -0.62, 1.12), (-1.62, -0.58, 1.64), (-1.62, 0.58, 1.64)],
              [(0.36, 0.66, 1.13), (0.36, -0.66, 1.13), (0.12, -0.60, 1.66), (0.12, 0.60, 1.66)]],
         48: [[(0.10, 0.65, 0.89), (-0.22, 0.52, 1.20), (-0.62, 0.55, 1.18), (-0.62, 0.67, 0.89)]],
         51: [[(0.90, 0.70, 1.25), (0.90, -0.70, 1.25), (0.58, -0.60, 1.68), (0.58, 0.60, 1.68)],
              [(-0.08, 0.64, 1.21), (-0.08, -0.64, 1.21), (-0.06, -0.56, 1.68), (-0.06, 0.56, 1.68)],
              [(0.82, 0.70, 1.18), (0.55, 0.61, 1.68), (-0.04, 0.61, 1.68), (-0.05, 0.70, 1.18)]]}
# side distance, height, half width, half height
TAIL = {8: (0.76, 0.86, 0.09, 0.20), 12: (0.64, 0.68, 0.18, 0.06), 14: (0.62, 0.87, 0.24, 0.06), 18: (0.72, 0.74, 0.17, 0.06),
        19: (0.65, 0.63, 0.20, 0.06), 24: (0.69, 0.74, 0.20, 0.06), 33: (0.65, 0.86, 0.19, 0.06), 35: (0.59, 0.67, 0.06, 0.09)}
SKEWED = {9, 17}
REMOVE = {2: [41], 13: [8], 24: [2], 29: [0], 37: [8, 14, 19], 38: [22]}           # display floors, a tent, floating text, the Jeep's decals


def lin(c):
    return np.clip(c, 0, 1) ** 2.2


def surroundings(R):
    """street reflections: bright low sky, paler overhead, a dark line of buildings, mid-grey road. Neutral
    on purpose (the owner turned down blue sky in the paint)."""
    z = R[:, 2]
    g = np.interp(z, (-1, -0.12, 0.0, 0.10, 0.24, 0.5, 1), (0.16, 0.22, 0.05, 0.10, 0.62, 0.80, 0.62))
    return g[:, None] * np.array((0.95, 1.0, 1.06), "f")


# Lamps the models have only in a texture, in black, or in ragged pieces: from .. to across (0 = middle of the car, 1 = side),
# from .. to in height (1 = roof), and which colours there belong to the lamp.
RULE = {
    "red": lambda r, g, b: (r > 1.4 * g) & (r > 1.3 * b) & (r > 0.15),
    "deep": lambda r, g, b: (g < 0.42 * r) & (r > 1.5 * b) & (r > 0.12),     # red, not orange paint
    "pale": lambda r, g, b: (np.minimum(np.minimum(r, g), b) > 0.28) & (r < 1.5 * b),
    "black": lambda r, g, b: np.maximum(np.maximum(r, g), b) < 0.33,
    "notred": lambda r, g, b: r < 1.5 * g,
    "notblue": lambda r, g, b: b < 1.4 * r,
    "notyellow": lambda r, g, b: r < 1.5 * b,
    "onblue": lambda r, g, b: r > b,
    "lime": lambda r, g, b: (g > 1.1 * b) & (g > 0.8 * r),
    "amber": lambda r, g, b: g < 0.52 * r,
    "glass": lambda r, g, b: r < 0,                                         # glass always belongs to the lamp
    "all": lambda r, g, b: r > -1,
}
TAILS = {4: (.66, .92, .42, .50, "red"), 5: (.76, 1.1, .24, .47, "red"), 9: (.74, 1.1, .41, .58, "red"), 11: (.33, .90, .48, .575, "notblue"),
         13: (.55, 1.1, .49, .61, "red"), 15: (.28, 1.1, .45, .57, "red"), 20: (.58, .95, .655, .71, "all"), 21: (.30, .74, .53, .68, "glass"),
         23: (.55, .90, .64, .77, "notred"), 26: (.40, .95, .43, .63, "deep"), 28: (.55, 1.1, .36, .48, "red"), 34: (.62, 1.1, .37, .60, "red"),
         35: (.60, .80, .34, .44, "notyellow"), 51: (.66, .86, .43, .585, "all"), 53: (.30, .90, .57, .76, "onblue"), 64: (.84, 1.1, .42, .555, "all"),
         68: (.58, 1.1, .48, .78, "deep"), 69: (.38, .75, .35, .48, "red")}
# Headlamps drawn by hand from straight views of the noses (across, height; both as above): an oval is (middle, height, half width,
# half height), anything else a list of corners. They are mirrored, so both sides always match. PALE: the file leaves these lamps
# black, body-coloured or see-through, so the lens is painted as well.
HEADS = {4: [(.70, .243, .085, .034)], 5: [[(.755, .327), (.51, .30), (.43, .252), (.67, .252), (.75, .28)]], 6: [[(.46, .40), (.69, .40), (.69, .348), (.46, .348)]],
         9: [(.643, .491, .112, .043)], 10: [(.893, .48, .068, .046), (.735, .482, .046, .032)], 11: [(.83, .457, .088, .040)],
         12: [(.864, .469, .08, .055), (.675, .469, .078, .055)], 14: [(.73, .481, .085, .05), (.555, .48, .077, .046)],
         17: [(.795, .489, .078, .043), (.625, .489, .078, .043)], 19: [[(.50, .557), (.64, .557), (.64, .492), (.50, .492)], [(.68, .557), (.82, .557), (.82, .492), (.68, .492)]],
         24: [[(.86, .50), (.50, .468), (.55, .43), (.86, .445)]], 26: [[(.70, .61), (.47, .613), (.47, .555), (.69, .54)]], 28: [(.752, .535, .115, .068)],
         29: [[(.83, .395), (.48, .395), (.46, .345), (.82, .345)]], 30: [[(.95, .505), (.82, .50), (.69, .475), (.62, .41), (.95, .425)]],
         33: [[(.85, .472), (.62, .465), (.46, .44), (.47, .412), (.84, .425)]], 34: [[(.47, .405), (.80, .41), (.92, .375), (.90, .35), (.47, .34)]],
         36: [[(.445, .48), (.84, .48), (.82, .41), (.445, .41)]], 37: [(.468, .571, .092, .052)], 38: [(.561, .4085, .068, .032)], 49: [(.74, .512, .13, .082)],
         51: [(.777, .407, .095, .05)], 52: [(.612, .438, .104, .053)], 53: [[(0.25, .62), (.80, .62), (.80, .43), (.25, .43)]],
         55: [(.79, .547, .048, .032), (.69, .545, .048, .034)], 58: [[(.672, .537), (.843, .537), (.843, .473), (.672, .473)], [(.462, .537), (.622, .537), (.622, .473), (.462, .473)]],
         64: [[(.55, .58), (.92, .58), (.92, .495), (.55, .495)]], 66: [(.764, .588, .105, .058), (.764, .449, .105, .06)], 67: [(.748, .4335, .08, .05), (.548, .4335, .08, .05)],
         69: [(.625, .585, .175, .075)]}
PALE = {5, 6, 17, 19, 24, 26, 30, 33, 34, 37, 55}
COLOURS = {53: "lime", 64: "pale", 69: "pale"}                    # only this colour inside the shape


def head_shapes(num, P, W, H):
    a, t = np.abs(P[:, 1]) / (W / 2), P[:, 2] / H
    out = np.zeros(len(P), bool)
    for s in HEADS[num]:
        if isinstance(s, tuple):
            out |= ((a - s[0]) / s[2]) ** 2 + ((t - s[1]) / s[3]) ** 2 < 1
            continue
        odd = np.zeros(len(P), bool)
        for (x0, y0), (x1, y1) in zip(s, s[1:] + s[:1]):
            if y0 != y1:
                odd ^= ((y0 > t) != (y1 > t)) & (a < (x1 - x0) * (t - y0) / (y1 - y0) + x0)
        out |= odd
    return out


# Where lamps found by their material may be (smallest distance from the middle, smallest height); the defaults leave out badges,
# grilles and fog lamps.
LIMIT = {1: (0, .2), 2: (.45, .42), 14: (.0, .46), 30: (.5, .3), 31: (.42, .42), 37: (.40, .3), 27: (.0, .42), 12: (0, .40), 10: (0, .30),
         22: (.3, .3), 36: (0, .3), 46: (.3, .2), 69: (2, 2), 40: (.2, .39), 41: (.2, .38), 43: (.2, .39), 54: (.2, .50), 59: (.2, .40),
         60: (.2, .445), 62: (.2, .41)}
OUTER = {3: .985, 16: .95, 31: .97, 32: .90}                       # beyond this it is a side marker


def lamps_of(geo, P, N, kind, base, L, W, H):
    """which lamp each sample belongs to: 1 tail lamp, 2 headlamp, 0 none"""
    num = geo["num"]
    r, g, b = base.T
    across, tall = np.abs(P[:, 1]) / (W / 2), P[:, 2] / H
    near, low = LIMIT.get(num, (.20, .30))
    lit = (kind == 4) & (tall > low) & (tall < 0.85)
    red = (r > 0.30) & (r > 1.9 * g) & (r > 1.9 * b)
    out = np.where(lit & red & (P[:, 0] < -0.30 * L) & (across > near), 1, 0)
    out = np.where(lit & ~red & (P[:, 0] > 0.25 * L) & (across > max(near, .42)) & (across < OUTER.get(num, 2)) & (num not in HEADS), 2, out)
    if num in TAILS:
        y0, y1, z0, z1, rule = TAILS[num]
        s = (P[:, 0] < -0.36 * L) & (N[:, 0] < 0.3) & (across > y0) & (across < y1) & (tall > z0) & (tall < z1)
        s &= RULE[rule](r, g, b) | ((kind == 2) & (rule in ("glass", "all"))) | (lit & red)
        out = np.where(out == 1, 0, out)
        out[s] = 1
    if num in HEADS:
        s = head_shapes(num, P, W, H) & (P[:, 0] > (0.18 if num in (19, 26, 28, 33) else 0.30) * L) & (N[:, 0] > (-0.3 if num in (11, 17, 26, 55) else 0.05))
        if num in COLOURS:
            s &= RULE[COLOURS[num]](r, g, b)
        out[s] = 2
    return out


# Where the game's camera stands for each of the four levels: how far from the middle of the car and how high (metres).
# The game looks level, so a picture is a plain projection onto the upright plane through the car's middle: what is nearer
# than that is bigger and lower, what is farther smaller and higher. Until v3.16 the cars were drawn without perspective,
# from too low: the nose came out as big as the tail and every car seemed to sit on its back wheels.
# The numbers are in tools/car_camera.py.
CAMERA = eval(os.environ.get("BAKE_CAMERA", "car_camera.CAMERA"))              # the variable: previews


def render(model, geo, angle, level, step):
    L, W, H, wb = model["size"]
    far, high = CAMERA[level]
    far += car_camera.stand_back(L, H)
    elevation = np.degrees(np.arctan2(high - 0.45 * H, far))         # for the light and the reflections only
    sn, cs = sin(angle), cos(angle)
    up, flat = sin(radians(elevation)), cos(radians(elevation))
    # rows: screen right, screen down, away from the camera. x forward, y left, so right of (cs, sn) is (sn, -cs)
    view = np.array([[sn, -cs, 0], [-cs * up, -sn * up, -flat], [cs * flat, sn * flat, -up]], "f")
    tri = geo["t"]
    away = tri @ np.array((cs, sn, 0), "f") + far
    q = np.stack([tri @ np.array((sn, -cs, 0), "f") * far / away, (high - tri[:, :, 2]) * far / away - high, -far * far / away], 2).astype("f")
    low = np.floor(q[:, :, :2].min((0, 1)) / step).astype(int) - 3
    w, h = (np.ceil(q[:, :, :2].max((0, 1)) / step).astype(int) - low + 3).tolist()
    idx, u, v, _ = shoot(q, np.eye(3, dtype="f"), step / SS, low * SS, w * SS, h * SS)
    hit = idx >= 0
    k = idx[hit]
    b = np.stack([1 - u[hit] - v[hit], u[hit], v[hit]], 1) / away[k]
    b /= b.sum(1, keepdims=True)
    P = np.einsum("ij,ijk->ik", b, tri[k])
    N = np.einsum("ij,ijk->ik", b, geo["vn"][k])
    N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
    V = P - np.array((-cs * far, -sn * far, high), "f")
    V = (V / np.linalg.norm(V, axis=1, keepdims=True)).astype("f")
    # Several models have panels facing inward: turn normals the way the visible side of the triangle looks
    T = tri[k]
    G = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
    G[np.einsum("ij,ij->i", G, V) > 0] *= -1
    N[np.einsum("ij,ij->i", N, G) < 0] *= -1
    kind, tag = geo["kind"][k], geo["tag"][k]
    base = geo["col"][k].copy()
    for im in np.unique(geo["tex"][k]):
        if im < 0:
            continue
        s = geo["tex"][k] == im
        a = geo["images"][im]
        c = np.einsum("ij,ijk->ik", b[s], geo["uv"][k[s]])
        px = a[((c[:, 1] % 1) * a.shape[0]).astype(int) % a.shape[0], ((c[:, 0] % 1) * a.shape[1]).astype(int) % a.shape[1]] / 255.0
        paint = kind[s] == 1
        atl = geo["atlas"][k[s]]
        if atl.any():
            hue = (px.max(1) - px.min(1) > 0.085) & (px.max(1) > 0.22) & atl
            if geo["num"] == 49:                          # the Mini: blue glass and red paint share one texture
                pane = atl & (P[s, 2] > 0.60 * H) & (px[:, 2] > px[:, 0] * 0.92) & (np.abs(N[s, 2]) < 0.93) & (px.max(1) < 0.75)
                kind[s] = np.where(pane, 2, kind[s])
                atl = atl & ~pane
                bare = (P[s, 2] > 0.20 * H) & (P[s, 2] < 0.56 * H) & (np.abs(N[s, 1]) > 0.5) & (px.max(1) > 0.3) & (np.abs(P[s, 0]) < 0.38 * L)
                hue = ((px[:, 0] > px[:, 1] * 1.45) | bare) & atl      # bare metal patches get painted
            if geo["num"] == 48:                          # door roundel, scuffs and stickers get painted
                hue |= atl & (P[s, 2] > 0.24 * H) & (P[s, 2] < 0.62 * H) & (np.abs(P[s, 0]) < 0.42 * L) & (px.max(1) > 0.10)
            kind[s] = np.where(atl, hue, kind[s])
            tag[s] = np.where(atl, hue, tag[s])
            paint = np.where(atl, hue, paint)
            base[s] = np.where(atl[:, None], geo["color"], base[s])
        if geo.get("own"):                              # its own paint and markings, from the texture
            if geo["num"] == 5:                           # no real aid organisation's emblem or name on the box
                z = P[s, 2]
                blank = ((z > 1.95) & (P[s, 0] > 0.6) & (px.max(1) - px.min(1) < 0.25)) | ((z > 0.7) & (z < 1.25) & (P[s, 0] > 0.9) & (np.abs(N[s, 1]) > 0.8) & (px.max(1) - px.min(1) < 0.25)) | ((z > 1.32) & (z < 2.75) & (((np.abs(N[s, 1]) > 0.8) & (P[s, 0] < 1.1)) | (P[s, 0] < -0.44 * L))) | ((z > 2.72) & (np.abs(N[s, 2]) > 0.8)) | ((z > 2.55) & (np.abs(N[s, 1]) > 0.6))
                pane = paint & (P[s, 0] < -0.44 * L) & (z > 1.72) & (z < 2.18) & (np.abs(np.abs(P[s, 1]) - 0.40) < 0.17)
                px = np.where((blank & paint)[:, None], 0.93, px)
                kind[s] = np.where(pane, 2, kind[s])
            if geo["num"] == 7:                           # the bus keeps its white top; its lower half stays the game's blue
                o = (px[:, 0] - px[:, 2] > 0.2) & paint
                px = np.where(o[:, None], np.array((0.24, 0.46, 0.66)) * (px.mean(1) / max(np.median(px[o].mean(1)) if o.any() else 1, 0.05))[:, None], px)
            if geo["num"] == 23:                          # its windscreen shares the roof's texture
                pane = (P[s, 0] > 0.2) & (P[s, 2] > 0.70) & (N[s] @ np.array((1, 0, 0), "f") > 0.15) & (px.max(1) - px.min(1) < 0.06) & (px.mean(1) > 0.2) & paint
                kind[s] = np.where(pane, 2, kind[s])
            if geo["num"] == 4:                           # the van's blue-black paint, a shade more neutral
                px = px * np.where(paint[:, None], (1.14, 1.06, 0.94), 1)
            base[s] = np.minimum(px, 0.95)
            continue
        if geo["num"] == 24:                              # its rear window shares the paint's texture
            pane = paint & (P[s, 2] > 0.60 * H) & (px.max(1) < 0.25) & (np.abs(P[s, 0]) < 0.40 * L) & (np.abs(P[s, 1]) < 0.36 * W)
            kind[s] = np.where(pane, 2, kind[s])
        shade = np.clip(px.mean(1) / geo["ref"], 0.25, 1.1)
        if geo["num"] in (48, 49, 63):                        # rust and scratches read as noise at sprite size
            shade = np.where(shade > (0.1 if geo["num"] == 63 else 0.45), 1, shade)
        base[s] = np.where(paint[:, None], base[s] * shade[:, None], px)
    if geo["num"] in TAIL:                                # tail lamps the file leaves dark or body-coloured
        lat, tall, a, b = TAIL[geo["num"]]
        s = (P[:, 0] < -0.42 * L) & (np.abs(np.abs(P[:, 1]) - lat) < a) & (np.abs(P[:, 2] - tall) < b) & (N[:, 2] < 0.8)
        kind[s], tag[s], base[s] = 4, 5, (0.93, 0.105, 0.06)
    if geo["num"] in PALE:
        front = (P[:, 0] > (0.18 if geo["num"] in (19, 26, 33) else 0.30) * L) & (N[:, 0] > (-0.3 if geo["num"] in (11, 17, 26, 55) else 0.05))
        if geo["num"] == 17:                              # the doors over its lamps are open; one was missing, the other body-coloured
            a, t = np.abs(P[:, 1]) / (W / 2), P[:, 2] / H
            s = front & (a > .51) & (a < .90) & (t > .435) & (t < .545)
            kind[s], tag[s], base[s] = 0, 0, (0.05, 0.05, 0.055)
        s = head_shapes(geo["num"], P, W, H) & front
        kind[s], tag[s], base[s] = 4, 5, (0.95, 0.925, 0.825)
    if geo["num"] == 25:
        part = coupe_panes(P, N) * (kind == 1)
        kind = np.where(part == 1, 2, np.where(part > 1, 4, kind))
        tag = np.where(part == 1, 2, np.where(part > 1, 5, tag))
        base[part == 2], base[part == 3] = (0.93, 0.105, 0.06), (0.95, 0.925, 0.825)
    # Light. Open sky with the car shading itself, plus a sun high over the camera's right shoulder.
    if geo["sky"] is None:
        geo["sky"] = [(d, DepthMap(tri, d)) for d in SKY]
    Q = P + N * 0.03
    amb = np.zeros(len(P))
    for d, m in geo["sky"]:
        amb += np.maximum(N @ d + 0.15, 0) * m(Q)
    amb /= sum(max(d[2] + 0.15, 0) for d, _ in geo["sky"])      # 1 = a roof under open sky
    toward = np.array((-cs, -sn, 0))
    sun = 0.80 * np.array((0, 0, 1)) + 0.42 * toward + 0.34 * view[0]      # over the camera's right shoulder
    sun /= np.linalg.norm(sun)
    shade = DepthMap(tri, sun)                            # soft-edged: the mean of a few nearby samples
    r0, r1 = shade.view[0] * 0.05, shade.view[1] * 0.05
    ndl = np.maximum(N @ sun, 0) * sum(shade(P + N * 0.07 + d, 0.06).astype("f") for d in (0 * r0, r0, -r0, r1, -r1)) / 5
    bounce = np.maximum(0.55 - 0.45 * N[:, 2], 0) * np.clip(0.35 + P[:, 2] * 0.5, 0, 1)
    E = 0.46 * amb + 0.68 * ndl + 0.19 * bounce
    # road grime and shade gather low on the body
    E *= np.interp(P[:, 2], (0.05, 0.45), (0.72, 1))
    alb = lin(np.where((kind == 0)[:, None], np.maximum(base, 0.13), base))     # black trim keeps some shape
    rgb = alb * E[:, None]
    nv = np.einsum("ij,ij->i", N, V)
    R = V - 2 * nv[:, None] * N
    env = surroundings(R) * np.clip(amb * 1.6 + 0.25, 0, 1)[:, None]
    fres = (1 - np.minimum(np.abs(nv), 1)) ** 4
    s = kind == 1
    lum = np.maximum(alb @ W3, 0.02)[:, None]
    tint = 0.45 + 0.55 * np.clip(alb / lum, 0, 2.5)                # reflections pick up the paint colour
    rgb[s] += ((0.035 + 0.25 * fres)[:, None] * env * tint)[s]
    s = kind == 2
    # every window on every car: the same dark blue-grey, a little lighter where it mirrors the sky
    sheen = np.clip((0.35 + 1.1 * fres)[:, None] * env ** 2 * 2.4, 0, 1)
    rgb[s] = (np.array((0.010, 0.015, 0.024)) * (1 - sheen) + np.array((0.040, 0.050, 0.068)) * sheen)[s]
    s = kind == 3
    rgb[s] = (alb * E[:, None] * 0.55 + (0.25 + 0.75 * alb) * env * 0.65)[s]
    s = kind == 4
    rgb[s] = (alb * (0.55 + 0.45 * np.clip(E, 0, 1))[:, None] + 0.05 * env)[s]
    s = tag == geo.get("rubber", 4)
    rgb[s] = np.minimum(rgb[s], 0.05)
    buf = np.zeros((h * SS, w * SS, 3))
    buf[hit] = np.clip(rgb, 0, 1.6)
    cover = hit.reshape(h, SS, w, SS).sum((1, 3))
    mean = buf.reshape(h, SS, w, SS, 3).sum((1, 3)) / np.maximum(cover, 1)[..., None]
    out = np.clip(mean, 0, 1.6) ** (1 / 2.2)
    # Soft shoulder: highlights end just under the brightest building fronts, and keep their hue
    l = np.maximum(out @ W3, 1e-4)
    knee, roll = 0.52, 0.34
    out *= (np.where(l > knee, knee + roll * (1 - np.exp(-(l - knee) / roll)), l) / l)[..., None]
    l = (out @ W3)[..., None]
    out = np.clip(l + (out - l) * 1.12, 0, 1)
    # which lamp a pixel belongs to: 1 tail, 2 head (the middle one of a pixel's samples)
    lamp = lamps_of(geo, P, N, kind, base, L, W, H)
    lamp_at = np.zeros((h * SS, w * SS), np.uint8)
    lamp_at[hit] = lamp
    T = np.zeros((h * SS, w * SS), np.uint8)
    T[hit] = tag
    tags = T[1::SS, 1::SS].copy()
    solid = cover >= 4
    X, Y = np.meshgrid((np.arange(w) + low[0] + 0.5) * step, (np.arange(h) + low[1] + 0.5) * step)
    Y = np.maximum(Y + high, 0.05) / far                 # the ground under each pixel: X to the right, Y toward the camera
    X, Y = X / (Y * far) * high, far - high / Y
    shadow = (np.abs(Y * cs - X * sn) < L * 0.49) & (np.abs(Y * sn + X * cs) < W * 0.5)
    tags[~solid] = 0
    mask = solid.astype("u1") + 2 * (shadow & ~solid).astype("u1")
    yy, xx = np.nonzero(mask)
    i, j, t, b = xx.min(), xx.max() + 1, yy.min(), yy.max() + 1
    lamps = lamp_at[1::SS, 1::SS] * solid
    spot, n = ndimage.label(lamps == 2, np.ones((3, 3)))             # stray dots beside a headlamp
    size = np.bincount(spot.ravel())
    for k in range(1, n + 1):
        if size[k] <= max(1, min(4, size[1:].max() // 8)):
            lamps[spot == k] = 0
    lamps[ndimage.binary_fill_holes(lamps == 2) & (lamps == 0) & solid] = 2
    pixels = np.dstack((np.clip(out, 0, 1) * 255 * solid[..., None], tags, mask, lamps)).astype("u1")
    return pixels[t:b, i:j], (i + low[0], t + low[1], round(step * 4096))


# Metres a pixel of the two near levels (v2.38; the others: fleet.detail_scale). The nearest is only drawn within
# about 7 m of the camera, where a screen pixel is 0.04 m down to 0.015 m: it was 0.035 to 0.040 and looked blocky.
STEP = [float(os.environ.get("BAKE_STEP%d" % i, step)) for i, step in enumerate((0.034, 0.043, 0.050))] + [None]
if __name__ == "__main__":
    out_dir = Path(os.environ["BAKE_OUT"]) if "BAKE_OUT" in os.environ else None
    only = eval(os.environ.get("BAKE_POSES", "None"))      # previews: (level, heading) pairs
    jobs = [(c["id"], c["name"], c, None) for c in cars]
    jobs += [(s["id"], s["vehicle"], None, s) for s in json.load(open("art/fleet/fleet.json"))["slots"]]
    for num, name, car, slot in jobs:
        if len(sys.argv) > 2 and str(num) not in sys.argv[2:]:
            continue
        print(num, name, flush=True)
        if car:
            geo = load(car)
        else:
            geo = load_first(slot, cache / ("%d.glb" % num))
            car = {"size": [slot["dims_m"][2], fleet.body_w(slot), slot["dims_m"][1], 0]}
        views = {}
        for level in range(len(CAMERA)):
            count = fleet.CAR_ANGLES[level] // 2
            for i in range(count + 1):
                if only and (level, i) not in only:
                    continue
                resolution = STEP[level] or fleet.detail_scale(level, i)
                pixels, meta = render(car, geo, -pi * i / count, level, resolution)      # heading i has the nose to the left
                key = f"v{level}_{i}"
                views[key] = pixels
                views[key + "_pivot"] = np.array(meta, "<i2")
        where = out_dir / f"{num}.npz" if out_dir else folder / f"{num}.npz" if num >= 40 else Path("art/fleet/views") / f"{num:02d}.npz"
        np.savez_compressed(where, **views)
