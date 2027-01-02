"""The parts of every car that a crash tears loose (v3.22): bonnet, boot lid, front left door, both bumpers, cut out of its own model.
    python3 tools/car_parts.py <folder with the .glb files> [car numbers]      writes art/parts/NN.npz

In the game each is a flat panel hanging on its hinge (src/loose.inc), with a small picture on either side. The pictures are taken here with the
camera and the light of the car's ordinary pictures, each part about as far open as it hangs, so it matches the car it came off. Metres from the
car's middle: x ahead, y left, z up. For each part NAME:
  NAME_at    bonnet, boot: x, z of the hinge; x, z of the free edge; half its width.  door: x hinge, x rear edge, z top, z sill, y.
             bumpers: x of its face, how far it reaches round the corner, z top, z foot, half its width
  NAME_out   the painted side, NAME_in the other (bumpers: NAME_out, NAME_side): rows x columns x (r, g, b, tag, solid, -), as bake_fleet.py's
A car without a boot lid or a bonnet (a van) has none of it."""
import os
import sys
from math import cos, pi, radians, sin
from pathlib import Path
import numpy as np
from scipy import ndimage
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake_fleet as bf
import car_camera
import car_doors as cd

LID = 52                          # degrees the lids are open when their pictures are taken
DOOR = 60
# where each car's real bumpers are (car 1 first): top and foot, cm above the road, read off its model. One height for all cut through bodywork
REAR = (
    (71, 34), (70, 34), (58, 29), (64, 31), (57, 31), (60, 32), (50, 31), (53, 31), (58, 38), (66, 44), (62, 47), (61, 48),
    (69, 47), (64, 36), (69, 47), (61, 41), (80, 60), (59, 28), (55, 30), (61, 41), (57, 29), (57, 24), (52, 20), (57, 26),
    (60, 32), (56, 22), (60, 36), (43, 26), (59, 30), (64, 32), (58, 30), (58, 29), (58, 30), (62, 28), (50, 32), (72, 34),
    (74, 50), (66, 51), (65, 46), (60, 29), (59, 28), (64, 30), (71, 41), (64, 33), (74, 52), (47, 28), (52, 32), (58, 31),
    (60, 30), (64, 37), (58, 38), (41, 30), (58, 34), (58, 38), (50, 36), (60, 31), (65, 32), (60, 31), (62, 30), (62, 44),
    (63, 30), (61, 26), (57, 28), (69, 48), (62, 30), (60, 34), (60, 33), (56, 24), (61, 46),)
FRONT = (
    (66, 32), (60, 28), (50, 20), (64, 32), (56, 26), (66, 33), (48, 31), (60, 26), (58, 40), (60, 30), (50, 36), (55, 42),
    (61, 38), (52, 22), (58, 36), (62, 32), (66, 55), (55, 18), (50, 18), (52, 22), (55, 24), (50, 18), (48, 18), (50, 22),
    (50, 18), (48, 18), (48, 20), (52, 26), (52, 22), (50, 20), (50, 20), (50, 22), (50, 20), (56, 24), (50, 32), (64, 32),
    (70, 40), (66, 47), (64, 44), (53, 24), (54, 26), (54, 28), (66, 35), (56, 24), (62, 32), (48, 24), (57, 27), (46, 18),
    (52, 22), (54, 26), (62, 36), (41, 30), (52, 24), (60, 34), (46, 16), (50, 26), (54, 26), (57, 31), (54, 25), (52, 33),
    (54, 20), (52, 18), (50, 20), (72, 50), (50, 24), (56, 34), (52, 24), (50, 18), (54, 28),)
TRIM, RIB = (.13, .13, .14), (.27, .27, .29)


def spot(car, p, angle):
    L, W, H, _ = car["size"]
    far, high = bf.CAMERA[0]
    far += car_camera.stand_back(L, H)
    s = far / (p[..., 0] * cos(angle) + p[..., 1] * sin(angle) + far) / bf.STEP[0]
    return (p[..., 0] * sin(angle) - p[..., 1] * cos(angle)) * s, (high - p[..., 2]) * s - high / bf.STEP[0]


