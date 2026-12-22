# Packed sprite pixels: each column keeps only the rows from the first to the last opaque pixel of itself and
# the neighbours within PAD_R (1) column, so a pair of adjacent columns can be read over the rows of both.
#   python3 tools/make_pack.py src/assets.c build/assets.bin build/sprpack.bin
# Layout (little endian, 4-byte aligned):
#   u32 tab[nframes]            offset of frame i's block
#   frame block: u32 base       offset of the frame's pixel bytes
#                u32 col[w]     rel | top << 16 | end << 24: column x's bytes are rows top..end-1 at
#                               base + rel; top..end covers the opaque rows of columns x-radius..x+radius (an
#                               empty neighbourhood is top 255, end 0)
#   pixel bytes of every frame, column after column: palette index (value + PAL_BASE), 0 = transparent
import re, sys, numpy as np
import fleet
from PIL import Image
src, binf, out = sys.argv[1:4]
PAL_BASE = 103                                       # SPR_PAL_BASE: stored values are palette indices
PAD_R = 1                                            # render.c SPR_PAD_R
txt = open(src).read()
body = txt.split('spr_frames')[1].split('};')[0]
fr = [tuple(map(int, m)) for m in re.findall(r'\{(-?\d+),(-?\d+),(-?\d+),(-?\d+),(-?\d+),(\d+)\}', body)]
# draw_sprites rejects centers more than 64 world units beyond the
# padded screen. Reserve four units for fixed-point scale rounding.
for index, (w, h, ox, oy, upx, off) in enumerate(fr):
    if max(abs(ox), abs(ox + w)) * upx > 60 * 256:
        raise ValueError(f"Frame {index} exceeds draw_sprites reach. Increase the culling margin in render.c.")
d = np.fromfile(binf, np.uint8)
n = len(fr)
hdr = open(src.replace('.c', '.h')).read()     # the frame numbers of this table (src/assets.h has 30 more cars in it)
fx = lambda name: int(re.search(r'#define %s (\d+)' % name, hdr).group(1))
FX = range(fx('FX_SIREN'), fx('FX_ROCKET') + 1), range(fx('FX_SMOKE'), fx('FX_BEAM') + 2), range(fx('FX_TSMOKE'), fx('FX_TSMOKE') + 4)
FX = set().union(*FX)                                # effects: their dither is on purpose
slots = fleet.load('art/fleet')['slots']
views = fleet.headings()
tabsize = 4 * n + sum(4 * (1 + f[0]) for f in fr)
tab = np.zeros(n, np.uint32); blocks = []; pix = bytearray(); pos = 4 * n
for i, (w, h, ox, oy, upx, off) in enumerate(fr):
    a = d[off:off + w * h].reshape(w, h)
    if i < len(slots)*len(views):
        model,angle = divmod(i,len(views))
        slot = slots[model]
        lv,heading,yaw,_ = views[angle]
        scale = fleet.detail_scale(lv,heading)
        # Rebuild a solid contact shadow inside the wheel tracks. The
        # checkerboard fringe in the sheets aliases during projection.
        core,_ = fleet.shadow(w,h,ox,oy,scale,fleet.ELEV[lv][0],yaw,
                              slot['dims_m'][2],fleet.body_w(slot))
        a[a==223-PAL_BASE] = 0
        if slot['id'] in (9,25):
            yy,xx = np.indices((h,w))
            sx,sy = (xx+ox+.5)*scale,-(yy+oy+.5)*scale
        if slot['id']==9:
            # Stray strips of the next atlas cell and long horizontal
            # spikes. Clip against the actual footprint, retaining mirrors.
            sn,cs = np.sin(yaw),np.cos(yaw)
            bound = abs(cs)*.762+sn*1.66
            solid = a.T!=0
            gaps = np.flatnonzero(~solid.any(axis=1))
            below = gaps[gaps > -oy]
            if below.size:
                solid[below[0]:] = False
            solid &= abs(sx)<bound
            # A thin projection with no support above or below is a
            # streak. Restrict this to the outside of the wheel tracks.
            pad = np.pad(solid,((2,2),(0,0)))
            thin = ~pad[:-4] & ~pad[4:]
            solid &= ~(thin & (abs(sx)>bound-.22))
            a.T[~solid]=0
        elif slot['id']==25:
            # The colour sheet drops the two wing uprights. Recover
            # their exact silhouettes from the model's material pass.
            if angle==0:
                parts=np.asarray(Image.open('art/fleet/'+slot['parts']))
            x,y,rw,rh,rx,ry=slot['rects'][angle]
            u=np.floor(sx/fleet.ELEV[lv][1]).astype(int)-rx
            v=np.floor(-sy/fleet.ELEV[lv][1]).astype(int)-ry
            valid=(u>=0)&(u<rw)&(v>=0)&(v<rh)
            valid[valid] = parts[y+v[valid],x+u[valid]]!=0
            a.T[valid & (a.T==0) & (sy>1.0)] = 1
        a.T[core & (a.T==0)] = 223-PAL_BASE
    elif i not in FX:
        # People, trees and props carry the same checkerboard: make it one solid shape (v2.28; the holes
        # shimmered and looked low-res). Only shadow pixels with no direct shadow neighbour belong to it.
        s = np.pad(a == 223-PAL_BASE, 1)
        nb = s[:-2, 1:-1].astype(int) + s[2:, 1:-1] + s[1:-1, :-2] + s[1:-1, 2:]
        s = s[1:-1, 1:-1]
        if (s & (nb == 0)).sum() > 0.6 * s.sum() > 0:
            a[(a == 0) & (nb >= 2)] = 223-PAL_BASE
    base = tabsize + len(pix); cols = np.zeros(w, np.uint32); rel = 0
    # Close cars often span two source columns per output pair.
    # Pad those columns once so the inner loop can skip bounds checks.
    radius = 2 if i < 3900 else PAD_R
    op = a != 0
    anyc = op.any(1)
    ft = np.where(anyc, np.argmax(op, 1), 255); fe = np.where(anyc, h - np.argmax(op[:, ::-1], 1), 0)
    for x in range(w):
        lo, hi = max(0, x - radius), min(w, x + radius + 1)
        t, e = int(ft[lo:hi].min()), int(fe[lo:hi].max())
        if t >= e: cols[x] = 255 << 16; continue
        assert rel < 65536 and e <= 255
        cols[x] = rel | (t << 16) | (e << 24)
        col = a[x, t:e].astype(np.int32)
        assert col.max() + PAL_BASE <= 255
        pix += np.where(col != 0, col + PAL_BASE, 0).astype(np.uint8).tobytes(); rel += e - t
    tab[i] = pos
    blocks.append(np.concatenate([np.array([base], np.uint32), cols]).tobytes()); pos += 4 * (1 + w)
assert pos == tabsize
with open(out, 'wb') as f:
    f.write(tab.tobytes())
    for b in blocks: f.write(b)
    f.write(bytes(pix))
    f.write(bytes(8))                                # slack: the sprite loops may read one byte past a column
print('sprpack: %d frames, %d bytes (tables %d, pixels %d)' % (n, tabsize + len(pix) + 8, tabsize, len(pix)))
