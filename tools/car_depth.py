"""How far away each part of a car is in its close pictures (v3.22): what bending the picture needs (render.c dent_*).
    python3 tools/car_depth.py <folder with the models> [car ...]     -> art/depth/NN.npz
Like bake_fleet.py it needs the models (fetch_cc0.py); what it makes is committed. For every picture of level 0 (33 headings,
from behind) there is a net of points 8 pixels apart over the whole picture, and for each the depth of the car there, in
1/16 m from the car's middle (away from the camera is +). Beside the car it is the depth of its nearest edge."""
import sys
from pathlib import Path
from math import pi, sin, cos
import numpy as np
from scipy import ndimage
import bake_fleet as bf, car_camera, car_doors

GRID, STEP = 8, 139 / 4096                       # pixels, metres a pixel


def depth(geo, size, angle, box):
    L, W, H, _ = size
    ox, oy, w, h = box
    far, high = car_camera.CAMERA[0]
    far += car_camera.stand_back(L, H)
    sn, cs = sin(angle), cos(angle)
    tri = geo["t"]
    away = tri @ np.array((cs, sn, 0), "f") + far
    q = np.stack([tri @ np.array((sn, -cs, 0), "f") * far / away, (high - tri[:, :, 2]) * far / away - high, -far * far / away], 2).astype("f")
    idx, u, v, _ = bf.shoot(q, np.eye(3, dtype="f"), STEP, np.array((ox, oy)), w, h)
    hit = idx >= 0
    k = idx[hit]
    b = np.stack([1 - u[hit] - v[hit], u[hit], v[hit]], 1)
    out = np.zeros((h, w))
    out[hit] = 1 / (b / away[k]).sum(1) - far
    return out, hit


def net(z, hit):
    """the points of the net: the middle of the depths close by (a wing mirror or an aerial is no reason for a cliff)"""
    h, w = z.shape
    near = ndimage.distance_transform_edt(~hit, return_distances=False, return_indices=True)
    z = ndimage.median_filter(z[near[0], near[1]], 5, mode="nearest")
    ys = np.minimum(np.arange((h + GRID - 1) // GRID + 1) * GRID, h - 1)
    xs = np.minimum(np.arange((w + GRID - 1) // GRID + 1) * GRID, w - 1)
    return np.clip(np.round(z[np.ix_(ys, xs)] * 16), -127, 127).astype(np.int8)


if __name__ == "__main__":
    out = Path("art/depth")
    out.mkdir(exist_ok=True)
    for num, geo, car in car_doors.models(list(map(int, sys.argv[2:])) or [s['id'] for s in bf.json.load(open('art/fleet/fleet.json'))['slots']] + [c['id'] for c in bf.cars]):
        src = np.load(Path("art/borough" if num >= 40 else "art/fleet/views") / ("%02d.npz" % num))
        nets, agree = {}, []
        for i in range(33):
            px = src["v0_%d" % i]
            ox, oy, upx = map(int, src["v0_%d_pivot" % i])
            assert upx == 139
            h, w = px.shape[:2]
            z, hit = depth(geo, car["size"], -i * 2 * pi / 64, (ox, oy, w, h))
            agree.append(((px[:, :, 4] == 1) == hit).mean())
            nets["n%d" % i] = net(z, hit)
        np.savez_compressed(out / ("%02d.npz" % num), size=np.array(car["size"][:3]), **nets)
        print(num, "covers the picture %.3f (worst %.3f)" % (np.mean(agree), min(agree)), "points", sum(n.size for n in nets.values()), "biggest", max(n.shape for n in nets.values()), flush=True)
