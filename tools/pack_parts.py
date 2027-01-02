"""python3 tools/pack_parts.py src/assets.c build/parts.bin [folder]: the parts a crash tears loose (tools/car_parts.py), for src/loose.inc

u32[69]      where each car is
a car        s16[25]: bonnet, boot lid, door, rear bumper, front bumper, five numbers each (car_parts.py NAME_at), 1/256 m; all 0: it has none
             u16[5]: where their pictures are, from the car's start; then 2 bytes free
pictures     both of a part one after the other, columns of colours (colour - 103, + 128 on paint; 0 clear), packed: n < 128: n + 1 bytes as they
             are; else (n & 127) + 3 bytes again from d + 1 back, d the next byte"""
import os, sys
from pathlib import Path
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import borough, re

NAMES = ("bonnet", "out", "in"), ("boot", "out", "in"), ("door", "out", "in"), ("rear", "out", "side"), ("front", "out", "side")


def squeeze(b):
    out, i, lit = bytearray(), 0, bytearray()
    def flush():
        while lit:
            n = min(len(lit), 128); out.append(n - 1); out.extend(lit[:n]); del lit[:n]
    seen, done = {}, 0                                                         # where three bytes like these began
    while i < len(b):
        while done < i: seen.setdefault(b[done:done + 3], []).append(done); done += 1
        best = (0, 0)
        for p in reversed(seen.get(b[i:i + 3], ())):
            d, n = i - p, 0
            if d > 256: break
            while n < 130 and i + n < len(b) and b[i + n] == b[i + n - d]: n += 1
            if n > best[0]: best = n, d
        if best[0] >= 3: flush(); out.extend((128 + best[0] - 3, best[1] - 1)); i += best[0]
        else: lit.append(b[i]); i += 1
    flush()
    return bytes(out)


def flat(row, solid, tag):
    """the colour most of a row has, paint or not: (rgb, tag)"""
    if not solid.any(): return None
    paint = solid & (tag >= 1) & (tag <= 3)
    use = paint if paint.sum() * 2 >= solid.sum() else solid & ~paint
    return np.median(row[use], 0), 1 if use is paint else 0


def bumper(face, side):
    """a clean strip: each row in the colour that row has most of, light on top, dark at the foot, rounded ends. Cut out as it is, a bumper with
    grilles and mouldings was a handful of odd pixels once it hung there (owner: a pixely blob)"""
    rows = [flat(face[y, 6:58, :3].astype(float), face[y, 6:58, 4] == 1, face[y, 6:58, 3]) for y in range(8)]
    known = [y for y in range(8) if rows[y]]
    rows = [rows[min(known, key=lambda i: abs(i - y))] if known else (np.array((90., 90, 90)), 0) for y in range(8)]
    out = []
    for w in (64, 16):
        o = np.zeros((8, w, 6), np.uint8)
        for y in range(8):
            c, t = rows[y]
            lum = c.mean()
            if lum < 58: c = c + (58 - lum)                                    # black plastic, still seen on a black road
            c = c * (1.3, 1.12, 1.03, 1, .94, .84, .66, .42)[y]
            for x in range(w):
                e = min(x, w - 1 - x) if w == 64 else 99
                o[y, x, :3] = np.clip(c * (1 if e > 3 else .8 if e > 1 else .66), 0, 255)
                o[y, x, 3] = t; o[y, x, 4] = 1
        out.append(o)
    return out


def paint_of(p):
    """the paint a part has most of: (rgb, tag)"""
    solid = p[:, :, 4] == 1; tag = p[:, :, 3]; on = solid & (tag >= 1) & (tag <= 3)
    if on.sum() * 5 < solid.sum(): on = solid & (p[:, :, :3].mean(2) > 40); t = 0
    else: t = 1
    return (np.median(p[on][:, :3], 0) if on.any() else np.array((120., 120, 120))), t


TRIM, TRIM_LIGHT, TRIM_DARK, FRAME, GLASS, SHINE = (104, 100, 92), (150, 145, 134), (56, 54, 52), (26, 27, 31), (44, 58, 76), (92, 112, 132)


