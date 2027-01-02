"""Every car as a small solid body with a picture for each side, for when it tips over (v3.22): src/tumble.inc turns it and draws it.
    python3 tools/car_hull.py <folder with the .glb files> [car numbers]      writes art/hull/NN.npz

Pictures of a car lying on its side or on its roof would not fit, so it is put together in the game. Metres from the car's middle: x ahead, y left, z up.
  at     8 x 5: x; z of the waist, half the width there; z of the roof (or bonnet), half the width there. From the tail to the nose
  wheels  x of the rear and the front ones
  sill   z of the floor;  ends: x of the tail and the nose;  high: the height of all
  side   32 x 128 (x from the tail, z from the top), top 32 x 128 (x from the tail, y from the left), front, rear 32 x 64 (y from the left of the
         picture, z from the top): rows x columns x (r, g, b, tag, solid, -) as bake_fleet.py's, all lit alike, as walls: the game shades them"""
import os
import sys
from math import pi
from pathlib import Path
import numpy as np
from scipy import ndimage
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake_fleet as bf
import car_doors as cd
import car_parts as cp

N = 8


def depth(geo, view, st=.02):
    """how near the surface is along a direction: view = right, down, away"""
    view = np.array(view, "f")
    q = geo["t"].reshape(-1, 3) @ view.T
    low = np.floor(q[:, :2].min(0) / st) - 2
    w, h = (np.ceil(q[:, :2].max(0) / st) - low + 3).astype(int)
    z = bf.shoot(geo["t"], view, st, low, int(w), int(h))[3]
    return np.where(z > 1e8, np.nan, z), low * st


def shape(top, side, lo, ls, tail, nose, high, W, H):
    st = .02
    X = lambda x, l: int(round((x - l[0]) / st))
    ys = -(np.arange(top.shape[0]) * st + lo[1]); zs = -(np.arange(side.shape[0]) * st + ls[1])
    sill = .22 if H < 1.9 else .34
    def cut(x):
        """waist and roof at x"""
        a = slice(max(X(x - .05, lo), 0), X(x + .05, lo) + 1); b = slice(max(X(x - .05, ls), 0), X(x + .05, ls) + 1)
        with np.errstate(all="ignore"):
            z = np.nanmedian(top[:, a], 1); y = np.nanmedian(side[:, b], 1)
        roof = np.nanmedian(z[np.abs(ys) < .25 * W])
        wide = np.abs(ys[(z > roof - .09) & np.isfinite(z)]); ry = float(np.percentile(wide, 97)) if len(wide) else .3 * W
        body = np.isfinite(y) & (zs > sill)
        hw = float(np.nanpercentile(y[body], 90)) if body.any() else .45 * W
        w = zs[body & (y > hw - .07)]; waist = float(w.max()) if len(w) else roof * .6
        return [x, min(waist, roof), min(hw, W / 2), roof, min(ry, hw)]
    # where its outline turns: the stations that follow it best
    xs = np.arange(tail + .06, nose - .05, .06)
    P = np.array([cut(x) for x in xs]); P = np.where(np.isfinite(P), P, np.nanmedian(P, 0))
    for k in range(1, 5): P[:, k] = ndimage.median_filter(P[:, k], 3, mode="nearest")
    whole = tail, nose                                                          # (the pictures go that far)
    for _ in range(2):                                                          # a step behind an ambulance, a winch: the body stands up behind it
        jump = P[2:13, 3] - P[:11, 3]
        if jump.max() > .5: i = int(jump.argmax()) + 2; tail = float(xs[i]) - .06; xs, P = xs[i:], P[i:]
        xs, P, tail, nose = -xs[::-1], P[::-1], -nose, -tail
    pick = [0, len(xs) - 1]
    weight = np.array((.7, .8, 1.3, .7))
    while len(pick) < N:
        pick.sort()
        fit = np.stack([np.interp(xs, xs[pick], P[pick, k]) for k in range(1, 5)], 1)
        e = (np.abs(fit - P[:, 1:]) * weight).sum(1); e[pick] = 0
        for i in pick: e[max(0, i - 2): i + 3] = 0
        pick.append(int(e.argmax()))
    at = P[sorted(pick)]; at[0, 0], at[-1, 0] = tail, nose
    for end, near in ((0, P[:5]), (-1, P[-5:])):                                 # the ends stand upright there: as tall and wide as a little further in
        at[end, 1:] = near[:, 1:].max(0) if H > 1.7 else np.percentile(near[:, 1:], 70, 0)
        at[end, 2] *= .95; at[end, 4] = min(at[end, 4] * .95, at[end, 2])
    out = {"at": at.astype("f"), "sill": np.float32(sill), "ends": np.array(whole, "f"), "high": np.float32(high), "wide": np.float32(W)}
    tail, nose = whole
    # the wheels: where they stand (the foremost and the hindmost thing that touches the ground)
    low = np.isfinite(side[zs < .07]).any(0); cols = np.nonzero(low)[0] * st + ls[0]
    lab, n = ndimage.label(ndimage.binary_closing(low, np.ones(5))); mids = []
    for k in range(1, n + 1):
        c = np.nonzero(lab == k)[0] * st + ls[0]
        if np.ptp(c) > .1 and tail + .25 < c.mean() < nose - .25: mids.append(float(c.mean()))
    out["wheels"] = np.array((min(mids), max(mids)) if len(mids) > 1 and max(mids) - min(mids) > .4 * (nose - tail) else (tail + .19 * (nose - tail), nose - .19 * (nose - tail)), "f")
    return out


