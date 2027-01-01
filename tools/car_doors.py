"""The front door of every car: cut out of its own model and swung open, and the seat behind it (v3.18).

    python3 tools/car_doors.py <folder with the .glb files> [car numbers]      writes art/doors/NN.npz

One view is enough: getting in, the camera stands VIEW steps of 5.6 degrees beside the car's tail (game.c getin_*), and the
door on the other side is the same picture mirrored. borough.py packs them. All pictures of a car are taken with the camera of
its own nearest level (bake_fleet.py), so they lie exactly over the car's ordinary picture:
  seat       what shows through the opening, and only there
  door1..3   the door ajar, half and wide open; the door that is shut is the car's ordinary picture
and where (pixels from the car's pivot) somebody stands beside the door, and sits."""
import os
import sys
from math import cos, pi, radians, sin
from pathlib import Path
import numpy as np
from scipy import ndimage
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake_fleet as bf
import car_camera

VIEW = 6                          # of the 64 headings: 33.75 degrees
OPEN = (22, 46, 68)               # degrees
# Seen from the side, metres from the car's middle (forwards) and over the ground: hinge, rear edge, where the windscreen
# meets the roof, height of the waistline, top of the window, sill
DOORS = {
    1: (.89, -.29, .24, .99, 1.43, .33), 2: (.97, -.15, .46, .95, 1.34, .27), 3: (.65, -.47, .08, .95, 1.31, .34), 4: (2.85, 2.0, 2.8, 1.4, 2.05, .62),
    5: (2.05, 1.30, 1.82, 1.35, 2.1, .33), 6: (1.63, .61, 1.23, 1.2, 1.8, .33), 7: (1.36, .71, 1.3, 1.26, 1.61, .80), 8: (1.0, -.08, .38, 1.08, 1.69, .27),
    9: (1.2, .45, 1.03, 1.22, 1.64, .66), 10: (.92, -.68, .18, .95, 1.26, .25), 11: (.87, -.38, .19, .8, 1.14, .28), 12: (.78, -.78, .03, .86, 1.16, .25),
    13: (.94, -.58, .33, 1.0, 1.34, .29), 14: (.88, -.5, .37, 1.0, 1.33, .28), 15: (.9, -.04, .5, 1.0, 1.34, .3), 16: (.57, -.88, .13, .87, 1.19, .24),
    17: (.85, -.6, .34, 1.0, 1.35, .34), 18: (.9, -.5, .3, .87, 1.17, .2), 19: (.7, -.22, .23, .68, .94, .33), 20: (.85, -.52, .13, .72, 1.0, .22),
    21: (.83, -.46, .18, .83, 1.09, .26), 22: (.93, -.32, .21, .7, 1.0, .21), 23: (.84, -.49, .28, .74, .97, .28), 24: (.82, -.58, .17, .86, 1.16, .2),
    25: (.66, -.6, .13, .84, 1.16, .2), 26: (.94, -.62, .08, .81, 1.14, .2), 27: (.9, -.5, .1, .84, 1.16, .21), 28: (.65, -.56, .06, .9, 1.23, .25),
    29: (.9, -.42, .12, .79, 1.12, .2), 30: (.93, -.15, .17, .96, 1.37, .25), 31: (.96, -.25, .19, .95, 1.3, .25), 32: (.85, -.5, .13, .82, 1.18, .22),
    33: (.95, -.1, .3, .96, 1.3, .25), 34: (.94, 0, .3, .98, 1.36, .25), 35: (.66, -.26, .3, .98, 1.33, .32), 36: (.87, -.3, .24, 1.0, 1.4, .27),
    37: (.88, -.48, .22, 1.25, 1.7, .62), 38: (1.07, .08, .9, 1.35, 1.86, .58), 39: (1.1, 0, .53, 1.22, 1.66, .35), 40: (.88, -.6, .17, .86, 1.2, .22),
    41: (.85, -.32, .28, .85, 1.27, .22), 42: (.8, -.46, .15, .93, 1.33, .22), 43: (1.23, .18, .7, 1.28, 1.8, .39), 44: (.9, -.24, .28, .96, 1.38, .25),
    45: (1.1, .12, .63, 1.29, 1.79, .45), 46: (.47, -.58, .1, .84, 1.17, .34), 47: (.88, -.08, .37, .98, 1.34, .24), 48: (.49, -.74, -.1, .87, 1.21, .24),
    49: (.57, -.62, .25, .96, 1.33, .35), 50: (.83, -.34, .29, .94, 1.37, .25), 51: (.96, -.15, .6, 1.18, 1.61, .41), 52: (.57, -.27, .31, .87, 1.18, .27),
    53: (.72, -.41, .13, .88, 1.18, .26), 54: (.91, -.55, .22, 1.21, 1.53, .45), 55: (.83, -.2, .25, .73, 1.02, .23), 56: (.8, -.59, .06, .84, 1.2, .23),
    57: (.92, -.24, .29, .9, 1.3, .23), 58: (.9, -.36, .22, .89, 1.26, .24), 59: (.64, -.31, .25, .84, 1.25, .29), 60: (.44, -.63, -.2, .84, 1.11, .27),
    61: (.9, -.16, .35, .84, 1.23, .24), 62: (.77, -.42, .28, .82, 1.21, .23), 63: (.44, -.73, -.09, .87, 1.2, .22), 64: (1.19, .14, .77, 1.25, 1.73, .6),
    65: (.93, -.17, .25, .98, 1.35, .24), 66: (.92, -.45, .52, .93, 1.3, .32), 67: (.93, -.12, .39, .88, 1.25, .27), 68: (.84, -.37, .3, .96, 1.4, .24),
    69: (.62, -.18, .3, 1.05, 1.46, .55)}


