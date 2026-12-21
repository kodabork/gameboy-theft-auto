"""Optional offline rebuild of the original CC BY mesh renders for cars 40–69.
Run from the project root. The game build uses the checked-in views.
"""

import ctypes
import hashlib
import json
import subprocess
import sys
from math import sin, cos, pi, radians
from pathlib import Path
import numpy as np
import gltf_load
import fleet

folder = Path("art/borough")
cars = json.loads((folder / "catalog.json").read_text())
cache = Path(sys.argv[1])
cache.mkdir(exist_ok=True, parents=True)
Path("build").mkdir(exist_ok=True)
subprocess.run(
    [
        "cc",
        "-O3",
        "-shared",
        "-fPIC",
        "tools/fleet_raster.c",
        "-lm",
        "-o",
        "build/fleet_raster.so",
    ],
    check=True,
)
raster = ctypes.CDLL("build/fleet_raster.so").raster
raster.restype = None


def load(car):
    path = cache / Path(car["path"]).name
    if not path.exists():
        url = (
            "https://huggingface.co/datasets/allenai/objaverse/resolve/main/"
            + car["path"]
        )
        subprocess.run(["curl", "-fLsS", url, "-o", path], check=True)
    assert hashlib.sha256(path.read_bytes()).hexdigest() == car["sha256"]
    t, col, alpha, n, mi, mats, _ = gltf_load.load(str(path))
    keep = ~np.isin(mi, car["remove"])
    t, col, n, mi = t[keep], col[keep], n[keep], mi[keep]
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
    if car["reverse"]:
        a += pi
    rot = np.array([[cos(a), -sin(a), 0], [sin(a), cos(a), 0], [0, 0, 1]])
    t = t @ rot
    scale = [L, W * 1.065, H] / np.ptp(t, axis=(0, 1))
    t = (t - t.min((0, 1))) * scale - [L / 2, W * 1.065 / 2, 0]
    norm = np.nan_to_num(n.mean(1) @ rot) / scale
    bad = np.linalg.norm(norm, axis=1) < 1e-7
    norm[bad] = np.cross(t[bad, 1] - t[bad, 0], t[bad, 2] - t[bad, 0])
    norm /= np.maximum(np.linalg.norm(norm, axis=1, keepdims=True), 1e-12)
    x, y, z = t.mean(1).T
    body = np.isin(mi, car["paint"])
    glass = np.isin(mi, car["glass"])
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
        body |= (mi == 3) & (col.min(1) > 0.63)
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
        49: (0.47, 0.08, 0.40),
        51: (0.43, 0.044, 0.41),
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
    return t.astype("f"), col, norm, tag, lamps


def render(model, geo, angle, elevation, step):
    triangles, col, norm, tags, lamps = geo
    L, W, H, wb = model["size"]
    sn, cs = sin(angle), cos(angle)
    up, flat = sin(radians(elevation)), cos(radians(elevation))
    view = np.array(
        [[-sn, cs, 0], [-cs * up, -sn * up, -flat], [cs * flat, sn * flat, -up]], "f"
    )
    p = triangles @ view.T
    # Broad sky and soft directional lighting. No reflection or dither layer.
    key = norm @ (-0.34 * view[2] - 0.37 * view[0] + np.array([0, 0, 0.8]))
    light = np.clip(0.61 + 0.53 * np.maximum(key, 0) + 0.13 * norm[:, 2], 0.34, 1.22)
    light[lamps] = 1
    rgb = col * light[:, None] * 245 + np.array([6, 8, 12])
    colors = np.ascontiguousarray(np.column_stack([np.clip(rgb, 0, 255), tags]), "u1")
    # Render with 3x coverage sampling and preserve crisp material boundaries.
    low = np.floor(p[:, :, :2].min((0, 1)) / step).astype(int) - 3
    w, h = np.ceil(p[:, :, :2].max((0, 1)) / step).astype(int) - low + 3
    p[:, :, :2] = (p[:, :, :2] / step - low) * 3 - 0.5
    p = np.ascontiguousarray(p, np.float32)
    rgba = np.zeros((h * 3, w * 3, 4), np.uint8)
    depth = np.full(rgba.shape[:2], 100, np.float32)
    raster(
        int(w * 3),
        int(h * 3),
        len(colors),
        *[ctypes.c_void_p(a.ctypes.data) for a in (p, colors, rgba, depth)],
    )
    coverage = (depth < 100).reshape(h, 3, w, 3).sum((1, 3))
    rgb = (
        rgba[:, :, :3].reshape(h, 3, w, 3, 3).sum((1, 3))
        / np.maximum(coverage, 1)[:, :, None]
    )
    tag = rgba[1::3, 1::3, 3].copy()
    solid = coverage >= 4
    X, Y = np.meshgrid(
        (np.arange(w) + low[0] + 0.5) * step, (np.arange(h) + low[1] + 0.5) * step / up
    )
    shadow = (np.abs(Y * cs + X * sn) < L * 0.49) & (np.abs(Y * sn - X * cs) < W * 0.5)
    tag[~solid] = 0
    mask = solid.astype("u1") + 2 * (shadow & ~solid).astype("u1")
    yy, xx = np.nonzero(mask)
    i, j = xx.min(), xx.max() + 1
    t, b = yy.min(), yy.max() + 1
    pixels = np.dstack((rgb, tag, mask)).astype("u1")
    return pixels[t:b, i:j], (i + low[0], t + low[1], round(step * 4096))


for car in cars:
    if len(sys.argv) > 2 and str(car["id"]) not in sys.argv[2:]:
        continue
    print(car["id"], car["name"], flush=True)
    geo = load(car)
    views = {}
    for level, (el, _) in enumerate(fleet.ELEV):
        count = fleet.CAR_ANGLES[level] // 2
        for i in range(count + 1):
            resolution = fleet.detail_scale(level, i)
            pixels, meta = render(car, geo, pi * i / count, el, resolution)
            key = f"v{level}_{i}"
            views[key] = pixels
            views[key + "_pivot"] = np.array(meta, "<i2")
    np.savez_compressed(folder / f"{car['id']}.npz", **views)