def bake(num, geo, car):
    L, W, H, _ = car["size"]
    st = .02
    t = geo["t"]
    tail, nose, high = float(t[:, :, 0].min()), float(t[:, :, 0].max()), float(t[:, :, 2].max())
    top, lo = depth(geo, [[1, 0, 0], [0, -1, 0], [0, 0, -1]])                    # columns x, rows from the left
    side, ls = depth(geo, [[1, 0, 0], [0, 0, -1], [0, -1, 0]])                   # columns x, rows from the top; depth -y
    top, side = -top, -side
    raw = dict(top=top, side=side, lo=lo, ls=ls, tail=tail, nose=nose, high=high, W=W, H=H)
    if "HULL_RAW" in os.environ: np.savez_compressed(Path(os.environ["HULL_RAW"]) / ("%02d.npz" % num), **raw)
    out = shape(**raw)
    far, step = bf.CAMERA[0], bf.STEP[0]
    bf.CAMERA[0] = (400.0, 2.25); bf.STEP[0] = .025
    try:
        half = W / 2
        out["side"] = cp.picture(car, geo, -pi / 2, (nose, half, high), (tail - nose, 0, 0), (0, 0, -high), 128, 32)[:, ::-1]
        out["rear"] = cp.picture(car, geo, 0, (tail, half, high), (0, -W, 0), (0, 0, -high), 64, 32)
        out["front"] = cp.picture(car, geo, -pi, (nose, -half, high), (0, W, 0), (0, 0, -high), 64, 32)
        up, R = cp.turned(geo, (0, 0, 0), -90, 1)                                # its roof to the tail's side, the nose at the top
        p = lambda x, y: R @ np.array((x, y, high))
        pic = cp.picture(car, up, 0, p(nose, half), p(nose, -half) - p(nose, half), p(tail, half) - p(nose, half), 32, 128)
        out["top"] = pic[::-1].transpose(1, 0, 2)
    finally:
        bf.CAMERA[0], bf.STEP[0] = far, step
    return out


if __name__ == "__main__":
    where = Path(os.environ.get("HULL_OUT", "art/hull"))
    where.mkdir(exist_ok=True, parents=True)
    for num, geo, car in cd.models(list(map(int, sys.argv[2:])) or sorted(cd.DOORS)):
        out = bake(num, geo, car)
        np.savez_compressed(where / ("%02d.npz" % num), **out)
        print(num, np.round(out["at"], 2).tolist(), flush=True)