def picture(car, geo, angle, corner, right, down, w, h):
    """the panel from `corner` along `right` and `down`, w x h, as it looks in the picture of geo from `angle`"""
    px, at = bf.render(car, geo, angle, 0, bf.STEP[0])
    px = px.copy(); px[px[:, :, 4] != 1] = 0
    solid = px[:, :, 4] == 1
    near = ndimage.distance_transform_edt(~solid, return_distances=True, return_indices=True)
    u, v = np.meshgrid((np.arange(w) + .5) / w, (np.arange(h) + .5) / h)
    p = np.asarray(corner, float) + u[..., None] * np.asarray(right, float) + v[..., None] * np.asarray(down, float)
    x, y = spot(car, p, angle)
    x = np.clip(np.floor(x - at[0]).astype(int), 0, px.shape[1] - 1); y = np.clip(np.floor(y - at[1]).astype(int), 0, px.shape[0] - 1)
    gap = near[0][y, x]
    out = px[near[1][0][y, x], near[1][1][y, x]].copy()                        # (a rounded corner: a pixel or two are filled up)
    out[gap > 2.3] = 0
    return out


def turned(geo, pivot, degrees, axis):
    """about the y axis (1: the lids) or upright (2: doors)"""
    a = radians(degrees); c, s = cos(a), sin(a)
    R = np.array(((c, 0, s), (0, 1, 0), (-s, 0, c)) if axis == 1 else ((c, -s, 0), (s, c, 0), (0, 0, 1)), "f")
    p = np.array(pivot, "f")
    return dict(geo, sky=None, t=((geo["t"] - p) @ R.T + p).astype("f"), vn=(geo["vn"] @ R.T).astype("f")), R


def dark(geo, g, col=TRIM):
    n = len(g["t"])
    return dict(g, sky=None, col=np.tile(np.array(col, "f"), (n, 1)), kind=np.zeros(n, np.uint8), tag=np.zeros(n, np.uint8), tex=np.full(n, -1), atlas=np.zeros(n, bool))


def skin(g, axis, sign, thick):
    """only what lies within `thick` of its outermost surface, seen along an axis"""
    if not len(g["t"]): return g
    view = {(2, 1): [[1, 0, 0], [0, 1, 0], [0, 0, -1]], (0, 1): [[0, 1, 0], [0, 0, -1], [-1, 0, 0]], (0, -1): [[0, 1, 0], [0, 0, -1], [1, 0, 0]]}[axis, sign]
    view = np.array(view, "f"); st = .02
    q = g["t"] @ view.T
    low = np.floor(q[:, :, :2].min((0, 1)) / st) - 2
    w, h = (np.ceil(q[:, :, :2].max((0, 1)) / st) - low + 3).astype(int)
    z = bf.shoot(g["t"], view, st, low, int(w), int(h))[3]
    z = ndimage.minimum_filter(np.where(z > 1e8, 1e9, z), 3)
    m = q.mean(1); i = np.clip((m[:, :2] / st - low).astype(int), 0, (w - 1, h - 1))
    return cd.part(g, m[:, 2] < z[i[:, 1], i[:, 0]] + thick)


def profile(geo, W):
    """height of the car along its middle, every 2 cm, and whether that is glass"""
    view = np.array([[1, 0, 0], [0, 1, 0], [0, 0, -1]], "f"); st = .02
    half = geo["t"][:, :, 0].max() + .04
    w = int(2 * half / st); low = np.array((-half / st, -.16 / st))
    idx, _, _, z = bf.shoot(geo["t"], view, st, low, w, 16)
    glass = np.where(idx >= 0, geo["kind"][np.maximum(idx, 0)] == 2, False).mean(0) > .5
    top = np.median(np.where(idx >= 0, -z, 0), 0)
    return (np.arange(w) + .5) * st - half, top, glass


