# Lineup: the street cast in the game now vs MakeHuman bodies posed by the game skeleton. Usage: python3 tools/mh_lineup.py out.png [mode] [phase]
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image, ImageDraw
from frame_render import render_frame
from humanmesh import MeshHuman
from mh_pose import MHPosed
M, F = 'male-young', 'female-young'
cast = [('player', 'caucasian-' + M, [], 'long', 'short'),
        ('grey', 'african-' + M, [], 'long', 'short'),
        ('red', 'caucasian-' + M, [('universal-male-young-averagemuscle-maxweight', 0.4)], 'long', 'short'),
        ('navy', 'asian-' + M, [('universal-male-young-maxmuscle-averageweight', 0.6)], 'short', 'short'),
        ('suit', 'caucasian-' + M, [], 'long', 'short'),
        ('cop', 'african-' + M, [('universal-male-young-maxmuscle-averageweight', 0.4)], 'short', 'short'),
        ('woman_a', 'caucasian-' + F, [], 'short', 'long'),
        ('woman_b', 'african-' + F, [('universal-female-young-averagemuscle-minweight', 0.5)], 'long', 'long'),
        ('marta', 'asian-' + F, [], 'long', 'long')]
mode, ph = sys.argv[2] if len(sys.argv) > 2 else 'walk', float(sys.argv[3]) if len(sys.argv) > 3 else 0.6
rows = [[], [], []]
for name, race, extra, sl, hs in cast:
    mods = [('cur', MeshHuman(name, ph, mode=mode)), ('new', MHPosed(name, [(race, 1.0)] + extra, ph, mode=mode, sleeves=sl, hairstyle=hs, height=1.66 if 'female' in race else 1.78))]
    for k, (lab, m) in enumerate(mods):
        rgb, a, sh, ox, oy, upx = render_frame(m, np.radians(-50 + 180), np.radians(17), 0.022, 100, 96, 8, ss=3)
        im = np.zeros(rgb.shape, np.float32) + 0.45; im[a] = rgb[a]; im[sh & ~a] = 0.3
        rows[k].append(Image.fromarray((np.clip(im, 0, 1) * 255).astype(np.uint8)))
    rgb, a, sh, ox, oy, upx = render_frame(mods[1][1], np.radians(-50 + 180), np.radians(17), 0.007, 200, 290, 20, ss=2)
    im = np.zeros(rgb.shape, np.float32) + 0.45; im[a] = rgb[a]; im[sh & ~a] = 0.3
    rows[2].append(Image.fromarray((np.clip(im, 0, 1) * 255).astype(np.uint8)))
    print(name, flush=True)
cw = max(max(i.size[0] * 3 for i in rows[0]), max(i.size[0] for i in rows[2])) + 6
h0 = max(i.size[1] for i in rows[0]) * 3; h2 = max(i.size[1] for i in rows[2])
S = Image.new('RGB', (cw * len(cast), 20 + h0 * 2 + h2 + 40), (110, 110, 110)); d = ImageDraw.Draw(S)
d.text((4, 4), 'top: in the game now (game size x3)   middle: realistic MakeHuman bodies (game size x3)   bottom: same, close up', fill='white')
for i in range(len(cast)):
    for r in range(2):
        im = rows[r][i].resize((rows[r][i].size[0] * 3, rows[r][i].size[1] * 3), Image.NEAREST)
        S.paste(im, (i * cw + (cw - im.size[0]) // 2, 20 + r * h0 + h0 - im.size[1]))
    im = rows[2][i]; S.paste(im, (i * cw + (cw - im.size[0]) // 2, 20 + 2 * h0 + h2 - im.size[1]))
    d.text((i * cw + 6, 20 + 2 * h0 + h2 + 8), cast[i][0], fill='white')
S.save(sys.argv[1])
