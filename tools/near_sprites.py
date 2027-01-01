"""Finer pictures for the sprites that get stretched close to the camera (v2.39): street trees, lamps, traffic
lights, fire, explosions and the player. Same models, views, light and palette as the normal ones; tools/sprite_lods.py
links them and the renderer picks them. A picture can be at most 255 rows high, which sets the scale of the tall ones.
   python3 tools/near_sprites.py build/base        writes near_props.npz, near_player.npz and near_people.npz there
   python3 tools/near_sprites.py build/base run build/assets.bin    puts the player's run (mh_run.py) into the normal set
"""
import os
import re
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
out = sys.argv[1]
src = open(out + "/assets.c").read()
pal15 = [int(v) for v in re.findall(r"\d+", re.search(r"spr_palette\[\d+\] = \{(.*?)\};", src, re.S)[1])]
pal = np.array([((c & 31) / 31, (c >> 5 & 31) / 31, (c >> 10 & 31) / 31) for c in pal15], np.float32)
NCOL = len(pal)
BASE = 103


def sqrt_lab(c):                      # append_props.py, append_fx.py
    return np.sqrt(np.clip(c, 0, 1)) * np.array((1.0, 1.25, 0.8), np.float32)


def cie_lab(c):                       # make_assets.py
    c = np.clip(c, 0, 1)
    l = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    m = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]], np.float32)
    xyz = l @ m.T / np.array((0.9505, 1.0, 1.089), np.float32)
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


def match(rgb, solid, shadow, to):
    s = np.pad(shadow, 1).astype(int)           # the renders' checkerboard shadows come out solid, as in make_pack.py
    shadow = shadow | (s[:-2, 1:-1] + s[2:, 1:-1] + s[1:-1, :-2] + s[1:-1, 2:] >= 3)
    P, q = to(pal[: NCOL - 1]), to(rgb[solid])
    idx = np.zeros(len(q), int)
    for k in range(0, len(q), 20000):
        idx[k : k + 20000] = ((q[k : k + 20000, None] - P[None]) ** 2).sum(-1).argmin(1)
    a = np.zeros(solid.shape, np.uint8)
    a[shadow & ~solid] = BASE + NCOL
    a[solid] = BASE + 1 + idx
    return a


def resample(f, metres):
    """area-weighted, on a grid through the anchor; the shadow (a checkerboard in the renders) comes out solid"""
    rgb, mask, smask, ox, oy, upx = f
    r = metres * 4096 / upx

    def weights(o, n):
        lo, hi = int(np.floor(o / r)), int(np.ceil((o + n) / r))
        a = np.arange(lo, hi)[:, None] * r
        s = (o + np.arange(n))[None]
        return lo, np.clip(np.minimum(a + r, s + 1) - np.maximum(a, s), 0, 1).astype(np.float32)

    y0, Y = weights(oy, mask.shape[0])
    x0, X = weights(ox, mask.shape[1])
    m = mask.astype(np.float32)
    cov = Y @ m @ X.T
    col = np.stack([Y @ (rgb[..., c] * m) @ X.T for c in range(3)], -1) / np.maximum(cov, 1e-6)[..., None]
    solid = cov >= 0.5 * r * r
    dark = (2 * (Y @ smask.astype(np.float32) @ X.T) + cov >= 0.5 * r * r) & ~solid
    ys, xs = np.nonzero(solid | dark)
    y, x = slice(ys.min(), ys.max() + 1), slice(xs.min(), xs.max() + 1)
    return col[y, x], solid[y, x], dark[y, x], x0 + int(xs.min()), y0 + int(ys.min()), int(round(metres * 4096))


