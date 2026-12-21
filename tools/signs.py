# Shop signs drawn straight at game-texel size (10 per metre) on a 60 x 40 ground-floor tile, so the
# lettering stays crisp: lightboxes, neon, painted awning valances, blade signs, channel letters.
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

FD = '/usr/share/fonts/'
FONTS = {'bold': FD + 'truetype/dejavu/DejaVuSans-Bold.ttf', 'serif': FD + 'truetype/dejavu/DejaVuSerif-Bold.ttf',
         'italic': FD + 'truetype/freefont/FreeSansBoldOblique.ttf', 'script': FD + 'truetype/liberation/LiberationSerif-BoldItalic.ttf',
         'black': FD + 'opentype/inter/Inter-ExtraBold.otf', 'cond': FD + 'truetype/liberation/LiberationSans-Bold.ttf'}
for key, fallback in [('italic', 'DejaVuSans-BoldOblique.ttf'), ('black', 'DejaVuSans-Bold.ttf')]:
    if not os.path.exists(FONTS[key]):
        FONTS[key] = FD + 'truetype/dejavu/' + fallback

def C(*c): return np.array(c, np.float32) / 255

class S2:
    """a 2x canvas (20 texels/m) that the sign functions draw on with their 10 texel/m coordinates:
    the close-up texture bank (make_photo_textures.py) gets the same signs with twice the detail."""
    def __init__(self, base): self.base = base; self.shape = (base.shape[0] // 2, base.shape[1] // 2) + base.shape[2:]
    @staticmethod
    def _k(key):
        if isinstance(key, np.ndarray): return key.repeat(2, 0).repeat(2, 1)
        if not isinstance(key, tuple): key = (key,)
        out = []
        for k in key:
            if isinstance(k, slice):
                assert k.step is None and (k.start is None or k.start >= 0) and (k.stop is None or k.stop >= 0)
                out.append(slice(None if k.start is None else 2 * k.start, None if k.stop is None else 2 * k.stop))
            else:
                assert k >= 0; out.append(slice(2 * k, 2 * k + 2))
        return tuple(out)
    def __getitem__(self, key): return self.base[self._k(key)]
    def __setitem__(self, key, val): self.base[self._k(key)] = val

def mask(text, font, size, w=60, h=40, x=0, y=0, sw=0):
    """1-bit text mask at texel resolution (no anti-aliasing: palette-friendly)"""
    im = Image.new('L', (w, h), 0); d = ImageDraw.Draw(im)
    f = ImageFont.truetype(FONTS[font], size)
    d.fontmode = '1'
    d.text((x, y), text, fill=255, font=f, stroke_width=sw, stroke_fill=255)
    return np.asarray(im) > 127
def text_box(text, font, size):
    f = ImageFont.truetype(FONTS[font], size); b = f.getbbox(text); return b[2] - b[0], b[3] - b[1], b
# At half resolution a 9 px typeface turns into a blur. Hand-set the short
# names on a three by five grid instead. Each octal digit describes one row.
SMALL_TYPE = dict(A='25755', B='65656', C='34443', D='65556', E='74647',
                  F='74644', G='34553', H='55755', I='72227', L='44447',
                  N='57775', O='25552', P='65644', R='65655', S='34216',
                  T='72222', U='55552', Z='71247',
                  J='11152', K='55655', M='57755', Q='25573', V='55522', W='55775', X='55255', Y='55222')
SMALL_TYPE.update({' ': '00000', "'": '22000', '0': '75557', '1': '26227', '2': '61247', '3': '61216', '4': '55711',
                   '5': '74616', '6': '34757', '7': '71122', '8': '75757', '9': '75716', '&': '25257'})
def put_px(t, text, cx, cy, col, outline=None):
    """small words at 10 texels/m: the 3x5 pixel font (a TrueType face that small turns to mush)"""
    text = text.upper()
    w = len(text) * 4 - 1
    x0, y0 = int(round(cx - w / 2)), int(round(cy - 2.5))
    pts = [(y0 + y, x0 + i * 4 + x) for i, ch in enumerate(text) for y, bits in enumerate(SMALL_TYPE[ch])
           for x in range(3) if int(bits, 8) & (4 >> x)]
    H, W = t.shape[:2]
    if outline is not None:
        for y, x in pts:
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    if 0 <= y + dy < H and 0 <= x + dx < W: t[y + dy, x + dx] = outline
    for y, x in pts:
        if 0 <= y < H and 0 <= x < W: t[y, x] = col
def put(t, text, font, size, cx, cy, col, outline=None, glow=None, maxw=None):
    if isinstance(t, S2):
        return put_n(t.base, 2, text, font, size, cx, cy, col, outline, glow, maxw)
    if (size <= 7 or (font == 'script' and size <= 8)) and all(c in SMALL_TYPE for c in text.upper()) and \
            (not maxw or len(text) * 4 - 1 <= maxw + 4):
        return put_px(t, text, cx, cy, col, outline)
    return put_n(t, 1, text, font, size, cx, cy, col, outline, glow, maxw)
def put_n(t, n, text, font, size, cx, cy, col, outline=None, glow=None, maxw=None):
    """put() at n texels per sign texel: the size, place, outline and glow scale with n"""
    size *= n; cx *= n; cy *= n; maxw = maxw and maxw * n
    w, h, b = text_box(text, font, size)
    while maxw and w > maxw and size > 5 * n:
        size -= 1; w, h, b = text_box(text, font, size)
    x, y = int(round(cx - w / 2 - b[0])), int(round(cy - h / 2 - b[1]))
    if glow is not None:                                              # neon halo
        m = mask(text, font, size, t.shape[1], t.shape[0], x, y)
        g = np.asarray(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2 * n))).astype(np.float32) / 255
        g = np.clip(g * 1.6, 0, 1)[..., None]
        t[:] = t * (1 - g * 0.85) + glow * g * 0.85
    if outline is not None:
        m = mask(text, font, size, t.shape[1], t.shape[0], x, y, sw=n); t[m] = outline
    m = mask(text, font, size, t.shape[1], t.shape[0], x, y); t[m] = col
