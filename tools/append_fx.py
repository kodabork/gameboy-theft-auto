# Renders the street props and appends them to the existing sprite set using the current
# palette (no full re-render). Usage: append_props.py src/assets.c src/assets.h build/assets.bin
import sys, os, re, numpy as np
sys.path.insert(0, os.path.dirname(__file__))
from sprites_sdf import render
from cars3 import Car3

cfile, hfile, bfile = sys.argv[1:4]
csrc = open(cfile).read()
hsrc = open(hfile).read()
if 'CAR_WRECK' in hsrc:
    print('fx already appended'); sys.exit(0)
table = [tuple(int(v) for v in r) for r in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+)\}', csrc.split('spr_frames')[1].split('};')[0])]
pal15 = [int(v) for v in re.search(r'spr_palette\[\d+\] = \{\s*(.*?)\};', csrc, re.S).group(1).replace('\n', '').split(',') if v.strip()]
pal = np.array([((c & 31) / 31.0, ((c >> 5) & 31) / 31.0, ((c >> 10) & 31) / 31.0) for c in pal15], np.float32)
NCOL = len(pal)
def tolab(c): return np.sqrt(np.clip(c, 0, 1)) * np.array((1.0, 1.25, 0.8), np.float32)
pal_lab = tolab(pal)
blob = bytearray(open(bfile, 'rb').read())