def crisp(rgb, solid, k):             # make_assets.py sharpen
    l = rgb.mean(-1) * solid
    P, Q = np.pad(l, 1), np.pad(solid.astype(np.float32), 1)
    h, w = solid.shape
    W = ((1, 2, 1), (2, 4, 2), (1, 2, 1))
    s = sum(W[i][j] * P[i : i + h, j : j + w] for i in range(3) for j in range(3))
    n = sum(W[i][j] * Q[i : i + h, j : j + w] for i in range(3) for j in range(3))
    return np.clip(rgb * np.clip((l + k * (l - s / np.maximum(n, 1))) / np.maximum(l, 0.02), 0.55, 1.6)[..., None], 0, 1)


def props():
    from frame_render import render_frame
    from props import StreetTree
    from sprites_sdf import Lamp, sd_capsule
    import street_props

    got = {}

    def put(name, img, ox, oy, upx):
        assert max(img.shape) <= 255 and ox >= -128, (name, img.shape, ox)
        got[name], got[name + "_at"] = img, np.array((ox, oy, upx))

    class NearLamp(Lamp):
        def parts(self, p):                   # the pole as thin as the normal picture's (2 of its pixels): no jump in width
            rest, head = Lamp.parts(self, p)
            pole = sd_capsule(p, (0, 0, 0), (0, 0, 6.6), 0.07)
            thin = sd_capsule(p, (0, 0, 0), (0, 0, 6.6), 0.05)
            return np.where(rest == pole, thin, rest), head

    s = 0.0285
    for i in range(8):
        rgb, a, sh, ox, oy, upx = render_frame(NearLamp(), i * np.pi / 4, np.radians(9), s, 176, 255, 14, ss=2)
        put("LAMP_%d" % i, match(rgb, a, sh, cie_lab), ox, oy, upx)
    near = street_props.lookup(pal[: NCOL - 1] * 31)
    job = [j for j in street_props.JOBS if j[0] == "PROP_TLIGHT"][0]
    for i in range(8):
        _, _, (rgb, a, sh, ox, oy, upx) = street_props.shot((job[:5] + (0.0276,), i))
        q = (np.clip(rgb, 0, 0.999) * 64).astype(int)
        put("PROP_TLIGHT_%d" % i, np.where(a, near[q[..., 0], q[..., 1], q[..., 2]], np.where(sh, BASE + NCOL, 0)).astype(np.uint8), ox, oy, upx)
    # the street tree: rendered, then lit by tree_light.py like the normal one
    rgb, a, sh, ox, oy, upx = render_frame(StreetTree(), 0.0, np.radians(10), 0.0245, 170, 256, 20, ss=2)
    img = match(rgb, a, sh, sqrt_lab)
    raw = np.where(img, img - BASE, 0).astype(np.uint8)
    with tempfile.TemporaryDirectory() as d:
        h, w = raw.shape
        pick = re.search(r"const unsigned short spr_palette.*?\};", src, re.S)[0]
        row = "{%d,%d,%d,%d,%d,%d}," % (w, h, ox, oy, upx, 0)
        open(d + "/a.c", "w").write("const SprFrame spr_frames[2] = {\n" + row + "\n" + row.replace(",0}", ",%d}" % raw.size) + "\n};\n" + pick)
        open(d + "/a.h", "w").write("#define TREE 0\n#define PROP_STREETTREE 1\n")
        np.concatenate([raw.T.ravel()] * 2).tofile(d + "/a.bin")
        subprocess.run([sys.executable, "tools/tree_light.py", d + "/a.c", d + "/a.h", d + "/a.bin"], check=True, stdout=subprocess.DEVNULL)
        lit = np.fromfile(d + "/a.bin", np.uint8)[raw.size :].reshape(w, h).T
    put("PROP_STREETTREE_0", np.where(lit, lit + BASE, 0).astype(np.uint8), ox, oy, upx)

    # fire and explosions: append_fx.py's formulas and random numbers at twice the resolution
    rng = np.random.default_rng(5)

    def noise(h, w, sc, k=2):
        g = rng.random((h // sc + 2, w // sc + 2))
        yy, xx = (np.mgrid[0 : h * k, 0 : w * k] + 0.5) / k - 0.5
        yy, xx = np.maximum(yy, 0) / sc, np.maximum(xx, 0) / sc
        y0, x0 = yy.astype(int), xx.astype(int)
        fy, fx = yy - y0, xx - x0
        return (g[y0, x0] * (1 - fx) + g[y0, x0 + 1] * fx) * (1 - fy) + (g[y0 + 1, x0] * (1 - fx) + g[y0 + 1, x0 + 1] * fx) * fy

    bay = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) + 0.5) / 16
    ramp = np.array([(156, 41, 41), (206, 33, 41), (247, 41, 33), (255, 107, 58), (255, 214, 58), (247, 247, 247)]) / 255
    ramp = np.array([pal[((sqrt_lab(c) - sqrt_lab(pal[: NCOL - 1])) ** 2).sum(-1).argmin()] for c in ramp])

    def flame(heat, d):
        return ramp[np.clip(np.round(np.clip(heat, 0, 1) * 5 + (d - 0.5) * 0.9).astype(int), 0, 5)]

    def grid(h, w):
        j, i = np.mgrid[0 : h * 2, 0 : w * 2]
        return (j + 0.5) / 2 - 0.5, (i + 0.5) / 2 - 0.5, bay[j & 3, i & 3]

    for k in range(4):
        noise(20 + k * 6, 20 + k * 6, 4)              # the smoke's numbers come first
    for k in range(4):
        W, H = 24, 36
        yy, xx, d = grid(H, W)
        n = noise(H, W, 3)
        t = np.clip(yy / H, 0, 1)
        m = np.abs(xx - W / 2 + 0.5) < (0.15 + 0.85 * t**0.6) * W / 2 * (0.75 + 0.35 * n)
        m &= (n * 0.5 + t) > 0.35 + 0.05 * k
        heat = np.clip(t * 1.15 + (1 - np.abs(xx - W / 2) / (W / 2)) * 0.55 - 0.32 + (n - 0.5) * 0.3, 0, 1)
        put("FX_FIRE_%d" % k, match(flame(heat * 0.88, d), m, m & False, sqrt_lab), -W, -H * 2, 102)
        rng.random(7)
    for k in range(6):
        S = 24 + k * 10
        yy, xx, d = grid(S, S)
        r = np.hypot(xx - S / 2 + 0.5, yy - S / 2 + 0.5) / (S / 2)
        n = noise(S, S, 4 + k)
        edge = 1 - r + (n - 0.5) * 0.5
        m = edge > 0.02 + (0.25 * d if k >= 4 else 0)
        hot = np.clip(edge * (2.2 - k * 0.38), 0, 1)
        mix = np.clip((k - 1.5) / 3.5 + (1 - hot) * 0.6, 0, 1) if k > 1 else hot * 0
        smoky = mix + (d - 0.5) * 0.5 > 0.5
        col = np.where(smoky[..., None], (0.18 + 0.2 * n)[..., None].repeat(3, -1), flame(0.25 + 0.75 * hot, d))
        put("FX_EXPL_%d" % k, match(col, m, m & False, sqrt_lab), -S, -(S * 3 // 4) * 2, 102)
    np.savez_compressed(out + "/near_props.npz", **got)
    print("near props:", len(got) // 2, "pictures")


PEOPLE = (("PED_GREY", "grey"), ("PED_RED", "red"), ("PED_NAVY", "navy"), ("PED_SUIT", "suit"), ("PED_GREEN", "green"),
          ("PED_WHITE", "white"), ("PED_COP", "cop"), ("PED_BOHDAN", "bohdan"), ("PED_DEE", "dee"), ("PED_MARTA", "marta"),
          ("PED_WOMAN_A", "woman_a"), ("PED_WOMAN_B", "woman_b"))


def poses():
    """standing, walking, running and aiming, in frame order"""
    return ([dict(phase=f * 2 * np.pi / 4, mode="idle") for f in range(4)]
            + [dict(phase=f * 2 * np.pi / 16, mode=m) for m in ("walk", "run") for f in range(16)] + [dict(phase=0, mode="aim")])


def render(jobs):
    from frame_render import run_all
    return run_all(jobs, "build/cache", procs=min(4, os.cpu_count() or 1))


def player():
    """from make_assets.py's cached 0.016 m renders; also the two-handed weapon stances"""
    from mh_aim import YAW0, AimMH
    from mh_run import RunMH
    from mh_street import StreetMH

    el = np.radians(21)

    def H(outfit, phase, mode, **kw):
        return RunMH(outfit, phase) if mode == "run" else StreetMH(outfit, phase, mode=mode, **kw)

    first = int(re.search(r"#define PED_STANCE (\d+)", open(out + "/assets.h").read())[1])
    jobs = []
    for d in range(9):
        yaw = d * 2 * np.pi / 16
        aim = yaw or np.radians(YAW0)
        jobs += [(37 * d + i, H("player", k["phase"], mode=k["mode"]), yaw, 128) for i, k in enumerate(poses()[:-1])]
        jobs += [(37 * d + 36, AimMH("player", "pistol"), aim, 156), (first + 4 * d + 3, H("player", 0, mode="aim", weapon="rocket"), yaw, 156)]
        jobs += [(first + 4 * d + i, AimMH("player", w, d), aim, 156) for i, w in enumerate(("smg", "shotgun", "rifle"))]
    got = {}
    done = render([(m, (yaw, el, 0.016, w, 132, 24), dict(shadow=True, ss=2, outline=False)) for _, m, yaw, w in jobs])
    for (i, *_), f in zip(jobs, done):
        rgb, a, sh, ox, oy, upx = resample(f, PLAYER)
        got["PED_PLAYER_%d" % i] = match(crisp(rgb, a, 0.6), a, sh, cie_lab)
        got["PED_PLAYER_%d_at" % i] = np.array((ox, oy, upx))
    np.savez_compressed(out + "/near_player.npz", **got)
    print("near player:", len(got) // 2, "pictures")
    got = {}
    for i, f in legs():
        rgb, a, sh, ox, oy, upx = resample(f, PLAYER)
        got["PED_PLAYER_%d" % (i - number("PED_PLAYER"))] = match(crisp(rgb, a, 0.6), a, sh, cie_lab)
        got["PED_PLAYER_%d_at" % (i - number("PED_PLAYER"))] = np.array((ox, oy, upx))
    np.savez_compressed(out + "/near_legs.npz", **got)
    print("near legs:", len(got) // 2, "pictures")


def number(name):
    return int(re.search(r"#define %s (\d+)" % name, open(out + "/assets.h").read())[1])


def legs():
    """v3.17: him on the move with a gun up, in two halves (mh_legs.py)"""
    import mh_legs
    all = list(mh_legs.pictures()); at = [number(n) for n in ("PED_BOHDAN", "PED_DEE", "PED_BLOCK")]
    done = render([(m, (yaw, np.radians(21), 0.016, 156, 132, 24), dict(shadow=True, ss=2, outline=False)) for _, m, yaw in all])
    return [(mh_legs.number(n, *at), f) for (n, _, _), f in zip(all, done)]


def run():
    """v3.14: the player's 9 x 16 running pictures (v3.16.1: at three speeds), and the two of his old run that a punch shows (game.c), which take
    the numbers of Roman's and Dee's distant aiming pictures: those two never hold a gun. The colours, the numbers and
    every other picture stay as they are, so it can run again on a finished set. v3.16.1: also his aiming pictures (mh_aim.py)."""
    from mh_aim import YAW0, AimMH
    from mh_run import RunMH
    from mh_street import StreetMH

    cfile, bfile = out + "/assets.c", sys.argv[3]
    times = [(f, os.stat(f)) for f in (cfile, bfile)]
    head, rest = src.split("spr_frames", 1)
    body, tail = rest.split("};", 1)
    table = [tuple(map(int, r)) for r in re.findall(r"\{(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+)\}", body)]
    jobs = []
    for d in range(9):
        yaw = d * 2 * np.pi / 16
        for f in range(16):
            # the faster two take the numbers of Roman's and Dee's distant running pictures (scene.s draws the near ones instead)
            for fast, at in enumerate((number("PED_PLAYER"), number("PED_BOHDAN") + number("PED_BLOCK"), number("PED_DEE") + number("PED_BLOCK"))):
                jobs.append((at + 37 * d + 20 + f, RunMH("player", f * 2 * np.pi / 16, fast=fast, view=d), yaw, 0.032))
        for i, w in ((37 * d + 36, "pistol"), *((number("PED_STANCE") + 4 * d + i, w) for i, w in enumerate(("smg", "shotgun", "rifle")))):
            jobs.append((number("PED_PLAYER") + i, AimMH("player", w, d), yaw or np.radians(YAW0), 0.032))
        for k, who in enumerate(("PED_BOHDAN", "PED_DEE")):
            jobs.append((number(who) + number("PED_BLOCK") + 37 * d + 36, StreetMH("player", k * np.pi, mode="run"), yaw, PLAYER))
    done = render([(m, (yaw, np.radians(21), 0.016, 156 if isinstance(m, AimMH) else 128, 132, 24), dict(shadow=True, ss=2, outline=False)) for _, m, yaw, _ in jobs])
    blob = bytearray(open(bfile, "rb").read())
    for i, metres, f in [(j[0], j[3], f) for j, f in zip(jobs, done)] + [(i, 0.032, f) for i, f in legs()]:
        rgb, a, sh, ox, oy, upx = resample(f, metres)
        img = match(crisp(rgb, a, 0.7), a, sh, cie_lab)
        img[img > 0] -= BASE                          # assets.bin counts the colours from 1
        blob += bytes(-len(blob) % 4)
        table[i] = (img.shape[1], img.shape[0], ox, oy, upx, len(blob))
        blob += img.T.tobytes()
    open(bfile, "wb").write(blob)
    rows = "\n".join("  {%d,%d,%d,%d,%d,%d}," % t for t in table)
    open(cfile, "w").write(head + "spr_frames" + body.split("{", 1)[0] + "{\n" + rows + "\n};" + tail)
    for f, s in times:
        os.utime(f, ns=(s.st_atime_ns, s.st_mtime_ns))    # build.sh goes by build/run.stamp
    print("player's run and aim:", len(jobs), "pictures, and on the move with a gun")


def people():
    """everybody else, rendered at PLAYER metres a pixel (v2.40; 4,000 renders the first time, about 20 minutes)"""
    import mh_street

    got = {}
    for name, outfit in PEOPLE:
        jobs = [(mh_street.StreetMH(outfit, k["phase"], mode=k["mode"]),
                 (d * 2 * np.pi / 16, np.radians(15), PLAYER, 106, 100, 21), dict(shadow=True, ss=2, outline=False))
                for d in range(9) for k in poses()]
        for i, (rgb, a, sh, ox, oy, upx) in enumerate(render(jobs)):
            got["%s_%d" % (name, i)] = match(crisp(rgb, a, 0.7), a, sh, cie_lab)
            got["%s_%d_at" % (name, i)] = np.array((ox, oy, upx))
        print(name, flush=True)
    np.savez_compressed(out + "/near_people.npz", **got)
    print("near people:", len(got) // 2, "pictures")


PLAYER = float(os.environ.get("PLAYER_NEAR", "0.022"))
if __name__ == "__main__":
    if sys.argv[2:3] == ["run"]:
        run()
        sys.exit()
    props()
    player()
    people()