def box(t, x0, y0, x1, y1, col): t[y0:y1, x0:x1] = col
def frame(t, x0, y0, x1, y1, col): t[y0, x0:x1] = col; t[y1 - 1, x0:x1] = col; t[y0:y1, x0] = col; t[y0:y1, x1 - 1] = col
def shadow(t, x0, y0, x1, y1, k=0.6): t[y1:y1 + 1, x0 + 1:x1 + 1] *= k; t[y0 + 1:y1 + 1, x1:x1 + 1] *= k
def lightbox(t, x0, y0, x1, y1, face, rim=C(40, 40, 44)):
    shadow(t, x0, y0, x1, y1); box(t, x0, y0, x1, y1, face); frame(t, x0, y0, x1, y1, rim)
    t[y0 + 1, x0 + 1:x1 - 1] = np.clip(face * 1.15, 0, 1)            # lit top edge

def blade(t, x0, y0, letters, face, ink, rim=C(30, 30, 34), font='bold', size=7):
    """projecting sign, letters stacked vertically"""
    h = len(letters) * 7 + 3
    shadow(t, x0, y0, x0 + 8, y0 + h); box(t, x0, y0, x0 + 8, y0 + h, face); frame(t, x0, y0, x0 + 8, y0 + h, rim)
    t[y0 + 2:y0 + 3, x0 - 2:x0] = rim                                  # bracket
    for i, ch in enumerate(letters): put(t, ch, font, size, x0 + 4, y0 + 5 + i * 7, ink)