def door_inside(out, waist):
    """what one sees of a door that hangs open: paint round its edge, a window in its frame, pale trim with an armrest and a handle. Rows from the top,
    columns from the hinge to the rear edge"""
    solid = out[:, :, 4] == 1
    o = np.zeros_like(out); c, t = paint_of(out)
    w = int(round(float(waist) * 32)); last = np.array([np.nonzero(r)[0].max() if r.any() else -1 for r in solid]); first = np.array([np.nonzero(r)[0].min() if r.any() else 99 for r in solid])
    foot = np.nonzero(solid.any(1))[0].max()
    for y in range(32):
        for x in range(32):
            if y >= w and not solid[y, x]: solid[y, x] = y <= foot                # (handles and gaps are holes in the cut)
            if not solid[y, x]: continue
            o[y, x, 4] = 1
            def put(col, tag=0): o[y, x, :3] = np.clip(np.array(col, float), 0, 255); o[y, x, 3] = tag
            top = y == 0 or not solid[y - 1, x] or y == np.nonzero(solid[:, x])[0].min()
            if y < w:
                edge = top or (y > 0 and y == np.nonzero(solid[:, x])[0].min() + 1)
                if edge or x >= last[y] - 1 or x <= first[y] + 1: put(FRAME)
                else: put(SHINE if (x + y * 2) % 23 in (3, 4, 5, 8) else GLASS)
            elif x >= 29: put(c * (1.2 if x == 31 else 1), t)
            elif x == 28: put(FRAME)
            elif y >= foot - 2: put(c * (.8 if y > foot - 1 else 1), t)
            elif y == w: put(TRIM_LIGHT)
            else:
                v = (y - w) / max(1, foot - 2 - w)
                if .28 < v <= .40 and 6 < x < 25: put(TRIM_LIGHT)
                elif .40 < v <= .50 and 6 < x < 25: put(TRIM_DARK)
                elif v > .74 and 3 < x < 22: put(TRIM_DARK)
                elif v < .24 and 3 < x < 8 and v > .1: put((190, 190, 190))
                else: put(TRIM)
    return o


def lid_inside(out):
    """the underside of a boot lid: a rim of paint, pale metal pressed into two fields"""
    c, t = paint_of(out); o = np.zeros_like(out); o[:, :, 4] = 1
    for y in range(16):
        for x in range(32):
            e = min(x, 31 - x, y, 15 - y)
            if min(x, 31 - x, y) < 1 or y < 2: o[y, x, :3] = np.clip(c * (1.15 if y < 2 else .9), 0, 255); o[y, x, 3] = t
            elif 4 <= y < 12 and (3 <= x < 14 or 18 <= x < 29): o[y, x, :3] = TRIM_DARK
            else: o[y, x, :3] = TRIM if y > 3 else TRIM_LIGHT
    return o


def main(assets, dst, folder="art/parts"):
    text = open(assets).read()
    pal = [int(v, 0) for v in re.search(r"spr_palette\[\d*\]\s*=\s*\{(.*?)\}", text, re.S)[1].replace("\n", " ").split(",") if v.strip()]
    pal = np.array([[c & 31, c >> 5 & 31, c >> 10 & 31] for c in pal], float)
    paints = borough.lookup(pal, borough.CAR_RICH)
    order = [s["id"] for s in borough.slots] + [m["id"] for m in borough.models]
    out, table = bytearray(4 * 69), []
    for c in order:
        out += bytes(-len(out) % 4); table.append(len(out))
        nums, blobs, at = [], b"", []
        with np.load(Path(folder) / ("%02d.npz" % c)) as z:
            for name, *pics in NAMES:
                have = name + "_at" in z
                nums += [int(round(float(v) * 256)) for v in z[name + "_at"]] if have else [0] * 5
                at.append(62 + len(blobs)); raw = b""
                P = {s: z[name + "_" + s] for s in pics} if have else {}
                if have and c < 40:                                          # part numbers to the garage's tags (borough.view)
                    for p in P.values(): p[:, :, 3] = np.array([0, 1, 0, 0, 5] + [0] * 251, np.uint8)[p[:, :, 3]]
                for p in P.values(): p[:, :, 3] = borough.two_tone(p[:, :, 3], p, c)
                if have and name in ("rear", "front"): P["out"], P["side"] = bumper(P["out"], P["side"])
                if have and name == "door": P["in"] = door_inside(P["out"], z["door_waist"])
                if have and name == "boot": P["in"] = lid_inside(P["out"])
                for s in pics if have else ():
                    p = P[s]; solid = p[:, :, 4] == 1
                    tag = p[:, :, 3]
                    paint = solid & (tag >= 1) & (tag <= 3)
                    rgb = borough.sharpen(p[:, :, :3] / 255.0, solid)
                    idx = paints[tuple(np.minimum(rgb * 64, 63).astype(int).transpose(2, 0, 1))].astype(int)
                    v = np.where(solid, borough.calm(idx, paint) - 103, 0)
                    raw += (v + 128 * (paint & (v > 0) & (v < 120))).astype(np.uint8).T.tobytes()
                blobs += squeeze(raw)
        out += np.array(nums, "<i2").tobytes() + np.array(at, "<u2").tobytes() + bytes(2) + blobs
    out += bytes(-len(out) % 4)
    out[:4 * 69] = np.array(table, "<u4").tobytes()
    assert not (np.frombuffer(bytes(out), "<u4") == 0x04000800).any(), "the parts spell the EWRAM timing register"
    Path(dst).write_bytes(out)
    print("loose parts: %d bytes" % len(out))


if __name__ == "__main__":
    main(*sys.argv[1:])
