"""Per-pixel part maps for the fleet sprite sheets: each vehicle's GLB/glTF model (fleet_mesh.py) is
rasterised from exactly the views of its stored frames, at the same scale and ground pivot, so every
sprite pixel learns whether it is paint, glass, tyre, chrome, lamp or trim, and the model's own
albedo there. fleet.frames() uses these to give all glass one tint and to put each car's real paint
colour under the Codex shading.
  python3 -I tools/fleet_mask.py art/fleet build/fleetsrc [vehicle ids]"""
import os, sys, json, math, glob, subprocess, tempfile
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import fleet, fleet_mesh, carmesh

SS = 4

def raster_views(m, views):
    with tempfile.TemporaryDirectory() as td:
        with open(td + '/t', 'wb') as f:
            np.array([len(m.tris)], np.int32).tofile(f); m.tris.reshape(-1).astype(np.float32).tofile(f)
        open(td + '/v', 'w').write(''.join('%.10g %.10g %.10g %d %d %d\n' % v for v in views))
        subprocess.run([carmesh.RASTER, td + '/t', td + '/v', td + '/o'], check=True)
        buf = np.fromfile(td + '/o', np.int32)
    out = []; o = 0
    for (_, _, _, W, up, dn) in views:
        n = W * (up + dn); out.append(buf[o:o + n].reshape(up + dn, W)); o += 4 * n
    return out

def part_maps(m, slot, dx=0, dy=0):
    """per stored frame: (mat ids uint8 with 255 = model empty, albedo float rgb) at the frame's crop"""
    views, crops = [], []
    for (lv, i, yaw, j), (x, y, w, h, ox, oy) in zip(fleet.headings(), slot['rects']):
        e, s = fleet.ELEV[lv]
        W = 2 * (max(abs(ox), abs(ox + w)) + 4); up = max(-oy, 1) + 4; dn = max(oy + h, 1) + 4
        views.append((yaw, math.radians(e), s / SS, W * SS, up * SS, dn * SS)); crops.append((W, up, w, h, ox, oy))
    tris = raster_views(m, views)
    res = []
    for t, (W, up, w, h, ox, oy) in zip(tris, crops):
        x0 = (ox + W // 2) * SS; y0 = (oy + up) * SS
        sub = t[y0:y0 + h * SS, x0:x0 + w * SS]
        sub = sub.reshape(h, SS, w, SS).transpose(0, 2, 1, 3).reshape(h, w, SS * SS)
        hit = sub >= 0
        mats = np.where(hit, m.mats[np.maximum(sub, 0)], 255)
        cnt = np.stack([(mats == k).sum(-1) for k in range(10)], -1)
        mid = np.where(hit.any(-1), cnt.argmax(-1), 255).astype(np.uint8)
        alb = (np.where(hit[..., None], m.cols[np.maximum(sub, 0)], 0).sum(2) / np.maximum(hit.sum(-1), 1)[..., None])
        res.append((mid, alb.astype(np.float32)))
    return res

def iou(slot, art_dir, maps):
    from PIL import Image
    idx = np.asarray(Image.open(os.path.join(art_dir, slot['sheet'])))
    a = b = 0
    for (x, y, w, h, ox, oy), (mid, _) in zip(slot['rects'], maps):
        A = idx[y:y + h, x:x + w] > 0; B = mid != 255
        a += (A & B).sum(); b += (A | B).sum()
    return a / max(b, 1)

def write(art_dir, src_dir, only=None):
    from PIL import Image
    man = fleet.load(art_dir)
    for sl in man['slots']:
        vid = sl['id']
        if only and vid not in only: continue
        m = fleet_mesh.FleetMesh(sorted(glob.glob(os.path.join(src_dir, 'models', '%02d-*' % vid, '*.gl*')))[0], vid)
        maps = part_maps(m, sl)
        col = np.asarray(Image.open(os.path.join(art_dir, sl['sheet'])))
        P = np.zeros(col.shape, np.uint8); A = np.zeros(col.shape + (3,), np.float32)
        for (x, y, w, h, ox, oy), (mid, alb) in zip(sl['rects'], maps):
            reg = P[y:y + h, x:x + w]; ok = mid != 255
            reg[ok] = mid[ok] + 1; A[y:y + h, x:x + w][ok] = alb[ok]
        base = sl['sheet'][:-4]
        Image.fromarray(P, 'L').save(os.path.join(art_dir, base + '-parts.png'), optimize=True)
        q = Image.fromarray((np.clip(A, 0, 1) * 255 + 0.5).astype(np.uint8), 'RGB').quantize(255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        q.save(os.path.join(art_dir, base + '-alb.png'), optimize=True)
        sl['parts'] = base + '-parts.png'; sl['alb'] = base + '-alb.png'
        print(sl['slot'], vid, 'IoU %.3f' % iou(sl, art_dir, maps), flush=True)
        json.dump(man, open(os.path.join(art_dir, 'fleet.json'), 'w'), indent=0)

if __name__ == '__main__':
    write(sys.argv[1], sys.argv[2], set(int(a) for a in sys.argv[3:]) or None)
