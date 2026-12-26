#!/usr/bin/env python3
"""The lettering of the big headings (PAUSED, STATS, ...): Pricedown by Ray Larabie, the "Price Is Right" face.
Shrunk to 14 pixels the real outlines clog up (S reads as 6), so each letter is laid out here by hand on the
pixel grid from the font's shapes: 4 pixel stems, 2 pixel gaps, dropped tails on A H M N Q R.
  headfont.py src/headfont.h   writes the alphabet for the game (head() in hud.c, the only file that includes it)
make_logo.py uses word() for the title menu and big() for WASTED and BUSTED."""
import os, sys, numpy as np

CAP, DOWN = 14, 4                       # height of a letter, room below it for a tail
F, O, L_, R_ = '##########', '####..####', '####......', '......####'
rt, rb = '.########.', '#########.'      # rounded ends
G = {
 'A': [(rt,1),(F,2),(O,4),(F,3),(O,4)],
 'B': [(rb,1),(F,2),(O,2),(F,1),(rb,2),(F,1),(O,2),(F,2),(rb,1)],
 'C': [(rt,1),(F,2),(O,2),(L_,4),(O,2),(F,2),(rt,1)],
 'D': [(rb,1),(F,2),(O,8),(F,2),(rb,1)],
 'E': [('########',3),('####....',2),('#######.',4),('####....',2),('########',3)],
 'F': [('########',3),('####....',2),('#######.',4),('####....',5)],
 'G': [(rt,1),(F,2),(L_,2),('####.#####',2),(O,4),(F,2),(rt,1)],
 'H': [(O,5),(F,4),(O,5)],
 'I': [('####',14)],
 'J': [(R_,7),(O,4),(F,2),(rt,1)],
 'K': [(O,3),('####.####.',2),('########..',1),('#######...',2),('########..',1),('####.####.',2),(O,3)],
 'L': [('####....',11),('########',3)],
 'M': [('##############.',1),('###############',2),('####..###..####',11)],
 'N': [(rb,1),(F,2),(O,11)],
 'O': [(rt,1),(F,2),(O,8),(F,2),(rt,1)],
 'P': [(rb,1),(F,2),(O,3),(F,2),(rb,1),(L_,5)],
 'Q': [(rt,1),(F,2),(O,8),(F,2),('.#########',1)],
 'R': [(rb,1),(F,2),(O,2),(F,1),(rb,2),(F,1),(O,5)],
 'S': [(rt,1),(F,2),(L_,2),(rb,1),(F,2),('.#########',1),(R_,2),(F,2),(rt,1)],
 'T': [('..####....',2),('##########',3),('..####....',4),('..####.###',2),('..########',2),('...######.',1)],
 'U': [(O,11),(F,2),(rt,1)],
 'V': [(O,6),(rt,4),('..######..',2),('...####...',2)],
 'W': [('####..###..####',7),('.#############.',4),('..#####.#####..',3)],
 'X': [(O,3),(rt,2),('..######..',4),(rt,2),(O,3)],
 'Y': [(O,5),(F,2),(rt,2),('...####...',5)],
 'Z': [(F,3),('....######',1),('...######.',2),('..######..',2),('.######...',2),('######....',1),(F,3)],
 '0': [(rt,1),(F,2),(O,8),(F,2),(rt,1)],
 '1': [('.####',1),('#####',3),('.####',10)],
 '2': [(rt,1),(F,2),(R_,2),('.#########',1),(F,2),(rb,1),(L_,2),(F,3)],
 '3': [(rb,1),(F,2),(R_,2),('..#######.',1),('..########',2),('..#######.',1),(R_,2),(F,2),(rb,1)],
 '4': [(O,6),(F,4),(R_,4)],
 '5': [(F,3),(L_,2),(rb,1),(F,2),('.#########',1),(R_,2),(F,2),(rb,1)],
 '6': [(rt,1),(F,2),(L_,2),(rb,1),(F,1),(O,4),(F,2),(rt,1)],
 '7': [(F,3),(R_,2),('.....####.',3),('....####..',3),('...####...',3)],
 '8': [(rt,1),(F,2),(O,2),(F,1),(rt,2),(F,1),(O,2),(F,2),(rt,1)],
 '9': [(rt,1),(F,2),(O,4),(F,1),('.#########',1),(R_,2),(F,2),(rt,1)],
 '!': [('####',9),('....',2),('####',3)],
 '?': [(rt,1),(F,2),(O,2),('....######',2),('...#####..',2),('..........',2),('...####...',3)],
 '$': [('...####...',1),(rt,1),(F,2),(L_,1),(rb,1),(F,2),('.#########',1),(R_,1),(F,2),(rt,1),('...####...',1)],
 '+': [('........',4),('..####..',2),('########',3),('..####..',2),('........',3)],
 '-': [('......',5),('######',3),('......',6)],
 '.': [('....',11),('####',3)],
 ':': [('....',4),('####',3),('....',4),('####',3)],
 "'": [('####',3),('.###',2),('....',9)],
}
TAILED = 'AHMNQR'

