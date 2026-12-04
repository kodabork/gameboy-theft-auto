# Weapon icons drawn from real-world weapon profiles (generic, no brand): each drawn large in grey levels
# per part, then shrunk to 32 x 16 in the HUD's outlined style (white / greys, black edge).
import numpy as np
from PIL import Image, ImageDraw

def outline(m):
    o = np.zeros_like(m)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            o |= np.roll(np.roll(m, dy, 0), dx, 1)
    return o & ~m

class Pad:
    def __init__(self, W, H): self.im = Image.new('L', (W, H), 0); self.a = Image.new('L', (W, H), 0); self.d = ImageDraw.Draw(self.im); self.da = ImageDraw.Draw(self.a)
    def poly(self, pts, v): self.d.polygon(pts, fill=v); self.da.polygon(pts, fill=255)
    def rect(self, x0, y0, x1, y1, v): self.poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], v)
    def rrect(self, x0, y0, x1, y1, r, v): self.d.rounded_rectangle([x0, y0, x1, y1], r, fill=v); self.da.rounded_rectangle([x0, y0, x1, y1], r, fill=255)
    def ell(self, x0, y0, x1, y1, v): self.d.ellipse([x0, y0, x1, y1], fill=v); self.da.ellipse([x0, y0, x1, y1], fill=255)
    def hole(self, pts): self.d.polygon(pts, fill=0); self.da.polygon(pts, fill=0)
    def line(self, x0, y0, x1, y1, v, w): self.d.line([(x0, y0), (x1, y1)], fill=v, width=w)

def pistol():                       # modern semi-auto, mm, muzzle right
    p = Pad(200, 140)
    p.poly([(26, 34), (80, 34), (78, 48), (68, 124), (64, 132), (30, 132), (26, 124), (14, 48)], 175)   # grip, raked back
    p.rect(28, 126, 68, 134, 120)                                                                   # magazine base
    p.rect(58, 32, 182, 46, 160)                                                                    # frame / dust cover
    p.poly([(80, 44), (134, 44), (134, 56), (126, 74), (86, 74), (80, 60)], 165); p.hole([(90, 48), (124, 48), (124, 56), (118, 66), (92, 66)])   # trigger guard
    p.rect(98, 48, 104, 63, 110)                                                                    # trigger
    p.rect(4, 4, 188, 34, 235)                                                                      # slide
    p.rect(98, 10, 132, 18, 120)                                                                    # ejection port
    for x in range(10, 40, 7): p.line(x, 8, x, 30, 190, 2)                                         # serrations
    p.rect(8, 0, 20, 5, 200); p.rect(174, 0, 182, 5, 200)                                         # sights
    return p
def smg():                          # compact submachine gun, mm
    p = Pad(540, 210)
    p.rect(20, 46, 150, 54, 190); p.rect(20, 70, 150, 78, 190); p.rect(4, 30, 30, 110, 160)        # sliding stock rods, butt plate
    p.poly([(206, 80), (252, 80), (240, 156), (204, 156)], 165)                                    # pistol grip
    p.poly([(254, 80), (296, 80), (296, 96), (288, 110), (256, 110)], 160); p.hole([(262, 84), (288, 84), (288, 96), (282, 104), (262, 104)])
    p.poly([(304, 80), (336, 80), (352, 196), (322, 202)], 140)                                    # curved magazine
    p.poly([(340, 70), (468, 70), (468, 104), (350, 112)], 170)                                    # front grip / handguard
    p.rrect(140, 36, 476, 82, 16, 225)                                                             # receiver
    p.rect(470, 50, 524, 66, 205); p.rect(452, 20, 470, 40, 205); p.rect(160, 22, 192, 40, 205)    # barrel, front and rear sights
    p.rect(330, 52, 360, 60, 120)                                                                  # ejection port
    return p
def shotgun():                      # pump action, mm
    p = Pad(1010, 130)
    p.poly([(232, 22), (232, 62), (150, 74), (6, 116), (2, 116), (2, 40), (22, 30)], 165)          # stock with drop
    p.rect(0, 40, 16, 116, 110)                                                                    # butt pad
    p.poly([(242, 62), (304, 62), (304, 74), (294, 88), (250, 88), (242, 76)], 160); p.hole([(252, 66), (294, 66), (290, 80), (256, 80)])
    p.rect(330, 42, 902, 58, 180)                                                                  # magazine tube
    p.rect(330, 20, 1004, 38, 225)                                                                 # barrel
    p.rect(220, 14, 342, 64, 210); p.rect(260, 26, 310, 36, 120)                                   # receiver, port
    p.rrect(520, 34, 764, 68, 8, 150)                                                              # pump
    for x in range(536, 760, 26): p.line(x, 38, x, 64, 115, 6)                                     # ribs
    p.rect(992, 12, 1000, 20, 210)                                                                 # bead sight
    return p