def lid(geo, car, hinge, free, half, over):
    """a bonnet (free edge ahead) or a boot lid (behind): the sheet metal between x = hinge and x = free"""
    lo, hi = min(hinge, free), max(hinge, free)
    g, _ = cd.clip(geo, [((1, 0, 0), hi), ((-1, 0, 0), -lo), ((0, 1, 0), half), ((0, -1, 0), half), ((0, 0, -1), -over)])
    g = cd.part(g, (g["kind"] != 2))
    return skin(g, 2, 1, .07)


def bake(num, geo, car):
    L, W, H, _ = car["size"]
    out = {}
    xs, top, glass = profile(geo, W)
    door_x, rear_x, roof_x, waist, door_top, sill = cd.DOORS[num]
    at = lambda x: float(np.interp(x, xs, top))
    tail, nose = float(geo["t"][:, :, 0].min()), float(geo["t"][:, :, 0].max())
    # the windscreen's foot: the foremost glass on the car's middle line ahead of the seats
    front = xs[glass & (xs > rear_x) & (top > waist - .25)]
    shield = float(front.max()) if len(front) else None
    back = xs[glass & (xs < rear_x) & (top > waist - .25)]
    pane = float(back.min()) if len(back) else None
    lids = []
    solid = xs[top > .45]
    if shield is not None:
        f = float(solid.max()) - .10
        if f - shield > .55 and at(shield) < .72 * H + .1 and at(shield + .12) - at(f) < .6: lids.append(("bonnet", shield + .05, f))
    if pane is not None:
        b = float(solid.min()) + .05
        if 1.5 > pane - b > .34 and at(pane - .1) < .8 * H and at(pane - .1) - at(b + .03) < .5: lids.append(("boot", pane - .05, b))
    for name, hinge, free in lids:
        half = .40 * W
        sg = 1 if free > hinge else -1
        zh, zf = at(hinge + .04 * sg), at(free - .04 * sg)
        g = lid(geo, car, hinge, free, half, min(zh, zf) - .18)
        if len(g["t"]) < 8: continue
        o, R = turned(g, (hinge, 0, zh), -LID * sg, 1)
        p = lambda x, y, z: R @ np.array((x - hinge, y, z - zh)) + np.array((hinge, 0, zh))
        # from behind the car one sees a bonnet's painted side and a boot lid's other one. Columns: left to right from there; rows: from the free edge to the hinge
        a, r, d = p(free, half, zf), np.array((0, -2 * half, 0)), p(hinge, half, zh) - p(free, half, zf)
        mirror = lambda px: px[:, ::-1]
        under = dark(geo, g)
        ribs = [cd.plain(geo, cd.box(*sorted((hinge + sg * .08, free - sg * .08)), y - .035, y + .035, 0, .02), RIB) for y in (-half * .6, 0, half * .6)]
        ribs += [cd.plain(geo, cd.box(*sorted((x - .03, x + .03)), -half * .8, half * .8, 0, .02), RIB) for x in (hinge + (free - hinge) * .22, hinge + (free - hinge) * .8)]
        for k in ribs: k["t"][:, :, 2] += zh + (zf - zh) * (k["t"][:, :, 0] - hinge) / (free - hinge) - .075
        # a rim of paint all round the other side
        m = g["t"].mean(1); rim = (np.abs(m[:, 1]) > half - .05) | (np.abs(m[:, 0] - free) < .05)
        low = cd.join(cd.part(under, ~rim), cd.part(g, rim), *ribs)
        low, _ = turned(low, (hinge, 0, zh), -LID * sg, 1)
        behind = (o, low) if name == "bonnet" else (low, o)
        pics = [picture(car, behind[0], 0, a, r, d, 32, 16), mirror(picture(car, behind[1], -pi, p(free, -half, zf), -r, d, 32, 16))]
        if name == "boot": pics.reverse()
        out[name + "_at"] = np.array((hinge, zh, free, zf, half), "f"); out[name + "_out"], out[name + "_in"] = pics
    # the door: as car_doors.py cuts it
    s = np.hypot(door_x - roof_x, door_top - waist)
    planes = [((1, 0, 0), door_x), ((-1, 0, 0), -rear_x), ((0, 0, 1), door_top), ((0, 0, -1), -sill), ((0, -1, 0), -.16 * W),
              (((door_top - waist) / s, 0, (door_x - roof_x) / s), ((door_top - waist) * door_x + (door_x - roof_x) * waist) / s)]
    inside, _ = cd.clip(geo, planes)
    rubber = inside["tag"] == geo.get("rubber", 4)
    door = cd.part(inside, cd.shell(inside, W) & ~(rubber & (inside["t"][:, :, 2].mean(1) < .75)))
    y = float(np.median(door["t"][:, :, 1].max(1)))
    low = door["t"].mean(1)
    trim = dark(geo, cd.part(door, (door["kind"] != 2) & (low[:, 2] < waist)))
    trim["t"] = trim["t"] + np.array((0, -.05, 0), "f")
    arm = cd.plain(geo, cd.box(rear_x + .12, door_x - .3, y - .17, y - .07, waist - .26, waist - .17), (.34, .31, .28))
    pocket = cd.plain(geo, cd.box(rear_x + .15, door_x - .2, y - .12, y - .07, sill + .1, sill + .18), RIB)
    full = cd.join(door, trim, arm, pocket)
    down, along = np.array((0, 0, sill - door_top)), np.array((rear_x - door_x, 0, 0))
    for name, angle in (("out", -pi / 2 - radians(90 - DOOR) * 0), ("in", pi / 2)):        # its painted side faces left
        # seen from the left: heading -90 degrees shows y > 0; columns from the hinge to the rear edge
        out["door_" + name] = picture(car, full if name == "in" else door, angle, (door_x, y, door_top), along, down, 32, 32)
    out["door_waist"] = np.float32((door_top - waist) / (door_top - sill))
    out["door_at"] = np.array((door_x, rear_x, door_top, sill, y), "f")
    # the bumpers: a band below the lamps of either end
    for name, end, sg, angle in (("rear", tail, -1, 0), ("front", nose, 1, -pi)):
        wrap = .42
        high, foot = (v / 100 for v in (FRONT if sg > 0 else REAR)[num - 1])
        g, _ = cd.clip(geo, [((sg, 0, 0), sg * end + .01), ((-sg, 0, 0), -sg * end + wrap), ((0, 0, 1), high), ((0, 0, -1), -foot)])
        g = cd.part(g, g["tag"] != geo.get("rubber", 4))
        face = skin(g, 0, sg, .4)
        half = min(W / 2, float(np.abs(g["t"][:, :, 1]).max()) if len(g["t"]) else W / 2)
        x = end - sg * .06
        out[name + "_out"] = picture(car, face, angle, (x, half * -sg, high), (0, 2 * half * sg, 0), (0, 0, foot - high), 64, 8)
        out[name + "_side"] = picture(car, g, -pi / 2, (x, half, high), (-sg * (wrap - .06), 0, 0), (0, 0, foot - high), 16, 8)
        out[name + "_at"] = np.array((x, wrap - .06, high, foot, half), "f")
    return out


if __name__ == "__main__":
    where = Path(os.environ.get("PARTS_OUT", "art/parts"))
    where.mkdir(exist_ok=True, parents=True)
    for num, geo, car in cd.models(list(map(int, sys.argv[2:])) or sorted(cd.DOORS)):
        out = bake(num, geo, car)
        np.savez_compressed(where / ("%02d.npz" % num), **out)
        print(num, sorted({k.split("_")[0] for k in out}), flush=True)
