# Realistic original facades: each building front is modelled as a relief (height field + materials) at
# 64 samples per metre, lit like a sunny street (sun, sky, bounce, ambient occlusion, cast shadows),
# weathered (brick grain, grime streaks, dirt near the pavement), then averaged down to game texels.
import sys, numpy as np
from PIL import Image

RES = 64                      # samples per metre while modelling
TEX = 10                      # game texels per metre (preview)
rng = np.random.default_rng(7)

def C(*c): return np.array(c, np.float32) / 255

def noise(h, w, scale, seed):
    r = np.random.default_rng(seed)
    gh, gw = h // scale + 2, w // scale + 2
    g = r.random((gh, gw)).astype(np.float32)
    y = np.linspace(0, gh - 2, h, endpoint=False); x = np.linspace(0, gw - 2, w, endpoint=False)
    y0 = y.astype(int); x0 = x.astype(int); fy = (y - y0)[:, None]; fx = (x - x0)[None]
    fy = fy * fy * (3 - 2 * fy); fx = fx * fx * (3 - 2 * fx)
    a = g[y0][:, x0]; b = g[y0][:, x0 + 1]; c = g[y0 + 1][:, x0]; d = g[y0 + 1][:, x0 + 1]
    return a * (1 - fx) * (1 - fy) + b * fx * (1 - fy) + c * (1 - fx) * fy + d * fx * fy
def fbm(h, w, seed, scales=(64, 24, 8, 3)):
    o = np.zeros((h, w), np.float32); amp = 1; tot = 0
    for i, s in enumerate(scales):
        o += noise(h, w, s, seed + i) * amp; tot += amp; amp *= 0.55
    return o / tot

