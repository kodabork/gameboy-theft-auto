"""Blood (v3.6): the pools under a body, splatter on the ground, flying drops and the burst at a hit.

Replaces pictures in the finished sprite set, in the existing palette (nothing else changes):
  BLOOD_POOL   3 heights of the eye x 4 sizes (a pool grows under a body)
  BLOOD_SPLAT  3 heights of the eye: splatter with a ragged middle, fingers and spots (was FX_SIREN and the old drop)
  BLOOD_DROP   one flying drop (was the unused FX_MARKER)
  BLOOD_BURST  3 steps of the burst at a hit (was the unused PROP_BENCH)
  FX_LETTER    a hidden letter: an airmail envelope (v3.11)
  muzzle flashes (v3.16.1), in the numbers of Marta's distant aiming pictures: she never holds a gun (game.c flash_at_gun)
  FX_GARAGE    the gate of green light to park in at a safehouse or workshop (v3.13)
Run by build.sh after street_props.py, on build/assets.bin; running it again gives the same pictures.
  python3 tools/blood.py build/base/assets.c build/base/assets.h build/assets.bin [preview.png]
"""
import os, re, sys
import numpy as np

SS = 6                                               # samples a pixel, each way
EYES = ((24, 0.030), (12, 0.036), (6, 0.050))        # degrees above the ground, metres a pixel (up to 10, 25 and 40 m away)
RAMP = [(82, 24, 24), (106, 24, 24), (131, 32, 32), (156, 41, 41), (172, 32, 32), (205, 32, 41), (222, 16, 24), (246, 41, 32)]


def grid(x0, x1, y0, y1, step):
    x = np.arange(x0 + step / 2, x1, step); y = np.arange(y0 + step / 2, y1, step)
    return np.meshgrid(x, y)


def capsule(x, y, a, r0, r1, w0, w1):
    """a finger along direction a from r0 to r1, w0 wide at its foot, w1 at its tip"""
    u, v = x * np.cos(a) + y * np.sin(a), -x * np.sin(a) + y * np.cos(a)
    t = np.clip((u - r0) / (r1 - r0), 0, 1)
    return np.hypot(u - (r0 + t * (r1 - r0)), v) < w0 + (w1 - w0) * t


def spot(x, y, a, r, size, stretch):
    u, v = x * np.cos(a) + y * np.sin(a) - r, -x * np.sin(a) + y * np.cos(a)
    return np.hypot(u / stretch, v) < size


def lobes(a, rng, amount):
    return 1 + amount * (0.5 * np.sin(2 * a + rng.uniform(0, 6)) + 0.6 * np.sin(3 * a + rng.uniform(0, 6)) + 0.35 * np.sin(5 * a + rng.uniform(0, 6)) + 0.2 * np.sin(9 * a + rng.uniform(0, 6)))


def splat(x, y, seed, core, reach, fingers, spots):
    rng = np.random.default_rng(seed)
    r, a = np.hypot(x, y), np.arctan2(y, x)
    m = r < core * lobes(a, rng, 0.28)
    for k in range(fingers):
        b = (k + rng.uniform(-0.35, 0.35)) * 2 * np.pi / fingers; tip = core + (reach - core) * rng.uniform(0.25, 0.75)
        m |= capsule(x, y, b, core * 0.6, tip, core * 0.24, 0.022) | spot(x, y, b, tip, rng.uniform(0.035, 0.065), 1.5)
    for k in range(spots):
        b = rng.uniform(0, 2 * np.pi); d = core + (reach - core) * rng.uniform(0.35, 1) ** 0.8
        m |= spot(x, y, b, d, rng.uniform(0.022, 0.055), rng.uniform(1.2, 2.4))
    return m


def pool(x, y, seed, size):
    """rounded lobes run together, a few spots beside them"""
    rng = np.random.default_rng(seed)
    m = np.hypot(x, y) < size * 0.72
    for k in range(9):
        a = (k + rng.uniform(-0.3, 0.3)) * 2 * np.pi / 9; d = size * rng.uniform(0.42, 0.66)
        m |= np.hypot(x - d * np.cos(a), y - d * np.sin(a)) < size * rng.uniform(0.27, 0.42)
    for k in range(10):
        m |= spot(x, y, rng.uniform(0, 2 * np.pi), size * rng.uniform(1.12, 1.5), size * rng.uniform(0.03, 0.10), 1.4)
    return m


def smooth(m, k):
    """share of the shape within k samples each way"""
    p = np.pad(m.astype(np.float64), k); c = np.cumsum(np.cumsum(np.pad(p, ((1, 0), (1, 0))), 0), 1); n = 2 * k + 1
    return (c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n]) / (n * n)


