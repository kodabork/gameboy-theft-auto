"""Packs the pictures of the 2D screens (Img in src/*.c) without losing a pixel: 774 KB -> about 300 KB.
   python3 tools/pack_art.py src/interiors.c src/club_art.c src/minigame_art.c src/logo.c        (in place; packed ones are left alone)
Two forms, told apart by Img.kind; hud.c (blit_img) unpacks them:
  1  a whole screen or room (240 wide, no holes), in pairs of pixels: u16 n < 0x8000: n pairs follow; else: n & 0x7fff pairs again from u16 pairs back.
     Unpacked into ol_buf once, when the screen comes up.
  2  anything with holes, row by row: n < 0x80: n + 1 pixels follow; < 0xC0: (n & 63) + 1 transparent ones; else the next byte (n & 63) + 3 times."""
import collections, re, sys
import numpy as np


def lz(d):
    u = d.view('<u2').tolist(); n = len(u); at = collections.defaultdict(list); out = []; lit = []; i = 0
    def flush():
        if lit: out.append(len(lit)); out.extend(lit); lit.clear()
    while i < n:
        best = 0; back = 0
        for j in reversed(at[tuple(u[i:i + 2])][-600:]):
            l = 0
            while i + l < n and u[j + l] == u[i + l]: l += 1
            if l > best: best, back = l, i - j
            if l > 200: break
        k = best if best >= 3 else 1
        if best >= 3: flush(); out += [0x8000 | best, back]
        else: lit.append(u[i])
        for q in range(i, i + k): at[tuple(u[q:q + 2])].append(q)
        i += k
    flush(); return np.array(out, '<u2').view('u1')
def unlz(b, n):
    t = b.view('<u2').tolist(); o = []; i = 0
    while len(o) < n // 2:
        c = t[i]; i += 1
        if c < 0x8000: o += t[i:i + c]; i += c
        else:
            for _ in range(c & 0x7fff): o.append(o[-t[i]])
            i += 1
    assert i == len(t); return np.array(o, '<u2').view('u1')


def rows(d, w):
    out = []
    for r in d.reshape(-1, w).tolist():
        i = 0
        while i < w:
            j = i
            while j < w and r[j] == r[i]: j += 1
            if r[i] == 0: j = min(j, i + 64); out.append(0x80 | j - i - 1); i = j; continue
            if j - i >= 3: j = min(j, i + 66); out += [0xC0 | j - i - 3, r[i]]; i = j; continue
            j = i
            while j < w and j - i < 128 and r[j] and not (j + 2 < w and r[j] == r[j + 1] == r[j + 2]): j += 1
            out.append(j - i - 1); out += r[i:j]; i = j
    return np.array(out, 'u1')
def unrows(b, n):
    o = []; i = 0; b = b.tolist()
    while len(o) < n:
        c = b[i]; i += 1
        if c < 0x80: o += b[i:i + c + 1]; i += c + 1
        elif c < 0xC0: o += [0] * ((c & 63) + 1)
        else: o += [b[i]] * ((c & 63) + 3); i += 1
    assert i == len(b); return np.array(o, 'u1')


PLAIN = {'room_club'}                          # drawn again for every step of the dancers, six times a second: unpacking it each time cost half the frames


def main():
    was = now = 0
    for f in sys.argv[1:]:
        s = open(f).read(); n0 = was
        for m in list(re.finditer(r'(const Img (\w+) = \{ ?(\d+), ?(\d+), ?(\w+)) ?\};', s)):
            w, h, name = int(m[3]), int(m[4]), m[5]
            a = re.search(r'const (?:u8|unsigned char) %s\[\d+\][^=]*= \{([^}]*)\};' % name, s)
            if not a or m[2] in PLAIN: continue
            d = np.array([int(x) for x in re.findall(r'\d+', a[1])], 'u1'); d = d[:w * h]; assert len(d) == w * h, name
            if w == 240 and h >= 98: kind, p = 1, lz(d); assert (unlz(p, w * h) == d).all()
            else: kind, p = 2, rows(d, w); assert (unrows(p, w * h) == d).all()
            if len(p) >= len(d): continue
            was += len(d); now += len(p)
            new = 'const u8 %s[%d]%s = {\n' % (name, len(p), ' __attribute__((aligned(4)))' if kind == 1 else '')
            s = s.replace(a[0], new + ''.join('    ' + ','.join(map(str, p[i:i + 40])) + ',\n' for i in range(0, len(p), 40)) + '};', 1).replace(m[0], m[1] + ', %d };' % kind, 1)
        if was > n0: open(f, 'w').write(s)
    if was: print('2D art: %d -> %d bytes' % (was, now))


main()