def rifle():                        # scoped bolt-action, mm
    p = Pad(1140, 150)
    _poly, _rect, _ell, _line, _hole = p.poly, p.rect, p.ell, p.line, p.hole
    p.poly = lambda pts, v: _poly([(x, y + 12) for x, y in pts], v)
    p.rect = lambda x0, y0, x1, y1, v: _rect(x0, y0 + 12, x1, y1 + 12, v)
    p.ell = lambda x0, y0, x1, y1, v: _ell(x0, y0 + 12, x1, y1 + 12, v)
    p.line = lambda x0, y0, x1, y1, v, w: _line(x0, y0 + 12, x1, y1 + 12, v, w)
    p.hole = lambda pts: _hole([(x, y + 12) for x, y in pts])
    p.poly([(262, 38), (262, 66), (232, 74), (190, 72), (150, 76), (46, 104), (2, 108), (2, 46), (120, 42)], 160)   # stock
    p.rect(0, 46, 14, 108, 110)
    p.poly([(470, 56), (780, 56), (780, 66), (470, 74)], 160)                                      # forend
    p.poly([(330, 64), (382, 64), (378, 82), (334, 82)], 160); p.hole([(340, 66), (372, 66), (370, 76), (342, 76)])
    p.rect(420, 44, 1130, 56, 215)                                                                 # barrel
    p.rect(258, 36, 474, 64, 205)                                                                  # receiver
    p.line(306, 62, 316, 84, 230, 8); p.ell(308, 76, 330, 98, 235)                                 # bolt handle
    p.rect(296, 20, 318, 38, 180); p.rect(450, 20, 472, 38, 180)                                   # scope mounts
    p.rect(232, 2, 560, 22, 220); p.poly([(520, 2), (604, -8), (604, 32), (520, 22)], 215); p.poly([(196, -4), (240, 2), (240, 22), (196, 28)], 215)   # scope
    return p
def rocket():                       # shoulder-fired launcher with a bulbous warhead, mm
    p = Pad(1250, 130)
    p.poly([(380, 64), (412, 64), (402, 124), (370, 124)], 160); p.poly([(560, 64), (592, 64), (582, 124), (550, 124)], 160)   # grips
    p.poly([(0, 26), (70, 40), (70, 66), (0, 80)], 170)                                            # rear flare
    p.rect(60, 36, 906, 70, 205)                                                                   # tube
    p.rect(300, 34, 640, 72, 150)                                                                  # heat shield
    p.rect(470, 12, 530, 36, 170)                                                                  # sight
    p.poly([(900, 42), (940, 22), (1060, 14), (1140, 32), (1196, 52), (1140, 74), (1060, 92), (940, 84), (900, 66)], 230)  # warhead
    p.poly([(1192, 50), (1240, 53), (1192, 56)], 200)
    return p
def fist():                         # front on: four knuckles, thumb across, wrist
    p = Pad(100, 100)
    p.rect(26, 74, 84, 100, 160)                                                                   # wrist
    for k in range(4):
        x0 = 10 + k * 20
        p.rrect(x0, 40, x0 + 19, 72, 6, 185)                                                       # folded finger segments
        p.rrect(x0, 8, x0 + 19, 46, 9, 230 if k % 2 == 0 else 215)                                # knuckles
        if k: p.line(x0, 14, x0, 70, 120, 3)
    p.rrect(6, 58, 64, 80, 10, 205)                                                                # thumb across the front
    return p


# ---- long guns and the fist are laid out pixel by pixel at icon size (proportions from the real weapons,
# barrels kept 2 px so they read); values are grey levels: 230 white, 200 light, 150 mid, 110 dark, 0 hole
class Px(Pad):
    def __init__(self): super().__init__(32, 16)
    def r(self, x0, y0, x1, y1, v): self.rect(x0, y0, x1, y1, v)
    def px(self, x, y, v): self.rect(x, y, x, y, v)
def shotgun_px():                   # pump action: long barrel over the magazine tube, ribbed pump, dropped stock
    p = Px()
    p.poly([(8, 4), (8, 8), (6, 8), (1, 11), (0, 11), (0, 5), (2, 4)], 200)    # stock
    p.r(0, 5, 0, 11, 110)                                                      # butt pad
    p.r(7, 3, 12, 7, 205); p.r(9, 4, 10, 4, 110)                               # receiver, ejection port
    p.r(12, 4, 29, 5, 230)                                                     # barrel
    p.r(13, 6, 27, 6, 170)                                                     # magazine tube
    p.r(15, 6, 21, 8, 150); p.px(16, 7, 110); p.px(18, 7, 110); p.px(20, 7, 110)   # pump + ribs
    p.r(8, 8, 11, 9, 160); p.r(9, 8, 10, 8, 0)                                 # trigger guard
    p.px(29, 3, 200)                                                           # bead sight
    return p