def picture(shape, x0, x1, y0, y1, s, squash=1.0, shine=(-0.3, 0.25), level=(1, 5), solid=0.42):
    """shape(x, y) in metres over a box, y up (away from the eye on the ground), seen squashed by sin(eye): indices
    into RAMP + 1, rows top first; and the picture's offset from its anchor (0, 0)"""
    w0, w1 = int(np.floor(x0 / s)), int(np.ceil(x1 / s)); h0, h1 = int(np.floor(y0 * squash / s)), int(np.ceil(y1 * squash / s))
    x, y = grid(w0 * s, w1 * s, h0 * s, h1 * s, s / SS)
    m = shape(x, y / squash)[::-1]
    h, w = h1 - h0, w1 - w0
    cover = m.reshape(h, SS, w, SS).mean((1, 3))
    inside = smooth(m, SS).reshape(h, SS, w, SS).mean((1, 3))           # 1 well inside, less at the edge
    light = smooth(m, 2 * SS)                                          # a rounded surface: lit where it falls off to the left and up
    gx = np.roll(light, 2 * SS, 1) - np.roll(light, -2 * SS, 1); gy = np.roll(light, 2 * SS, 0) - np.roll(light, -2 * SS, 0)
    lit = (gx * shine[0] * -1 + gy * shine[1] * -1).reshape(h, SS, w, SS).mean((1, 3))
    lo, hi = level
    v = lo + (hi - lo) * np.clip((inside - 0.45) / 0.55, 0, 1) + 5.0 * lit
    out = np.where(cover > solid, np.clip(np.round(v), 0, len(RAMP) - 1).astype(int) + 1, 0)
    rows, cols = np.flatnonzero(out.any(1)), np.flatnonzero(out.any(0))
    t, b, l, r = rows[0], rows[-1] + 1, cols[0], cols[-1] + 1
    return out[t:b, l:r], w0 + l, -h1 + t


def drop():
    a = np.array([[0, 0, 1, 1, 0], [0, 1, 6, 6, 1], [1, 6, 8, 7, 3], [3, 6, 7, 6, 3], [3, 4, 6, 4, 2], [0, 2, 3, 2, 0]])
    return a, -2, -3


def burst(step):
    """at the hit, facing the eye: a splash, then torn into clots and drops that fall"""
    s = 0.036
    def shape(x, y):
        rng = np.random.default_rng(23 + step); m = np.zeros(x.shape, bool)
        def clots(n, lo, hi, big, small, dx=0.0, dy=0.0, long=1.3):
            nonlocal m
            for k in range(n):
                b = rng.uniform(0, 2 * np.pi); d = lo + (hi - lo) * rng.uniform(0, 1) ** 1.2
                r = big + (small - big) * (d - lo) / (hi - lo) * rng.uniform(0.7, 1.1)
                u = (x - d * np.cos(b) - dx) * np.cos(b) + (y - d * np.sin(b) - dy) * np.sin(b); v = -(x - d * np.cos(b) - dx) * np.sin(b) + (y - d * np.sin(b) - dy) * np.cos(b)
                m = m | (np.hypot(u / rng.uniform(1.0, long), v) < r)
        if step == 0: clots(14, 0.0, 0.23, 0.135, 0.08); clots(18, 0.20, 0.55, 0.065, 0.025, long=2.6)
        if step == 1: clots(16, 0.05, 0.45, 0.11, 0.055, long=1.6); clots(34, 0.25, 0.88, 0.052, 0.024, 0, -0.05, long=2.2)
        if step == 2: clots(12, 0.15, 0.70, 0.067, 0.043, 0, -0.22, long=1.7); clots(35, 0.30, 1.12, 0.044, 0.024, 0, -0.22, long=1.8)
        return m
    return picture(shape, -1.45, 1.45, -1.45, 1.45, s, level=(1, 5), solid=0.36), s


