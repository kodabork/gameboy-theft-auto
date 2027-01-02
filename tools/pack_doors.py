"""Open car doors (v3.18): python3 tools/pack_doors.py <src/assets.c> <out.bin> <out.h> [folder of doors]

art/doors/NN.npz (car_doors.py): what shows inside each car and its front left door at three angles; people.npz (mh_getin.py): Niko
getting in, drivers being pulled out. All at .034 m a pixel, from the one direction the camera takes for it, so render.c door_compose
can put them together pixel for pixel over the car's ordinary picture.

u32[CARS]                  place of a car: u16 places (from the car's own) of seat, door 1..3; s8 stand x, y, sit x, y (from the car's pivot), how far ahead of the
                           middle he stands (1/16 m), 0
u32[people x poses]        place of a picture, in the order of WHO and, for each, of his poses; then the ends
a picture                  u8 w, h; s8 x, y; then, one column after the other, as if it were one long one: clear pixels (255: and go on
                           with another such byte), solid pixels n (0: 255 clear ones), n colours - 103, + 128 on paint"""
import os
import re
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import borough
import sprite_lods
from mh_getin_names import DRIVER, NIKO, WHO

SHADOW = 120
DOORS = eval(re.search(r"^DOORS = (\{.*?\})", open(os.path.dirname(os.path.abspath(__file__)) + "/car_doors.py").read(), re.S | re.M)[1])      # without loading the renderer


def picture(idx, paint, at):
    """idx: rows x columns of colours - 103 (0 clear)"""
    ys, xs = np.nonzero(idx)
    y, x = ys.min(), xs.min()
    cut = slice(y, ys.max() + 1), slice(x, xs.max() + 1)
    v = (idx[cut] + 128 * (paint[cut] & (idx[cut] > 0) & (idx[cut] < SHADOW))).astype(np.uint8)
    h, w = v.shape
    ox, oy = int(at[0]) + int(x), int(at[1]) + int(y)
    assert w < 256 and h < 256 and -128 <= ox < 128 and -128 <= oy < 128
    flat, out, i = v.T.ravel(), bytearray((w, h, ox & 255, oy & 255)), 0
    n = int(np.nonzero(flat)[0].max()) + 1
    while i < n:
        j = i
        while flat[j] == 0 and j - i < 255: j += 1
        if j - i == 255: out += bytes((255, 0)); i = j; continue
        k = j
        while k < n and flat[k] and k - j < 255: k += 1
        out += bytes((j - i, k - j)) + flat[j:k].tobytes(); i = k
    out += bytes((0, 0, 0))[: 2 + len(out) % 2]                          # 0, 0: the end
    global EXTENT
    EXTENT = [min(EXTENT[0], ox), min(EXTENT[1], oy), max(EXTENT[2], ox + w), max(EXTENT[3], oy + h)]
    return bytes(out), (ox, oy, w, h)


EXTENT = [0, 0, 0, 0]


def main(assets, dst, header, folder="art/doors"):
    global EXTENT
    src = open(assets).read()
    pal = np.array(list(map(int, re.findall(r"\d+", src.split("spr_palette")[1].split("};")[0].split("{")[1]))))
    pal = (pal[:, None] >> np.array([0, 5, 10])) & 31
    lut = borough.lookup(pal[:-1])
    paints = borough.lookup(pal[:-1], borough.CAR_RICH)
    near = lambda rgb, lut=lut: lut[tuple(np.minimum(rgb * 64, 63).astype(int).transpose(2, 0, 1))].astype(int) - 103
    cars, people, folder = 69, [], Path(folder)
    extent = [0, 0, 0, 0]
    wide = lambda box, at: [min(extent[0], box[0] + at[0]), min(extent[1], box[1] + at[1]), max(extent[2], box[0] + box[2] + at[0]), max(extent[3], box[1] + box[3] + at[1])]
    boxes = []
    with np.load(folder / "people.npz") as z:
        for who in WHO:
            for pose in NIKO if who == "player" else DRIVER:
                p = z["%s_%s" % (who, pose)]
                solid = p[:, :, 3] == 1
                idx = np.where(solid, near(borough.sharpen(p[:, :, :3] / 255.0, solid)), np.where(p[:, :, 3] == 2, SHADOW, 0))
                blob, box = picture(idx, np.zeros(idx.shape, bool), z["%s_%s_at" % (who, pose)])
                people.append(blob); boxes.append((pose, box))
    table, out = [], bytearray(4 * (cars + len(people)))
    order = [s["id"] for s in borough.slots] + [m["id"] for m in borough.models]      # the game's order is not that of the files
    assert len(order) == cars
    for c in order:
        out += bytes(-len(out) % 4)
        table.append(len(out))
        with np.load(folder / ("%02d.npz" % c)) as z:
            blobs = []
            for name in ("seat", "door1", "door2", "door3"):
                p = z[name]
                tag, solid = p[:, :, 3], p[:, :, 4] == 1
                if c < 40: tag = np.array([0, 1, 0, 0, 5] + [0] * 251, np.uint8)[tag]
                tag = borough.two_tone(tag, p, c)
                paint = solid & ((tag >= 1) & (tag <= 3))                # borough.py TAGS
                idx = near(borough.sharpen(p[:, :, :3] / 255.0, solid), paints) + 103
                idx = np.where(solid, borough.calm(idx, paint) - 103, 0)
                blob, box = picture(idx, paint, z[name + "_pivot"])
                blobs.append(blob); extent = wide(box, (0, 0))
            stand, sit = z["stand"], z["sit"]
            for pose, box in boxes: extent = wide(box, sit if pose in ("lower", "sit", "ride", "drive", "dragged") else stand)
        at, head = 14, b""
        for b in blobs: head += at.to_bytes(2, "little"); at += len(b)
        out += head + bytes(int(v) & 255 for v in (*stand, *sit, round(((DOORS[c][0] + DOORS[c][1]) / 2 - 0.1) * 16), 0)) + b"".join(blobs)
    for b in people:
        out += bytes(-len(out) % 2)
        table.append(len(out)); out += b
    out += bytes(-len(out) % 4)
    out[: 4 * len(table)] = np.array(table, "<u4").tobytes()
    words = np.frombuffer(bytes(out), "<u4")
    assert not (words == 0x04000800).any(), "the doors spell the EWRAM timing register"
    Path(dst).write_bytes(out)
    n = {p: i for i, p in enumerate(NIKO)}
    text = "/* tools/pack_doors.py */\n#define DOOR_NIKO %d\n#define DOOR_DRIVER %d\n" % (cars, cars + len(NIKO))
    text += "enum { " + ", ".join("NIKO_%s" % p.upper() for p in NIKO) + " };\nenum { " + ", ".join("DRIVER_%s" % p.upper() for p in DRIVER) + ", DRIVER_POSES };\n"
    Path(header).write_text(text)
    import zlib
    x, y, w, h = sprite_lods.KIT
    assert extent[0] >= x and extent[1] >= y and extent[2] <= x + w and extent[3] <= y + h, extent
    print("doors: %d bytes (%d with zlib), all pictures within" % (len(out), len(zlib.compress(bytes(out), 9))), extent)


if __name__ == "__main__":
    main(*sys.argv[1:])