def box(x0, x1, y0, y1, z0, z1):
    p = np.array([[x, y, z] for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)], float)
    q = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    return np.concatenate([p[[[a, b, c], [a, c, d]]] for a, b, c, d in q])


def clip(geo, planes):
    """the triangles of a model on the inner side of every plane (a . p <= d), and all that is cut off"""
    names = ("t", "vn", "uv")
    whole = ("col", "tag", "kind", "tex", "atlas")
    keep = {n: [geo[n]] for n in names + whole}
    cut = {n: [] for n in names + whole}
    for a, d in planes:
        g = {n: np.concatenate(keep[n]) for n in keep}
        s = g["t"] @ np.asarray(a, float) - d
        inside = s <= 0
        keep = {n: [g[n][inside.all(1)]] for n in g}
        for n in g:
            cut[n].append(g[n][~inside.any(1)])
        for i in np.nonzero(inside.any(1) & ~inside.all(1))[0]:
            for side, out in ((1, keep), (-1, cut)):
                poly = []
                for j in range(3):
                    k = (j + 1) % 3
                    if s[i, j] * side <= 0:
                        poly.append({n: g[n][i, j] for n in names})
                    if (s[i, j] <= 0) != (s[i, k] <= 0):
                        f = s[i, j] / (s[i, j] - s[i, k])
                        poly.append({n: g[n][i, j] * (1 - f) + g[n][i, k] * f for n in names})
                for j in range(1, len(poly) - 1):
                    for n in names:
                        out[n].append(np.stack([poly[q][n] for q in (0, j, j + 1)])[None])
                    for n in whole:
                        out[n].append(g[n][i : i + 1])
    join = lambda part: dict(geo, sky=None, **{n: np.concatenate(part[n]).astype(geo[n].dtype) for n in part})
    return join(keep), join(cut)


def part(geo, s):
    return dict(geo, sky=None, **{n: geo[n][s] for n in ("t", "vn", "uv", "col", "tag", "kind", "tex", "atlas")})


def plain(geo, t, col):
    k = len(t)
    f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    f /= np.maximum(np.linalg.norm(f, axis=1, keepdims=True), 1e-9)
    return dict(geo, sky=None, t=t.astype("f"), vn=np.repeat(f[:, None], 3, 1).astype("f"), uv=np.zeros((k, 3, 2)), col=np.tile(np.array(col, "f"), (k, 1)),
                tag=np.zeros(k, np.uint8), kind=np.zeros(k, np.uint8), tex=np.full(k, -1), atlas=np.zeros(k, bool))


def join(*g):
    return dict(g[0], sky=None, **{n: np.concatenate([a[n] for a in g]) for n in ("t", "vn", "uv", "col", "tag", "kind", "tex", "atlas")})