def letter():
    """FX_LETTER (v3.11), one of Roman's unsent letters: an airmail envelope, in its own colours (r, g, b), None = clear"""
    W, G, R, B, D = (247, 247, 247), (206, 206, 214), (214, 33, 41), (41, 74, 156), (107, 107, 123)
    w, h = 22, 15
    a = [[W] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            if x in (0, w - 1) or y in (0, h - 1): a[y][x] = (R, R, W, B, B, W)[(x + y) % 6]
            elif y == h - 2: a[y][x] = G
    for x in range(15, 20):
        for y in range(2, 7): a[y][x] = D if x in (15, 19) or y in (2, 6) else R           # the stamp
    for y, n in ((8, 9), (10, 11)):
        for x in range(5, 5 + n): a[y][x] = D                                                # the address
    for x in range(2, 7): a[3][x] = G
    return a, -w // 2, -h


def garage():
    """FX_GARAGE (v3.13): a gate of light as wide as a parking bay, standing on a frame on the ground. Thick bars with a
    white core, open in the middle, so what is behind it stays in sight. 0 clear, 1 dark green, 2 green, 3 white"""
    W, H, D = 152, 84, 22                                # pixels: width, height, the bay's far edge above its near one
    a = np.zeros((H, W), int)
    def bar(x0, x1, y0, y1, c): a[H - y1:H - y0, x0:x1] = c
    for y in range(D):                                    # the frame on the ground: far edge and sides
        x = y * 11 // 20
        a[H - 1 - y, x:x + 9] = 2; a[H - 1 - y, W - x - 9:W - x] = 2
    x = D * 11 // 20
    a[H - D - 1:H - D + 2, x:W - x] = 2
    for x0, x1, y0, y1 in ((0, W, 0, 8), (0, W, H - 9, H), (0, 9, 0, H), (W - 9, W, 0, H)): bar(x0, x1, y0, y1, 1)
    for x0, x1, y0, y1 in ((1, W - 1, 1, 7), (1, W - 1, H - 8, H - 1), (1, 8, 1, H - 1), (W - 8, W - 1, 1, H - 1)): bar(x0, x1, y0, y1, 2)
    for x0, x1, y0, y1 in ((3, W - 3, 3, 5), (3, W - 3, H - 6, H - 3), (3, 6, 3, H - 3), (W - 6, W - 3, 3, H - 3)): bar(x0, x1, y0, y1, 3)
    return a, -W // 2, -H


FLASH = [(156, 156, 156), (197, 172, 106), (213, 189, 98), (246, 246, 246)]      # smoke, dull yellow, white: the owner found fire colours "way too orange"
def muzzle(big, side, late):
    """burning gas at the end of a barrel: seen along it a ragged star, from the side a tongue to the right of (0, 0)"""
    s, R = 0.024, (0.25 if big else 0.20) * (0.66 if late else 1)
    x, y = grid(-0.9, 0.9, -0.6, 0.6, s / SS); rng = np.random.default_rng(5 + 4 * big + 2 * side + late)
    def spike(a, r, w):                                       # from the middle out, to a point
        u, v = x * np.cos(a) + y * np.sin(a), -x * np.sin(a) + y * np.cos(a)
        return np.where(u > 0, u / r + np.abs(v) / w, 9)
    if side:
        L = R * 2.1; u = x / L
        f = np.where(x > 0, np.abs(y) / (R * 0.50 * np.sqrt(np.clip(u, 1e-6, 1)) * np.clip(1.15 - u, 0.02, 1)) * 0.6 + u * 0.55, 9)      # a tongue
        for a in (0.62, -0.62, 1.25, -1.25): f = np.minimum(f, spike(a, R * (1.0 if abs(a) < 1 else 0.72), R * 0.24))
    else:
        f = np.hypot(x, y) / (R * 0.55); n = 7 if big else 6; a0 = 0.35
        for k in range(n): f = np.minimum(f, spike(a0 + (k + rng.uniform(-0.18, 0.18)) * 2 * np.pi / n, R * rng.uniform(0.85, 1.25), R * 0.30))
    h, w = x.shape[0] // SS, x.shape[1] // SS
    f = f[::-1].reshape(h, SS, w, SS).mean((1, 3))
    a = np.select([f < 0.45, f < 0.74, f < 0.95, f < 1.08], [4, 3, 2, 1], 0) if not late else np.select([f < 0.30, f < 0.68, f < 0.95, f < 1.08], [4, 3, 2, 1], 0)
    rows, cols = np.flatnonzero(a.any(1)), np.flatnonzero(a.any(0)); t, b, l, r = rows[0], rows[-1] + 1, cols[0], cols[-1] + 1
    return a[t:b, l:r], l - w // 2, t - h // 2, s


def pictures():
    out = {}
    for e, (deg, s) in enumerate(EYES):
        sq = np.sin(np.radians(deg))
        for k, size in enumerate((0.31, 0.56, 0.84, 1.08)):
            out['BLOOD_POOL', e * 4 + k] = (*picture(lambda x, y: pool(x, y, 3 * k + 11, size), -2, 2, -2, 2, s, sq, level=(1, 3.4)), s)
        out['BLOOD_SPLAT', e] = (*picture(lambda x, y: splat(x, y, 5, 0.36, 1.12, 11, 27), -1.6, 1.6, -1.6, 1.6, s, sq, level=(1, 3.5)), s)
    out['BLOOD_DROP', 0] = (*drop(), 0.032)
    for k in range(3):
        (a, ox, oy), s = burst(k); out['BLOOD_BURST', k] = (a, ox, oy, s)
    return out


if __name__ == '__main__':
    cfile, hfile, bfile = sys.argv[1:4]
    times = [(f, os.stat(f)) for f in (cfile, hfile, bfile)]
    csrc, hsrc = open(cfile).read(), open(hfile).read()
    head, rest = csrc.split('spr_frames', 1); body, tail = rest.split('};', 1)
    table = [tuple(int(v) for v in r) for r in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+)\}', body)]
    pal = [int(v) for v in re.search(r'spr_palette\[\d+\] = \{\s*(.*?)\};', csrc, re.S).group(1).replace('\n', '').split(',') if v.strip()]
    rgb = np.array([[(c >> s & 31) * 255 // 31 for s in (0, 5, 10)] for c in pal])
    ramp = [0] + [1 + int(((rgb - np.array(c)) ** 2).sum(1).argmin()) for c in RAMP]
    number = lambda name: int(re.search(r'#define %s (\d+)' % name, hsrc).group(1))
    pools = number('BLOOD_POOL')
    at = {'BLOOD_POOL': pools, 'BLOOD_SPLAT': pools + 12, 'BLOOD_DROP': pools + 16, 'BLOOD_BURST': number('PROP_BENCH')}
    assert number('FX_SIREN') == pools + 13 and number('FX_MARKER') == pools + 16, 'the spare picture numbers have moved'
    blob = bytearray(open(bfile, 'rb').read())
    for (name, k), (a, ox, oy, s) in pictures().items():
        while len(blob) & 3: blob.append(0)
        h, w = a.shape; assert w < 256 and h < 256 and ox >= -128 and oy >= -128
        table[at[name] + k] = (w, h, ox, oy, int(round(s * 16 * 256)), len(blob))
        blob += np.array(ramp, np.uint8)[a].T.tobytes()
    a, ox, oy = letter(); at['FX_LETTER'] = pools + 17                      # the last spare number after FX_MARKER
    while len(blob) & 3: blob.append(0)
    table[at['FX_LETTER']] = (len(a[0]), len(a), ox, oy, int(round(0.034 * 16 * 256)), len(blob))
    blob += np.array([[1 + int(((rgb - np.array(c)) ** 2).sum(1).argmin()) for c in row] for row in a], np.uint8).T.tobytes()
    flash = [0] + [1 + int(((rgb - np.array(c)) ** 2).sum(1).argmin()) for c in FLASH]
    for k in range(8):
        a, ox, oy, s = muzzle(k >> 2, k >> 1 & 1, k & 1)
        while len(blob) & 3: blob.append(0)
        table[number('PED_MARTA') + number('PED_BLOCK') + number('PED_DIR_FRAMES') * k + 36] = (a.shape[1], a.shape[0], ox, oy, int(round(s * 16 * 256)), len(blob))
        blob += np.array(flash, np.uint8)[a].T.tobytes()
    a, ox, oy = garage(); at['FX_GARAGE'] = number('PROP_BENCH') + 3
    while len(blob) & 3: blob.append(0)
    table[at['FX_GARAGE']] = (a.shape[1], a.shape[0], ox, oy, int(round(0.035 * 16 * 256)), len(blob))
    green = [0] + [1 + int(((rgb - np.array(c)) ** 2).sum(1).argmin()) for c in ((41, 82, 41), (66, 156, 74), (247, 247, 247))]
    blob += np.array(green, np.uint8)[a].T.tobytes()
    open(bfile, 'wb').write(blob)
    lines = body.split('{', 1)[0]
    open(cfile, 'w').write(head + 'spr_frames' + lines + '{\n' + '\n'.join('  {%d,%d,%d,%d,%d,%d},' % t for t in table) + '\n};' + tail)
    for name, n in at.items():
        hsrc = re.sub(r'#define %s \d+\n' % name, '', hsrc) if name != 'BLOOD_POOL' else hsrc
        if name != 'BLOOD_POOL': hsrc = hsrc.replace('#define BLOOD_POOL %d\n' % pools, '#define BLOOD_POOL %d\n#define %s %d\n' % (pools, name, n))
    open(hfile, 'w').write(hsrc)
    for f, s in times: os.utime(f, ns=(s.st_atime_ns, s.st_mtime_ns))      # nothing else has to be made again (build.sh looks at build/blood.stamp)