def mask(ch, tail=False):
    """bool array, CAP + DOWN rows; a tail runs on under the next letter"""
    rows = [r for r, n in G[ch] for _ in range(n)]
    assert len(rows) == CAP and len({len(r) for r in rows}) == 1, ch
    w = len(rows[0])
    m = np.zeros((CAP + DOWN, w + (6 if tail else 0)), bool)
    m[:CAP, :w] = [[c == '#' for c in r] for r in rows]
    if tail:
        m[CAP:, w - 4:w] = True; m[CAP + 1:, w:] = True
        m[-1, w - 4] = False
    return m

def tails(txt):
    """which letters get a tail: not the last of a word, and at least three letters apart (hud.c: head_glyph)"""
    out, last = [], -9
    for i, c in enumerate(txt):
        t = c in TAILED and i + 1 < len(txt) and txt[i + 1].isalpha() and i - last > 2
        if t: last = i
        out.append(t)
    return out

def outline(m):
    p = np.pad(m, 1); o = np.zeros_like(p)
    q = np.pad(p, 1)
    for dy in range(3):
        for dx in range(3): o |= q[dy:dy + p.shape[0], dx:dx + p.shape[1]]
    return p, o

SPACE = 6
def word(txt, col, tail=True, black=255):
    """a line of lettering as palette indices, outline included"""
    W = sum(SPACE if c == ' ' else mask(c).shape[1] + 1 for c in txt) + 8
    out = np.zeros((CAP + DOWN + 2, W), np.uint8); x = 0
    for c, t in zip(txt, tails(txt)):
        if c == ' ': x += SPACE; continue
        p, o = outline(mask(c, t and tail))
        s = out[:, x:x + p.shape[1]]
        s[o] = black; s[p] = col
        x += mask(c).shape[1] + 1
    ys, xs = np.nonzero(out)
    return out[ys.min():ys.max() + 1, xs.min():xs.max() + 1]

def big(txt, cap, col, black=255, edge=2):
    """larger lettering straight from the font itself"""
    from PIL import Image, ImageDraw, ImageFont, ImageFilter
    ttf = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'art', 'fonts', 'pricedow.ttf')
    f = ImageFont.truetype(ttf, 800)
    l, t, r, b = f.getbbox('H'); k = 800 * cap / (f.getbbox('I')[3] - f.getbbox('I')[1])
    f = ImageFont.truetype(ttf, int(k * 8))
    l, t, r, b = f.getbbox(txt)
    im = Image.new('L', (((r - l) // 8 + 9) * 8, ((b - t) // 8 + 9) * 8), 0)
    ImageDraw.Draw(im).text((32 - l, 32 - t), txt, font=f, fill=255)
    m = np.array(im.resize((im.width // 8, im.height // 8), Image.BOX)) > 140
    o = np.array(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(2 * edge + 1))) > 0
    out = np.zeros(m.shape, np.uint8); out[o] = black; out[m] = col
    ys, xs = np.nonzero(out)
    return out[ys.min():ys.max() + 1, xs.min():xs.max() + 1]

if __name__ == '__main__':
    chars = sorted(G)
    L = ['/* generated by tools/headfont.py: the alphabet of the big headings, 1 = letter, 255 = its black outline */',
         '#define HEAD_H %d            /* outline, letter, room for a tail, outline */' % (CAP + DOWN + 2), '#define HEAD_SPACE %d' % SPACE,
         'typedef struct { const u8 *px; u8 w, adv; } HeadGlyph;']
    recs, tail_of = [], {}
    def add(name, m, adv):
        p, o = outline(m); v = np.where(p, 1, np.where(o, 255, 0))
        L.append('static const u8 g%d[] = { %s };' % (len(recs), ','.join(str(int(x)) for x in v.reshape(-1))))
        recs.append('{ g%d, %d, %d }' % (len(recs), v.shape[1], adv))
    for c in chars: add(c, mask(c), mask(c).shape[1] + 1)
    for c in TAILED: tail_of[c] = len(recs); add(c, mask(c, True), mask(c).shape[1] + 1)
    L.append('static const HeadGlyph head_glyphs[%d] = { %s };' % (len(recs), ', '.join(recs)))
    L.append('/* by character - 32: 255 = no such letter */\nstatic const u8 head_index[64] = { %s };' % ','.join(str(chars.index(chr(i + 32)) if chr(i + 32) in G else 255) for i in range(64)))
    L.append('/* the version with a tail, 0 = none */\nstatic const u8 head_tail[64] = { %s };' % ','.join(str(tail_of.get(chr(i + 32), 0)) for i in range(64)))
    open(sys.argv[1], 'w').write('\n'.join(L) + '\n')