def rifle_px():                     # scoped bolt-action sniper rifle
    p = Px()
    p.poly([(9, 5), (9, 9), (6, 9), (1, 11), (0, 11), (0, 6), (3, 5)], 175)    # stock
    p.r(0, 6, 0, 11, 110)
    p.r(8, 5, 13, 8, 205)                                                      # receiver
    p.r(13, 6, 29, 7, 230); p.r(28, 5, 29, 8, 200)                             # barrel, muzzle brake
    p.r(13, 8, 20, 9, 170)                                                     # forend
    p.r(11, 9, 12, 11, 150)                                                    # magazine
    p.r(8, 9, 10, 10, 160); p.px(9, 9, 0)                                      # trigger guard
    p.px(13, 9, 230); p.px(14, 10, 230)                                        # bolt handle
    p.r(10, 4, 10, 4, 150); p.r(15, 4, 15, 4, 150)                             # scope rings
    p.r(7, 2, 17, 2, 230); p.r(7, 3, 17, 3, 200)                               # scope tube
    p.r(17, 1, 20, 3, 205); p.r(18, 1, 20, 1, 230); p.r(5, 1, 7, 3, 190)       # objective bell, eyepiece
    return p
def rocket_px():                    # shoulder-fired launcher: flared tube, wrapped heat shield, bulbous warhead
    p = Px()
    p.r(3, 6, 22, 8, 205)                                                      # tube
    p.poly([(0, 4), (3, 5), (3, 9), (0, 10)], 170)                             # rear flare
    p.r(9, 5, 16, 9, 150); p.r(10, 5, 15, 5, 175)                              # heat shield
    p.r(10, 10, 11, 12, 160); p.r(15, 10, 16, 12, 160)                         # grips
    p.r(12, 3, 13, 4, 170)                                                     # sight
    p.r(22, 5, 23, 9, 220); p.r(24, 4, 26, 10, 230); p.r(27, 5, 27, 9, 225); p.r(28, 6, 28, 8, 215); p.px(29, 7, 200)   # warhead
    p.px(25, 4, 230)
    return p
def fist_px():                      # front on: four knuckles, folded fingers, thumb across, wrist
    p = Px()
    p.r(5, 11, 12, 14, 160)                                                    # wrist
    for k in range(4):
        x0 = 2 + k * 3
        p.r(x0, 2, x0 + 2, 5, 230 if k % 2 == 0 else 215)                     # knuckle
        p.r(x0, 6, x0 + 2, 9, 190)                                             # folded finger
        p.r(x0, 6, x0 + 2, 6, 140)                                             # knuckle crease
        if k: p.px(x0, 2, 0); p.r(x0, 3, x0, 9, 120)                           # notch + gap between fingers
    p.px(2, 2, 0); p.px(13, 2, 0)                                              # rounded outer corners
    p.r(1, 8, 9, 10, 175); p.r(2, 8, 9, 8, 215); p.px(1, 10, 0)               # thumb across, lit top
    p.r(10, 9, 10, 10, 120)                                                    # thumb tip shadow
    return p

ORDER = [fist_px, pistol, smg, shotgun_px, rifle_px, rocket_px]
EXAG = {'fist': 1.0, 'pistol': 1.0, 'smg': 1.1, 'shotgun': 1.7, 'rifle': 1.8, 'rocket': 1.9}

def make():
    out = []
    for fn in ORDER:
        p = fn()
        a = np.asarray(p.a).astype(np.float32) / 255; v = np.asarray(p.im).astype(np.float32)
        ys, xs = np.nonzero(a > 0.5)
        a = a[ys.min():ys.max() + 1, xs.min():xs.max() + 1]; v = v[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
        H, W = a.shape
        if fn.__name__.endswith('_px'):                                  # already at icon size: no resampling
            A = a; Vs = v; w, h = W, H
        else:
          ex = EXAG[fn.__name__]
          maxw, maxh = 30, 14
          s = min(maxw / W, maxh / (H * ex)); w = max(1, int(round(W * s))); h = max(1, int(round(H * s * ex)))
          A = np.asarray(Image.fromarray((a * 255).astype(np.uint8)).resize((w, h), Image.BOX)).astype(np.float32) / 255
          Vs = np.asarray(Image.fromarray((v * a).astype(np.uint8)).resize((w, h), Image.BOX)).astype(np.float32)
          Vs = Vs / np.maximum(A, 1e-3)
        img = np.zeros((16, 32), np.uint8); m = np.zeros((16, 32), bool)
        x0 = (32 - w) // 2; y0 = (16 - h) // 2
        mm = (A > 0.42) & (Vs > 1)
        lv = np.where(Vs > 212, 1, np.where(Vs > 172, 3, np.where(Vs > 128, 4, 5)))
        m[y0:y0 + h, x0:x0 + w] = mm
        img[y0:y0 + h, x0:x0 + w][mm] = lv[mm]
        top = m & ~np.roll(m, 1, 0); img[top & (img != 5)] = 1
        img[outline(m)] = 2
        out.append(img)
    return out

if __name__ == '__main__':
    import sys
    pal = np.array([(0, 0, 0), (255, 255, 255), (8, 8, 10), (200, 200, 205), (140, 140, 148), (80, 80, 88)], np.uint8)
    st = make()
    can = np.concatenate([np.pad(im, ((2, 2), (2, 2))) for im in st], 1)
    rgb = pal[np.minimum(can, 5)]; rgb[can == 0] = (90, 110, 140)
    Image.fromarray(rgb).resize((rgb.shape[1] * 8, rgb.shape[0] * 8), Image.NEAREST).save(sys.argv[1])