def shell(geo, W):
    """which triangles lie within 20 cm of what you see of the car's left side: the door's skin, glass and trim, not the seats"""
    view = np.array([[1, 0, 0], [0, 0, -1], [0, -1, 0]], "f")
    st = .02
    q = geo["t"].reshape(-1, 3)
    low = np.floor(np.array((q[:, 0].min(), -q[:, 2].max())) / st) - 2
    w, h = int(np.ptp(q[:, 0]) / st) + 6, int(np.ptp(q[:, 2]) / st) + 6
    z = bf.shoot(geo["t"], view, st, low, w, h)[3]
    z = np.where(z > 1e8, 1e9, z)
    near = ndimage.minimum_filter(z, 3)
    m = geo["t"].mean(1)
    x, y = (np.clip((v / st - low[i]).astype(int), 0, n - 1) for i, (v, n) in enumerate(((m[:, 0], w), (-m[:, 2], h))))
    return -m[:, 1] < near[y, x] + .20


def put(pixels, meta, size, at):
    """a picture of render() on a sheet whose corner is at, as drawn pixels, 0/1 solid"""
    out = np.zeros(size + (6,), np.uint8)
    y, x = meta[1] - at[1], meta[0] - at[0]
    h, w = pixels.shape[:2]
    y0, x0, y1, x1 = max(y, 0), max(x, 0), min(y + h, size[0]), min(x + w, size[1])
    if y1 > y0 and x1 > x0:
        out[y0:y1, x0:x1] = pixels[y0 - y : y1 - y, x0 - x : x1 - x]
    return out


def project(car, p):
    """where a point of the car is in its picture: pixels from the pivot"""
    L, W, H, _ = car["size"]
    far, high = bf.CAMERA[0]
    far += car_camera.stand_back(L, H)
    a = -pi * VIEW / 32
    away = p[0] * cos(a) + p[1] * sin(a) + far
    s = far / away / bf.STEP[0]
    return (p[0] * sin(a) - p[1] * cos(a)) * s, ((high - p[2]) * s - high / bf.STEP[0])


