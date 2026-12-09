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
ENV_REF = float(np.mean(carmesh.hdri_level(1)[: carmesh.hdri_level(1).shape[0] // 3]))   # upper sky brightness = 1

def raster_views(m, views):
    with tempfile.TemporaryDirectory() as td:
        with open(td + '/t', 'wb') as f:
            np.array([len(m.tris)], np.int32).tofile(f); m.tris.reshape(-1).astype(np.float32).tofile(f)
        open(td + '/v', 'w').write(''.join('%.10g %.10g %.10g %d %d %d\n' % v for v in views))
        subprocess.run([carmesh.RASTER, td + '/t', td + '/v', td + '/o'], check=True)
        buf = np.fromfile(td + '/o', np.int32)
    out = []; o = 0
    for (_, _, _, W, up, dn) in views:
        n = W * (up + dn); sh = (up + dn, W)
        out.append((buf[o:o + n].reshape(sh), buf[o + n:o + 2 * n].view(np.float32).reshape(sh), buf[o + 2 * n:o + 3 * n].view(np.float32).reshape(sh)))
        o += 4 * n
    return out

def reflection(m, ti, b1, b2, yaw, elev):
    """clear-coat reflection per raster sample: the street panorama (the light the game's own cars use)
    in the mirror direction of the smooth surface normal, and its Fresnel weight"""
    ce, se = np.cos(elev), np.sin(elev)
    cy, sy = np.cos(-yaw), np.sin(-yaw)
    R = np.array(((cy, -sy, 0), (sy, cy, 0), (0, 0, 1)), np.float32)
    dl = (R @ np.array((ce, 0, -se), np.float32)).astype(np.float32)
    vh = dl.copy(); vh[2] = 0; vh /= max(np.linalg.norm(vh), 1e-6)
    w1 = b1[:, None]; w2 = b2[:, None]; w0 = 1 - w1 - w2
    N = m.vn[ti, 0] * w0 + m.vn[ti, 1] * w1 + m.vn[ti, 2] * w2
    bad = ~np.isfinite(N).all(-1) | (np.linalg.norm(N, axis=-1) < 1e-6)
    N = np.where(bad[:, None], m.fn[ti], N)
    N = N / np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-6)
    N = np.where(((N * dl).sum(-1) > 0)[:, None], -N, N)
    Rr = dl[None] - 2 * (N @ dl)[:, None] * N
    env = carmesh.env_lvl(Rr.astype(np.float32), vh, 1) / ENV_REF
    cosv = np.clip(-(N @ dl), 0, 1)
    F = 0.04 + 0.96 * (1 - cosv) ** 5
    return env, F

def part_maps(m, slot, dx=0, dy=0):
    """per stored frame: (mat ids uint8 with 255 = model empty, albedo float rgb) at the frame's crop"""
    views, crops = [], []
    for (lv, i, yaw, j), (x, y, w, h, ox, oy) in zip(fleet.headings(), slot['rects']):
        e, s = fleet.ELEV[lv]
        W = 2 * (max(abs(ox), abs(ox + w)) + 4); up = max(-oy, 1) + 4; dn = max(oy + h, 1) + 4
        views.append((yaw, math.radians(e), s / SS, W * SS, up * SS, dn * SS)); crops.append((W, up, w, h, ox, oy))
    tris = raster_views(m, views)
    res = []
    for (t, b1, b2), (W, up, w, h, ox, oy), vw in zip(tris, crops, views):
        x0 = (ox + W // 2) * SS; y0 = (oy + up) * SS
        cut = lambda a: a[y0:y0 + h * SS, x0:x0 + w * SS].reshape(h, SS, w, SS).transpose(0, 2, 1, 3).reshape(h, w, SS * SS)
        sub, c1, c2 = cut(t), cut(b1), cut(b2)
        hit = sub >= 0
        mats = np.where(hit, m.mats[np.maximum(sub, 0)], 255)
        cnt = np.stack([(mats == k).sum(-1) for k in range(10)], -1)
        mid = np.where(hit.any(-1), cnt.argmax(-1), 255).astype(np.uint8)
        alb = (np.where(hit[..., None], m.cols[np.maximum(sub, 0)], 0).sum(2) / np.maximum(hit.sum(-1), 1)[..., None])
        env = np.zeros(hit.shape + (3,), np.float32); F = np.zeros(hit.shape, np.float32)
        if hit.any():
            e_, f_ = reflection(m, sub[hit], c1[hit], c2[hit], vw[0], vw[1])
            env[hit] = e_; F[hit] = f_
        nh = np.maximum(hit.sum(-1), 1)
        ref = np.concatenate([env.sum(2) / nh[..., None], (F.sum(2) / nh)[..., None]], -1)
        res.append((mid, alb.astype(np.float32), ref.astype(np.float32)))
    return res

def iou(slot, art_dir, maps):
    from PIL import Image
    idx = np.asarray(Image.open(os.path.join(art_dir, slot['sheet'])))
    a = b = 0
    for (x, y, w, h, ox, oy), (mid, *_) in zip(slot['rects'], maps):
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
        P = np.zeros(col.shape, np.uint8); A = np.zeros(col.shape + (3,), np.float32); RF = np.zeros(col.shape + (4,), np.float32)
        for (x, y, w, h, ox, oy), (mid, alb, ref) in zip(sl['rects'], maps):
            reg = P[y:y + h, x:x + w]; ok = mid != 255
            reg[ok] = mid[ok] + 1; A[y:y + h, x:x + w][ok] = alb[ok]; RF[y:y + h, x:x + w][ok] = ref[ok]
        base = sl['sheet'][:-4]
        Image.fromarray(P, 'L').save(os.path.join(art_dir, base + '-parts.png'), optimize=True)
        q = Image.fromarray((np.clip(A, 0, 1) * 255 + 0.5).astype(np.uint8), 'RGB').quantize(255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        q.save(os.path.join(art_dir, base + '-alb.png'), optimize=True)
        # reflection map: rgb = panorama / 2 (so the bright sky fits), alpha = Fresnel weight
        enc = np.concatenate([np.clip(RF[..., :3] / 2, 0, 1), np.clip(RF[..., 3:], 0, 1)], -1)
        Image.fromarray((enc * 255 + 0.5).astype(np.uint8), 'RGBA').quantize(256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE).save(os.path.join(art_dir, base + '-refl.png'), optimize=True)   # 256 colours: plenty for a 20% gloss
        sl['parts'] = base + '-parts.png'; sl['alb'] = base + '-alb.png'; sl['refl'] = base + '-refl.png'
        print(sl['slot'], vid, 'IoU %.3f' % iou(sl, art_dir, maps), flush=True)
        json.dump(man, open(os.path.join(art_dir, 'fleet.json'), 'w'), indent=0)

if __name__ == '__main__':
    write(sys.argv[1], sys.argv[2], set(int(a) for a in sys.argv[3:]) or None)