def add(model, yaw, elev, s, w, up, dn, ss=2, post=None):
    rgb, a, sh = render(model, yaw, np.radians(elev), s / ss, w * ss, up * ss, dn * ss, True)
    if post is not None: rgb = post(rgb)
    H0, W0 = a.shape
    a4 = a.reshape(H0 // ss, ss, W0 // ss, ss).astype(np.float32)
    csum = (rgb.reshape(H0 // ss, ss, W0 // ss, ss, 3) * a4[..., None]).sum((1, 3))
    rgb = csum / np.maximum(a4.sum((1, 3)), 1)[..., None]
    sh = sh.reshape(H0 // ss, ss, W0 // ss, ss).mean((1, 3)) >= 0.5
    a = a4.mean((1, 3)) >= 0.5; sh &= ~a
    H, W = a.shape
    yy, xx = np.mgrid[0:H, 0:W]
    smask = sh & (((xx + yy) & 1) == 0)
    ys, xs = np.nonzero(a | smask)
    y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    lab = np.zeros((y1 - y0, x1 - x0), np.uint8)
    m = a[y0:y1, x0:x1]
    L_ = tolab(rgb[y0:y1, x0:x1][m])
    for k in range(0, len(L_), 20000):
        sub = L_[k:k + 20000]
        idx = ((sub[:, None, :] - pal_lab[None, :NCOL - 1]) ** 2).sum(-1).argmin(1) + 1
        mm = np.flatnonzero(m.reshape(-1))[k:k + 20000]
        lab.reshape(-1)[mm] = idx
    lab[smask[y0:y1, x0:x1]] = NCOL
    h, ww = lab.shape
    off = len(blob); blob.extend(lab.T.tobytes())
    while len(blob) % 4: blob.append(0)
    table.append((ww, h, int(x0 - w // 2), int(y0 - up), int(round(s * 16 * 256)), off))


def add_image(col, mask, ox, oy, upx):
    """col HxWx3 float, mask HxW bool; ox,oy: offset of the top-left from the anchor (pixels)"""
    H, W = mask.shape
    lab = np.zeros((H, W), np.uint8)
    L_ = tolab(col[mask])
    if len(L_):
        idx = ((L_[:, None, :] - pal_lab[None, :NCOL - 1]) ** 2).sum(-1).argmin(1) + 1
        lab[mask] = idx
    off = len(blob); blob.extend(lab.T.tobytes())
    while len(blob) % 4: blob.append(0)
    table.append((W, H, int(ox), int(oy), int(upx), off))

defs = []
def begin(name): defs.append((name, len(table)))
ELEV = [(16, 0.040, 136, 62, 24), (11, 0.050, 112, 46, 20), (7, 0.065, 86, 30, 14), (4, 0.090, 62, 18, 10)]
begin('CAR_WRECK')                        # burnt-out shell, same layout as the car sets
wreck = Car3('fullsize', (0.055, 0.048, 0.042), sport_wheels=False)
_rw = np.random.default_rng(9)
def burnt(rgb):
    # charred: no lit lamps or bright glass, sooty grey-black with rust-brown blotches
    H, W, _ = rgb.shape
    lum = rgb.mean(-1, keepdims=True)
    g = np.minimum(lum, 0.30) * 0.75
    n = _rw.random((H // 6 + 2, W // 6 + 2))
    yy, xx = np.mgrid[0:H, 0:W]
    nn = n[yy // 6, xx // 6][..., None]
    rust = np.array((0.30, 0.15, 0.07), np.float32)
    ash = np.array((0.32, 0.31, 0.29), np.float32)
    out = g * np.array((1.0, 0.97, 0.93), np.float32)
    out = np.where(nn > 0.70, out * 0.4 + rust * (0.5 + lum), out)
    out = np.where(nn < 0.10, out * 0.5 + ash * 0.6, out)
    return out.astype(np.float32)
FLEET_DIR = os.path.join(os.path.dirname(__file__), '..', 'art', 'fleet')
if os.environ.get('FLEET', '1') != '0' and os.path.exists(os.path.join(FLEET_DIR, 'fleet.json')):
    import fleet                          # the owner's fleet: burn the family sedan's frames
    sl = [x for x in fleet.load(FLEET_DIR)['slots'] if x['slot'] == 'CAR_SEDAN_SILVER'][0]
    for rgb, m, sm, ox, oy, upx in fleet.frames(FLEET_DIR, sl):
        rgb = burnt(rgb)
        lab = np.zeros(m.shape, np.uint8)
        L_ = tolab(rgb[m])
        for k in range(0, len(L_), 20000):
            idx = ((L_[k:k + 20000, None, :] - pal_lab[None, :NCOL - 1]) ** 2).sum(-1).argmin(1) + 1
            lab.reshape(-1)[np.flatnonzero(m.reshape(-1))[k:k + 20000]] = idx
        lab[sm] = NCOL
        off = len(blob); blob.extend(lab.T.tobytes())
        while len(blob) % 4: blob.append(0)
        table.append((m.shape[1], m.shape[0], ox, oy, upx, off))
else:
    for (e, s_, w, up, dn), na in zip(ELEV, (64, 64, 32, 32)):
        for i in range(na // 2 + 1): add(wreck, i * 2 * np.pi / na, e, s_, w, up, dn, post=burnt)
print('wreck done', flush=True)

rng = np.random.default_rng(5)
def noise2(h, w, sc):
    g = rng.random((h // sc + 2, w // sc + 2))
    yy, xx = np.mgrid[0:h, 0:w] / sc
    y0 = yy.astype(int); x0 = xx.astype(int); fy = yy - y0; fx = xx - x0
    a = g[y0, x0] * (1 - fx) + g[y0, x0 + 1] * fx; b = g[y0 + 1, x0] * (1 - fx) + g[y0 + 1, x0 + 1] * fx
    return a * (1 - fy) + b * fy
BAY = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) + 0.5) / 16

begin('FX_SMOKE')                         # 4 frames: puff growing and thinning
for k in range(4):
    S = 20 + k * 6
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    r = np.hypot(xx - S / 2 + 0.5, (yy - S / 2 + 0.5) * 1.1) / (S / 2)
    n = noise2(S, S, 4)
    dens = np.clip((1 - r) * 1.6 + (n - 0.5) * 0.9, 0, 1) * (1.0 - k * 0.17)
    mask = dens > BAY[(yy.astype(int) & 3), (xx.astype(int) & 3)] * 0.9 + 0.08
    v = 0.25 + 0.35 * n + 0.15 * (1 - yy / S)
    col = np.stack([v, v, v * 1.04], -1).astype(np.float32)
    add_image(col, mask, -S // 2, -S, int(0.03 * 16 * 256))
# v2.11 flame ramp: exact palette colours (a plain nearest match turned the white-hot base into skin-tone peach)
RAMP = np.array([(156, 41, 41), (206, 33, 41), (247, 41, 33), (255, 107, 58), (255, 214, 58), (247, 247, 247)], np.float32) / 255
RAMP = np.array([pal[((tolab(c) - pal_lab[:NCOL - 1]) ** 2).sum(-1).argmin()] for c in RAMP], np.float32)
def flame(heat, yy, xx):
    """heat 0..1 -> ramp colour, ordered dither between neighbouring steps"""
    v = np.clip(heat, 0, 1) * (len(RAMP) - 1) + (BAY[(yy.astype(int) & 3), (xx.astype(int) & 3)] - 0.5) * 0.9
    return RAMP[np.clip(np.round(v).astype(int), 0, len(RAMP) - 1)]
begin('FX_FIRE')                          # 4 flicker frames
for k in range(4):
    W_, H_ = 24, 36
    yy, xx = np.mgrid[0:H_, 0:W_].astype(np.float32)
    n = noise2(H_, W_, 3)
    t = yy / H_                                   # 0 top .. 1 bottom
    half = (0.15 + 0.85 * t ** 0.6) * W_ / 2 * (0.75 + 0.35 * n)
    shape = np.abs(xx - W_ / 2 + 0.5) < half
    shape &= (n * 0.5 + t) > 0.35 + 0.05 * k
    heat = np.clip(t * 1.15 + (1 - np.abs(xx - W_ / 2) / (W_ / 2)) * 0.55 - 0.32 + (n - 0.5) * 0.3, 0, 1)
    col = flame(heat * 0.88, yy, xx)               # white only in the hottest core
    rng.random(7)
    add_image(col, shape, -W_ // 2, -H_, int(0.05 * 16 * 256))   # 1.2 x 1.8 m (was 0.8 x 1.05 m)
begin('FX_EXPL')                          # 6 frames: flash, fireball, rolling smoke
for k in range(6):
    S = 24 + k * 10
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    r = np.hypot(xx - S / 2 + 0.5, yy - S / 2 + 0.5) / (S / 2)
    n = noise2(S, S, 4 + k)
    edge = 1 - r + (n - 0.5) * 0.5
    mask = edge > 0.02 + (0.25 * BAY[(yy.astype(int) & 3), (xx.astype(int) & 3)] if k >= 4 else 0)
    hot = np.clip(edge * (2.2 - k * 0.38), 0, 1)
    fire = flame(0.25 + 0.75 * hot, yy, xx)
    smoke = np.stack([0.18 + 0.2 * n] * 3, -1)
    mixw = np.clip((k - 1.5) / 3.5 + (1 - hot) * 0.6, 0, 1) if k > 1 else np.zeros_like(hot)
    smoky = mixw + (BAY[(yy.astype(int) & 3), (xx.astype(int) & 3)] - 0.5) * 0.5 > 0.5    # fire or smoke per pixel, no muddy blend
    col = np.where(smoky[..., None], smoke, fire).astype(np.float32)
    add_image(col, mask, -S // 2, -S * 3 // 4, int(0.05 * 16 * 256))
def beam(c, W_=24, H_=120, RH=7, core=None, rimc=None, ringc=None):
    """a light column: steady checkerboard body (no noisy dither), solid rims, a glowing ring on the ground"""
    c = np.array(c, np.float32)
    H = H_ + RH // 2 + 1
    j, i = np.mgrid[0:H, 0:W_]
    xr = np.abs(i - W_ / 2 + 0.5) / (W_ / 2)
    t = j / H_                                           # 0 top .. 1 ground
    body = (j < H_) & (xr <= 1.0)
    chk = ((i + j) & 1) == 0
    sparse = ((i & 1) == 0) & ((j & 1) == 0)
    m = body & np.where(t > 0.45, chk, np.where(t > 0.15, sparse, sparse & (((i + j) >> 1) & 1 == 0)))
    rim = body & (xr > 0.80) & (t > 0.25) & (chk | (t > 0.6))
    m |= rim
    col = np.zeros((H, W_, 3), np.float32); col[:] = c * 0.85
    col[xr < 0.45] = np.minimum(c * 1.15 + 0.15, 1) if core is None else core   # bright core
    col[rim] = c * 0.65 if rimc is None else rimc
    # the ring where it meets the ground
    cy = H_ - 1
    ex = (i - W_ / 2 + 0.5) / (W_ / 2); ey = (j - cy) / (RH / 2)
    rr = np.sqrt(ex ** 2 + ey ** 2)
    ring = (rr <= 1.0) & (rr > 0.62)
    m |= ring
    col[ring] = np.minimum(c * 1.2 + 0.25, 1) if ringc is None else ringc
    col[ring & (j > cy)] = c * 0.9 if rimc is None else rimc                         # front of the ring a little darker
    return col, m, -W_ // 2, -cy - 1
begin('FX_BEAM')                          # v2.9 job and door markers: 0 yellow, 1 green (FX_MARKER's speckled beams stay unused)
G = np.array((66, 156, 74), np.float32) / 255           # the sprite palette's brightest green: paler greens map to grey
for c, kw in (((1.0, 0.82, 0.10), {}), (tuple(G * 0.92), dict(core=G, rimc=np.array((41, 82, 41), np.float32) / 255, ringc=G))):
    col, m, ox, oy = beam(c, **kw)
    add_image(col, m, ox, oy, int(0.035 * 16 * 256))
begin('FX_TSMOKE')                        # v2.18 tyre smoke: 4 frames, low wide light puffs that grow and thin
for k in range(4):
    W_ = 26 + k * 8; H_ = int(W_ * 0.62)
    yy, xx = np.mgrid[0:H_, 0:W_].astype(np.float32)
    r = np.hypot((xx - W_ / 2 + 0.5) / (W_ / 2), (yy - H_ * 0.55) / (H_ * 0.55))
    n = noise2(H_, W_, 4)
    dens = np.clip((1 - r) * 1.7 + (n - 0.5) * 0.8, 0, 1) * (1.0 - k * 0.2)
    mask = dens > BAY[(yy.astype(int) & 3), (xx.astype(int) & 3)] * 0.95 + 0.06
    v = 0.74 + 0.16 * n + 0.08 * (1 - yy / H_)
    col = np.stack([v, v * 0.99, v * 0.97], -1).astype(np.float32)
    add_image(col, mask, -W_ // 2, -H_, int(0.03 * 16 * 256))
print('rendered', len(table), flush=True)
open(bfile, 'wb').write(blob)
head, rest = csrc.split('const SprFrame spr_frames', 1)
tail = rest.split('};', 1)[1]
open(cfile, 'w').write(head + '\n'.join(['const SprFrame spr_frames[%d] = {' % len(table)] + ['  {%d,%d,%d,%d,%d,%d},' % t for t in table]) + '\n};' + tail)
extra = ''.join('#define %s %d\n' % d for d in defs)
hsrc = re.sub(r'#define SPR_NFRAMES \d+', '#define SPR_NFRAMES %d' % len(table), hsrc)
hsrc = hsrc.replace('#endif', extra + '#endif')
open(hfile, 'w').write(hsrc)
print('appended', [d[0] for d in defs])