class Facade:
    def __init__(self, wm, hm):
        self.h, self.w = int(hm * RES), int(wm * RES)
        self.z = np.zeros((self.h, self.w), np.float32)          # relief in metres (+ = toward the street)
        self.alb = np.zeros((self.h, self.w, 3), np.float32)
        self.spec = np.zeros((self.h, self.w), np.float32)        # 0 matte .. 1 glass
        self.glass = np.zeros((self.h, self.w), bool)
    def box(self, x0, y0, x1, y1):                                 # metres, y from the top
        return (slice(int(y0 * RES), int(y1 * RES)), slice(int(x0 * RES), int(x1 * RES)))
    def fill(self, x0, y0, x1, y1, alb=None, z=None, spec=None, glass=None):
        s = self.box(x0, y0, x1, y1)
        if alb is not None: self.alb[s] = alb
        if z is not None: self.z[s] = z
        if spec is not None: self.spec[s] = spec
        if glass is not None: self.glass[s] = glass

    # ---------------------------------------------------------------- materials
    def brick(self, x0, y0, x1, y1, base, seed=1):
        s = self.box(x0, y0, x1, y1)
        H, W = self.z[s].shape
        yy, xx = np.mgrid[0:H, 0:W]
        bh, bw = int(0.075 * RES), int(0.23 * RES)                 # course height, brick length (with mortar)
        row = yy // bh
        xo = xx + (row % 2) * (bw // 2)
        mort = ((yy % bh) < 1) | ((xo % bw) < 1)
        bid = row * 997 + xo // bw
        r = np.random.default_rng(seed)
        tint = r.normal(0, 0.06, bid.max() + 1).astype(np.float32)[bid]
        col = np.clip(base[None, None] * (1 + tint[..., None]) * np.array((1, 0.97, 0.95)), 0, 1)
        col[mort] = C(170, 160, 148)
        self.alb[s] = col
        self.z[s] = np.where(mort, -0.006, 0.0)
    def stucco(self, x0, y0, x1, y1, base, seed=2):
        s = self.box(x0, y0, x1, y1)
        H, W = self.z[s].shape
        n = fbm(H, W, seed, (40, 12, 4))
        self.alb[s] = base[None, None] * (0.94 + 0.10 * n[..., None])
        self.z[s] = n * 0.003
    def window(self, x0, y0, x1, y1, frame=C(232, 228, 218), depth=0.14, curtain=None, lit=0.0, seed=3, bars=2):
        r = np.random.default_rng(seed)
        f = 0.05
        self.fill(x0 - f, y0 - f, x1 + f, y1 + f, frame, -0.02, 0.1)
        s = self.box(x0, y0, x1, y1)
        H, W = self.z[s].shape
        yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
        # glass shows a dim interior; curtains in some windows
        inner = np.empty((H, W, 3), np.float32); inner[:] = C(34, 38, 46) * (0.8 + 0.4 * r.random())
        if curtain is not None:
            cw = int(W * r.uniform(0.18, 0.35))
            inner[:, :cw] = curtain * (0.85 + 0.15 * np.sin(xx[:, :cw] * 1.3)[..., None])
            inner[:, W - cw:] = curtain * (0.85 + 0.15 * np.sin(xx[:, W - cw:] * 1.3)[..., None])
        self.alb[s] = inner
        self.z[s] = -depth
        self.spec[s] = 1.0; self.glass[s] = True
        # glazing bars (sash windows)
        if bars:
            self.fill(x0, (y0 + y1) / 2 - 0.025, x1, (y0 + y1) / 2 + 0.025, frame, -depth + 0.03, 0.1, False)
            if bars > 1: self.fill((x0 + x1) / 2 - 0.02, y0, (x0 + x1) / 2 + 0.02, y1, frame, -depth + 0.03, 0.1, False)
    def ledge(self, x0, y0, x1, y1, col, out=0.06):
        self.fill(x0, y0, x1, y1, col, out, 0.05, False)

    # ---------------------------------------------------------------- lighting
    def render(self, sun_az=-0.55, sun_el=0.75, shade=False):
        z, alb = self.z, self.alb
        H, W = z.shape
        gy, gx = np.gradient(z * RES)                             # slopes
        n = np.stack([-gx, gy, np.ones_like(z)], -1)              # x right, y up (image y down), z out of wall
        n /= np.linalg.norm(n, axis=-1, keepdims=True)
        L = np.array((np.sin(sun_az) * np.cos(sun_el), np.sin(sun_el), np.cos(sun_az) * np.cos(sun_el)), np.float32)
        L = L / np.linalg.norm(L)
        if shade: L = np.array((0.6, 0.55, -0.2), np.float32); L /= np.linalg.norm(L)   # wall facing away from the sun
        ndl = np.clip((n * L).sum(-1), 0, 1)
        # cast shadows: march toward the sun over the relief
        sh = np.ones((H, W), np.float32)
        if L[2] > 0.05:
            dx, dy = -L[0] / L[2], L[1] / L[2]                     # image step per metre of height
            for k in range(1, 40):
                d = k / RES * 0.5
                ox, oy = int(round(dx * d * RES)), int(round(dy * d * RES))
                zs = np.roll(np.roll(z, oy, 0), -ox, 1)
                if oy > 0: zs[:oy] = -1
                sh = np.minimum(sh, np.where(zs > z + d * 1.0 + 0.004, 0.0, 1.0))
            sh = np.clip(sh, 0, 1)
        else: sh[:] = 0
        # ambient occlusion: how far the relief around rises above this point
        ao = np.ones((H, W), np.float32)
        for r_ in (2, 5, 10, 20):
            k = np.zeros_like(z)
            for ddx, ddy in ((r_, 0), (-r_, 0), (0, r_), (0, -r_)):
                k += np.clip(np.roll(np.roll(z, ddy, 0), ddx, 1) - z, 0, None)
            ao -= np.clip(k / 4 / (r_ / RES) * 0.35, 0, 0.25)
        ao = np.clip(ao, 0.3, 1)
        sun = np.array((1.0, 0.93, 0.80), np.float32) * 1.05
        sky = np.array((0.52, 0.62, 0.80), np.float32)
        bounce = np.array((0.40, 0.36, 0.31), np.float32)
        up = np.clip(n[..., 1], -1, 1)
        amb = sky[None, None] * (0.45 + 0.25 * up)[..., None] + bounce[None, None] * 0.12
        col = alb * (sun * (ndl * sh)[..., None] * 0.95 + amb * ao[..., None])
        # glass: sky reflection gradient (bright at top) + slanting glints
        yy = np.mgrid[0:H, 0:W][0].astype(np.float32) / RES
        xx = np.mgrid[0:H, 0:W][1].astype(np.float32) / RES
        refl = (np.array((0.55, 0.68, 0.86))[None, None] * (1.05 - 0.25 * ((yy % 1.6) / 1.6))[..., None])
        # panes: darker toward the bottom, with two clean slanting glints (a skyline silhouette read as a blob, v2.33)
        slant = (xx + yy * 0.7) % 2.6
        glint = (slant < 0.42) | ((slant > 0.62) & (slant < 0.78))
        refl = refl * (0.72 - 0.10 * (yy % 1.6))[..., None]
        refl = np.where(glint[..., None], refl * 1.75, refl)
        g = self.glass[..., None]
        col = np.where(g, col * 0.55 + refl * 0.45 * ao[..., None] * (0.6 + 0.4 * sh[..., None]), col)
        return np.clip(col, 0, 1)
    def weather(self, seed=5, grime=0.18):
        H, W = self.z.shape
        n = fbm(H, W, seed, (60, 20, 6))
        streak = noise(H, W // 1, 9, seed + 9)                     # vertical drips
        s = noise(H // 8 + 2, W, 3, seed + 3)[np.arange(H) // 8 % (H // 8 + 2)]
        dirt = np.clip((np.arange(H)[:, None] / H - 0.7) * 3, 0, 1)
        f = 1 - grime * (0.5 * n + 0.6 * s * (np.arange(H)[:, None] / H)) - 0.12 * dirt
        self.alb *= np.clip(f, 0.55, 1.05)[..., None]

def down(img, tex=TEX):
    k = RES // tex if RES % tex == 0 else None
    H, W = img.shape[:2]
    h, w = int(round(H * tex / RES)), int(round(W * tex / RES))
    im = Image.fromarray((img * 255).astype(np.uint8)).resize((w, h), Image.BOX)
    return np.asarray(im).astype(np.float32) / 255

# ===================================================================== original facades
def storey_brick(seed=1, base=C(150, 66, 48), curtains=(C(200, 190, 150), C(150, 40, 40), None)):
    f = Facade(4.0, 3.5)
    f.brick(0, 0, 4, 3.5, base, seed)
    for i, wx in enumerate((0.55, 2.35)):
        f.ledge(wx - 0.12, 0.42, wx + 1.22, 0.62, C(196, 184, 160), 0.05)         # lintel
        f.window(wx, 0.66, wx + 1.1, 2.75, curtain=curtains[(seed + i) % 3], seed=seed * 7 + i)
        f.ledge(wx - 0.1, 2.78, wx + 1.2, 2.9, C(196, 184, 160), 0.07)            # sill
    f.weather(seed)
    return f
def storey_stucco(base, seed=2):
    f = Facade(4.0, 3.5)
    f.stucco(0, 0, 4, 3.5, base, seed)
    for i, wx in enumerate((0.7, 2.4)):
        f.fill(wx - 0.38, 0.75, wx - 0.08, 2.7, base * 0.75, 0.03)                 # shutters
        f.fill(wx + 0.98, 0.75, wx + 1.28, 2.7, base * 0.75, 0.03)
        for k in range(12):
            f.fill(wx - 0.38, 0.8 + k * 0.16, wx - 0.08, 0.84 + k * 0.16, base * 0.6, 0.02)
            f.fill(wx + 0.98, 0.8 + k * 0.16, wx + 1.28, 0.84 + k * 0.16, base * 0.6, 0.02)
        f.window(wx, 0.75, wx + 0.9, 2.7, frame=C(244, 242, 236), seed=seed * 5 + i, curtain=C(230, 226, 214) if i else None)
        f.ledge(wx - 0.15, 2.72, wx + 1.05, 2.84, C(244, 242, 236), 0.06)
    f.ledge(0, 0, 4, 0.12, base * 0.9, 0.03)
    f.weather(seed, 0.10)
    return f
def storey_office(seed=3):
    f = Facade(4.0, 3.5)
    f.fill(0, 0, 4, 3.5, C(84, 92, 104), 0.0)
    f.fill(0, 0.9, 4, 3.5, C(40, 52, 66), -0.02, 1.0, True)
    for x in (0, 1, 2, 3): f.fill(x, 0, x + 0.07, 3.5, C(190, 196, 202), 0.04, 0.3, False)
    f.weather(seed, 0.06)
    return f
LETTERS = None
def sign_text(f, s, x0, y0, hgt, col):
    from PIL import ImageDraw, ImageFont
    W, H = int(len(s) * hgt * 0.75 * RES), int(hgt * RES)
    im = Image.new('L', (W, H), 0)
    try: font = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', int(H * 0.95))
    except Exception: font = ImageFont.load_default()
    d = ImageDraw.Draw(im); d.text((0, -int(H * 0.12)), s, fill=255, font=font)
    m = np.asarray(im) > 128
    sl = f.box(x0, y0, x0 + W / RES, y0 + H / RES)
    tgt = f.alb[sl]; mm = m[:tgt.shape[0], :tgt.shape[1]]
    tgt[mm] = col; f.alb[sl] = tgt
    zz = f.z[sl]; zz[mm] += 0.015; f.z[sl] = zz
def shopfront(name, wall_fn, awning=None, board=C(30, 32, 36), ink=C(244, 214, 110), seed=4):
    f = Facade(6.0, 4.0)
    wall_fn(f)
    if name:
        f.fill(0.25, 0.25, 5.75, 1.05, board, 0.06, 0.1)                             # sign board
        sign_text(f, name, 3.0 - len(name) * 0.42 * 0.75 * 0.62, 0.38, 0.55, ink)
    top = 1.25
    if awning is not None:                                                            # striped canvas awning, sticking out
        for k in range(30):
            x0 = 0.2 + k * 0.187
            col = awning if k % 2 == 0 else C(236, 232, 222)
            f.fill(x0, 1.15, x0 + 0.187, 1.75, col, 0.0)
            s = f.box(x0, 1.15, x0 + 0.187, 1.75)
            f.z[s] = np.linspace(0.15, 0.9, f.z[s].shape[0])[:, None]               # slopes out toward the street
        f.fill(0.2, 1.75, 5.81, 1.85, awning * 0.75, 0.9)
        top = 1.9
    f.window(0.35, top, 3.6, 3.65, frame=C(70, 64, 58), depth=0.12, seed=seed, bars=0)
    # goods in the window
    r = np.random.default_rng(seed)
    for k in range(9):
        x = 0.5 + k * 0.33; hh = r.uniform(0.2, 0.55)
        f.fill(x, 3.6 - hh, x + 0.26, 3.6, C(*r.integers(60, 230, 3)), -0.09, 0.0, False)
    f.fill(4.1, top, 5.4, 3.85, C(76, 52, 36), -0.10, 0.1, False)                     # door
    f.window(4.25, top + 0.15, 5.25, top + 1.3, frame=C(76, 52, 36), depth=0.12, seed=seed + 1, bars=0)
    f.fill(0, 3.8, 6, 4.0, C(110, 104, 98), 0.02)                                     # plinth
    f.weather(seed, 0.15)
    return f

if __name__ == '__main__':
    out = sys.argv[1]
    items = [storey_brick(1), storey_brick(2, C(126, 70, 54)), storey_stucco(C(160, 204, 184)), storey_stucco(C(236, 196, 160), 5),
             storey_office()]
    shops = [shopfront('DELI', lambda f: f.brick(0, 0, 6, 4, C(150, 66, 48), 9), C(36, 120, 64)),
             shopfront('PIZZA', lambda f: f.brick(0, 0, 6, 4, C(126, 70, 54), 11), C(176, 34, 34), seed=8),
             shopfront('DINER', lambda f: f.stucco(0, 0, 6, 4, C(160, 204, 184), 3), C(200, 40, 50), C(240, 236, 226), C(200, 40, 50), seed=12)]
    tiles = [down(t.render()) for t in items] + [down(t.render()) for t in shops]
    hi = [t.render() for t in items[:2]]
    Hm = max(t.shape[0] for t in tiles)
    row = np.concatenate([np.pad(t, ((0, Hm - t.shape[0]), (0, 2), (0, 0)), constant_values=0.15) for t in tiles], 1)
    Image.fromarray((row * 255).astype(np.uint8)).resize((row.shape[1] * 6, row.shape[0] * 6), Image.NEAREST).save(out)
    print(row.shape)