def bake(num, geo, car):
    L, W, H, _ = car["size"]
    hinge, rear, roof, waist, top, sill = DOORS[num]
    angle = -pi * VIEW / 32
    shot = lambda g: bf.render(car, g, angle, 0, bf.STEP[0])
    # the door: everything inside its outline on the left side (y > 0), as deep as the door is thick
    s = np.hypot(hinge - roof, top - waist)
    planes = [((1, 0, 0), hinge), ((-1, 0, 0), -rear), ((0, 0, 1), top), ((0, 0, -1), -sill), ((0, -1, 0), -.16 * W),
              (((top - waist) / s, 0, (hinge - roof) / s), ((top - waist) * hinge + (hinge - roof) * waist) / s)]
    inside, rest = clip(geo, planes)
    rubber = inside["tag"] == geo.get("rubber", 4)
    skin = shell(inside, W) & ~(rubber & (inside["t"][:, :, 2].mean(1) < .75))
    door, rest = part(inside, skin), join(rest, part(inside, ~skin))
    # which pixels of the ordinary picture are the door
    both = join(rest, door)
    mark = np.concatenate((np.zeros(len(rest["t"]), bool), np.ones(len(door["t"]), bool)))
    full, at = shot(geo)
    size, corner = full.shape[:2], at[:2]
    far, high = bf.CAMERA[0]
    far += car_camera.stand_back(L, H)
    sn, cs = sin(angle), cos(angle)
    away = both["t"] @ np.array((cs, sn, 0), "f") + far
    q = np.stack([both["t"] @ np.array((sn, -cs, 0), "f") * far / away, (high - both["t"][:, :, 2]) * far / away - high, -far * far / away], 2).astype("f")
    SS, st = bf.SS, bf.STEP[0]
    idx = bf.shoot(q, np.eye(3, dtype="f"), st / SS, np.array(corner) * SS, size[1] * SS, size[0] * SS)[0]
    hole = np.where(idx >= 0, mark[idx], False).reshape(size[0], SS, size[1], SS).sum((1, 3)) >= 5
    hole = ndimage.binary_closing(np.pad(hole, 2), np.ones((3, 3)))[2:-2, 2:-2] & (full[:, :, 4] == 1)
    lab, n = ndimage.label(hole)
    if n > 1:
        hole = lab == 1 + np.argmax(np.bincount(lab.ravel())[1:])
    # behind it: dark trim, a seat, the steering wheel's side of the dashboard
    seat_x, seat_y, seat_z = rear + .34 * min(hinge - rear, 1.1) + .05, .25 * W, max(sill + .12, waist - .56)
    trim = [(box(rear - .5, hinge + .2, -.45 * W, .30 * W, sill - .05, sill + .02), (.13, .13, .14)),                   # floor
            (box(rear - .6, hinge + .3, -.34 * W, -.30 * W, sill, top), (.10, .10, .11)),                                 # the far side
            (box(hinge - .18, hinge + .25, -.36 * W, .36 * W, sill + .25, waist - .04), (.16, .16, .17)),              # dashboard
            (box(seat_x - .22, seat_x + .30, .10 * W, .40 * W, sill + .02, seat_z), (.34, .30, .27)),                       # cushion
            (box(seat_x - .36, seat_x - .18, .10 * W, .40 * W, seat_z - .05, min(seat_z + .58, top - .06)), (.40, .35, .31)),      # its back
            (box(rear - .04, rear + .02, .30 * W, .40 * W, sill, waist), (.20, .20, .21))]                            # the door's frame
    scene = join(*([plain(geo, t, c) for t, c in trim]))
    px, m = shot(scene)
    seat = put(px, m, size, corner)
    seat[:, :, 3], seat[:, :, 5] = 0, 0
    dark = (30, 30, 33)
    seat[~(seat[:, :, 4] == 1)] = dark + (0, 1, 0)
    # the rim of the opening: the sheet metal's thickness, a shade darker than the seat's surroundings
    rim = hole & ~ndimage.binary_erosion(hole, np.ones((3, 3)))
    seat[:, :, :3][rim] = np.minimum(seat[:, :, :3][rim], 24)
    seat[:, :, 4] = hole
    seat[~hole] = 0
    out = {"seat": seat, "seat_pivot": np.array(at, "<i2")}
    # the door, swung about its front edge; its inside is dark trim with an armrest
    side = door["t"][:, :, 1].max()
    for k, turn in enumerate(OPEN):
        a = radians(-turn)                                # the rear edge goes out to the left
        c, s = cos(a), sin(a)
        R = np.array(((c, -s, 0), (s, c, 0), (0, 0, 1)), "f")
        pivot = np.array((hinge, side - .06, 0), "f")
        m3 = door["t"].mean(1)
        inner = part(door, door["kind"] != 2)
        # the trim: the door's own skin again, 5 cm further in
        lining = dict(inner, t=inner["t"] + np.array((0, -.05, 0), "f"), col=np.tile(np.array((.17, .17, .18), "f"), (len(inner["t"]), 1)),
                      kind=np.zeros(len(inner["t"]), np.uint8), tag=np.zeros(len(inner["t"]), np.uint8), tex=np.full(len(inner["t"]), -1), atlas=np.zeros(len(inner["t"]), bool))
        low = part(lining, lining["t"][:, :, 2].mean(1) < waist)
        rest_y = np.median(m3[m3[:, 2] < waist, 1]) if (m3[:, 2] < waist).any() else side
        arm = plain(geo, box(rear + .12, hinge - .35, rest_y - .12, rest_y - .05, waist - .24, waist - .17), (.38, .34, .30))
        d = join(door, low, arm)
        d["t"] = (d["t"] - pivot) @ R.T + pivot
        d["vn"] = d["vn"] @ R.T
        d["t"], d["vn"] = d["t"].astype("f"), d["vn"].astype("f")
        px, meta = shot(d)
        px[px[:, :, 4] != 1] = 0                          # no shadow of its own
        px[:, :, 5] = 0
        out["door%d" % (k + 1)], out["door%d_pivot" % (k + 1)] = px, np.array(meta, "<i2")
    out["stand"] = np.round(project(car, ((hinge + rear) / 2 - .1, W / 2 + .42, 0))).astype("<i2")
    out["sit"] = np.round(project(car, (seat_x, seat_y, seat_z))).astype("<i2")
    return out, full


def models(nums):
    first = {s["id"]: s for s in bf.json.load(open("art/fleet/fleet.json"))["slots"]}
    later = {c["id"]: c for c in bf.cars}
    for num in nums:
        if num in later:
            yield num, bf.load(later[num]), later[num]
        else:
            s = first[num]
            yield num, bf.load_first(s, bf.cache / ("%d.glb" % num)), {"size": [s["dims_m"][2], bf.fleet.body_w(s), s["dims_m"][1], 0]}


if __name__ == "__main__":
    where = Path(os.environ.get("DOORS_OUT", "art/doors"))
    where.mkdir(exist_ok=True, parents=True)
    for num, geo, car in models(list(map(int, sys.argv[2:])) or sorted(DOORS)):
        out, full = bake(num, geo, car)
        if "DOORS_OUT" in os.environ:
            out["full"] = full
        np.savez_compressed(where / ("%02d.npz" % num), **out)
        print(num, {k: v.shape for k, v in out.items() if v.ndim == 3}, flush=True)