# ------------------------------------------------------------------ the shops
def sals_pizza(t):
    lightbox(t, 3, 1, 57, 12, C(176, 28, 30))
    put(t, "Sal's", 'script', 10, 15, 6, C(255, 250, 236), outline=C(90, 10, 10), maxw=22)
    put(t, 'PIZZA', 'black', 8, 41, 6, C(255, 214, 90), outline=C(90, 10, 10), maxw=26)
    for x in range(3, 57): t[12, x] = C(30, 140, 60) if x < 21 else (C(240, 240, 236) if x < 39 else C(200, 30, 36))
def lucky_deli(t):
    box(t, 2, 16, 58, 19, C(26, 100, 52))                              # awning valance with the name painted on
    put(t, 'LUCKY DELI', 'cond', 6, 30, 17, C(248, 244, 228), maxw=52)
    lightbox(t, 3, 2, 48, 11, C(250, 244, 222), C(30, 80, 44))
    put(t, 'DELI', 'black', 8, 25, 6, C(26, 100, 52), maxw=40)
    blade(t, 51, 2, 'DELI', C(250, 222, 70), C(170, 30, 30))
def bodega(t):
    lightbox(t, 2, 1, 58, 12, C(252, 214, 56), C(60, 40, 10))
    put(t, 'BODEGA', 'black', 9, 22, 6, C(196, 22, 28), maxw=38)
    box(t, 44, 3, 56, 10, C(196, 22, 28)); put(t, '24H', 'bold', 6, 50, 6, C(255, 255, 255), maxw=11)
    put(t, 'OPEN', 'bold', 6, 14, 26, C(255, 60, 60), glow=C(255, 40, 60))          # neon in the window
def suds(t):
    lightbox(t, 4, 1, 56, 12, C(36, 110, 196), C(20, 50, 100))
    put(t, 'SUDS', 'black', 10, 23, 6, C(255, 255, 255), outline=C(20, 60, 120), maxw=34)
    yy, xx = np.mgrid[0:40, 0:60]
    for x, y, r in ((46, 5, 2.2), (51, 8, 1.4), (52, 3, 1.2)):
        ring = np.abs(np.hypot(xx - x, yy - y) - r) < 0.6; t[ring] = C(190, 236, 255)
def rusty_nail(t):
    put(t, 'Rusty Nail', 'script', 10, 30, 6, C(255, 150, 210), glow=C(255, 60, 170), maxw=54)
    put(t, 'BAR', 'bold', 6, 49, 22, C(120, 230, 255), glow=C(40, 180, 255))
    for i in range(4): t[30 - i, 47 + i] = t[30 - i, 53 - i] = C(120, 230, 255)    # neon martini glass
    t[30:33, 50] = C(120, 230, 255)
def rosas_diner(t):
    box(t, 1, 1, 59, 13, C(210, 214, 220)); frame(t, 1, 1, 59, 13, C(130, 134, 140))
    for x in range(2, 58, 2): t[12, x] = C(240, 242, 246)
    put(t, "Rosa's", 'script', 8, 14, 7, C(30, 120, 140), maxw=22)
    put(t, 'DINER', 'black', 9, 41, 7, C(214, 30, 36), maxw=30)    # no red glow: it smeared into a blob
def nails(t):
    lightbox(t, 6, 2, 54, 12, C(244, 170, 200), C(150, 60, 100))
    put(t, 'NAILS', 'bold', 9, 22, 7, C(120, 20, 70), maxw=28)
    put(t, 'by Kim', 'script', 7, 42, 7, C(255, 255, 255), maxw=18)
def fresh_market(t):
    for i, ch in enumerate('FRESH'):                                   # channel letters straight on the wall
        put(t, ch, 'black', 8, 6 + i * 7, 6, C(60, 170, 70), outline=C(20, 60, 24))
    put(t, 'MARKET', 'cond', 6, 48, 6, C(250, 250, 240), outline=C(30, 30, 30), maxw=20)
    for k, col in enumerate((C(220, 60, 40), C(250, 170, 30), C(110, 180, 50), C(240, 220, 60))):   # fruit crates out front
        x = 4 + k * 7; box(t, x, 33, x + 6, 37, C(140, 100, 60))
        for j in range(3): t[32, x + 1 + j * 2] = col; t[33, x + j * 2] = col
def cafe_luna(t):
    lightbox(t, 6, 1, 54, 12, C(20, 22, 26), C(150, 120, 60))
    put(t, 'Cafe Luna', 'serif', 7, 34, 6, C(232, 196, 110), maxw=36)
    yy, xx = np.mgrid[0:40, 0:60]
    moon = (np.hypot(xx - 11, yy - 6) < 3.2) & ~(np.hypot(xx - 12.6, yy - 5) < 2.6); t[moon] = C(250, 230, 150)
def bolt_hardware(t):
    lightbox(t, 2, 1, 58, 12, C(236, 120, 30), C(80, 40, 10))
    put(t, 'BOLT', 'black', 9, 15, 6, C(20, 20, 24), maxw=22)
    put(t, 'HARDWARE', 'cond', 6, 37, 6, C(255, 255, 255), maxw=30)
    for (x, y) in ((54, 2), (53, 4), (55, 4), (54, 6), (53, 8), (54, 10)): t[y:y + 2, x] = C(255, 240, 60)
def lobby_number(t):
    put(t, '1200', 'serif', 8, 30, 3, C(220, 180, 90), outline=C(60, 44, 20))
def garage(t):
    put(t, 'NO PARKING', 'cond', 6, 21, 5, C(250, 250, 250), outline=C(170, 20, 20), maxw=40)
SIGNS = {'pizza': sals_pizza, 'deli': lucky_deli, 'bodega': bodega, 'laundry': suds, 'bar': rusty_nail, 'diner': rosas_diner,
         'nails': nails, 'grocery': fresh_market, 'cafe': cafe_luna, 'hardware': bolt_hardware, 'lobby': lobby_number, 'garage': garage}

SMALL_SIGNS = {
    'deli': ('DELI', (245,240,207), (12,64,44)),
    'pizza': ('PIZZA', (153,22,32), (255,218,118)),
    'bodega': ('BODEGA', (251,207,73), (98,25,25)),
    'laundry': ('SUDS', (19,61,123), (157,231,255)),
    'bar': ('BAR', (32,25,47), (255,67,88)),
    'diner': ('DINER', (246,228,180), (174,25,32)),
    'nails': ('NAILS', (249,172,181), (81,28,60)),
    'grocery': ('FRESH', (17,84,55), (246,237,190)),
    'cafe': ('CAFE', (40,28,36), (255,213,125)),
    'hardware': ('BOLT', (241,131,41), (40,24,21)),
}

def small_sign(img, key):
    if key not in SMALL_SIGNS: return
    word, board, ink = SMALL_SIGNS[key]
    start = (img.shape[1] - len(word)*4 + 1)//2
    img[:7, 2:-2] = C(*board)
    img[7, 2:-2] *= .55
    if os.environ.get('SMALL_SIGN_TEXT') == '1':      # the old 3x5 lettering (aliases on the 2-pixel wall columns)
        for i, ch in enumerate(word):
            for y, bits in enumerate(SMALL_TYPE[ch]):
                for x in range(3):
                    if int(bits) & (4 >> x):
                        img[1+y, start+i*4+x] = C(*ink)
        return
    # At this size the wall columns can't hold the letters, so the word is a soft ink bar of its length:
    # a lettered board at a distance instead of broken glyphs
    b, k = C(*board), C(*ink)
    x0, x1 = start, start + len(word)*4 - 1
    img[2:5, x0:x1] = b + (k - b) * 0.75
    img[1, x0+1:x1-1] = b + (k - b) * 0.35
    img[5, x0+1:x1-1] = b + (k - b) * 0.35
