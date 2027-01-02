"""Sizes of the same sprite (v2.39). The renderer (blit, render.c) picks one by how big it is on screen:
a finer picture when the sprite is stretched, an averaged half or quarter size when it is shrunk (reading every
second or third pixel of the full one made far trees, lamps and cars speckle and crawl).

They are extra records behind the SPR_NFRAMES numbered ones, so they use no frame numbers. A record's `off` links
them: low half = finer version, high half = coarser version, as record number - SPR_NFRAMES + 1 (0 = none).
borough.py calls append() on the finished pack. build/base/near_*.npz hold the finer pictures: NAME_i (rows x
columns, palette index, 0 clear) and NAME_i_at (x, y, units a pixel)."""
import os
import re
import struct
from pathlib import Path

import numpy as np

import car_pack
from share_columns import compact

SHADOW = 223
PARTS = -100, -100, 200, 150    # what hangs from a wrecked car (src/loose.inc)
KIT = -80, -64, 88, 90          # pack_doors.py prints how far its pictures reach


def image(pack, frame, w, h):
    cols, pixels = car_pack.view(pack, frame, w)
    a = np.zeros((h, w), np.uint8)
    for x, (r, t, e) in enumerate(cols):
        if e > t:
            a[t:e, x] = np.frombuffer(pixels, np.uint8, e - t, r)
    return a


def half(img, ox, oy, upx, pal, lut, keep):
    """2 x 2 pixels to one. The grid goes through the sprite's anchor, or one pixel beside it when that keeps the
    sprite's area better (a pole two pixels wide must become one block wide, not straddle two)."""
    area = ((img != 0) & (img != SHADOW)).sum()
    best = None
    for px in (ox % 2, 1 - ox % 2):
        got = halved(img, ox, oy, upx, pal, lut, keep, px)
        miss = abs(4 * int(((got[0] != 0) & (got[0] != SHADOW)).sum()) - int(area))
        if best is None or miss < 0.9 * best[0]:
            best = miss, got
    return best[1]


def halved(img, ox, oy, upx, pal, lut, keep, px):
    py = oy % 2
    h, w = img.shape
    a = np.zeros((-(-(h + py) // 2) * 2, -(-(w + px) // 2) * 2), np.uint8)
    a[py : py + h, px : px + w] = img
    b = a.reshape(a.shape[0] // 2, 2, a.shape[1] // 2, 2).transpose(0, 2, 1, 3).reshape(a.shape[0] // 2, -1, 4)
    solid = (b != 0) & (b != SHADOW)
    n = solid.sum(-1)
    rgb = (pal[b] * solid[..., None]).sum(2) / np.maximum(n, 1)[..., None]
    out = lut[tuple(np.minimum(rgb * 64, 63).astype(int).transpose(2, 0, 1))]
    # `keep` of the four must be solid: 3 keeps the outline's size, 2 keeps thin poles whole
    out = np.where(n >= keep, out, np.where((b == SHADOW).sum(-1) + n >= 2, np.where((b == SHADOW).any(-1), SHADOW, 0), 0))
    ys, xs = np.nonzero(out)
    y, x = ys.min(), xs.min()
    return out[y : ys.max() + 1, x : xs.max() + 1].astype(np.uint8), (ox - px) // 2 + int(x), (oy - py) // 2 + int(y), upx * 2


def record(img, packed=False):
    """a pack block: columns and pixels, or a packed stream. As make_pack.py: rows cover both neighbours."""
    h, w = img.shape
    assert h <= 255 and w <= 255, img.shape
    spans = []
    for x in range(w):
        ys = np.nonzero(img[:, max(x - 1, 0) : x + 2])[0]
        t, e = (int(ys.min()), int(ys.max()) + 1) if len(ys) else (255, 0)
        spans.append((t, e, img[t:e, x].tobytes() if e > t else b""))
    if packed:
        return None, car_pack.stream([(t, e) if e > t else (0, 0) for t, e, p in spans], b"".join(p for _, _, p in spans))
    blob, at = compact([p for t, e, p in spans if e > t], 1)
    return b"".join(struct.pack("<HBB", at[p] if e > t else 0, t, e) for t, e, p in spans), bytes(blob)


# how often a sprite is halved, and how many of four pixels keep one solid (thin poles: 2)
FAR = [("TREE", 1, 3, 3), ("LAMP", 8, 3, 2), ("PROP_TLIGHT", 8, 3, 2), ("PROP_STREETTREE", 1, 3, 3), ("PROP_WATERTOWER", 1, 3, 2),
       ("PROP_HYDRANT", 1, 1, 3), ("PROP_TRASH", 1, 1, 3), ("ST_UTIL", 1, 2, 3), ("ST_BAGS", 1, 1, 3), ("ST_BENCH", 5, 2, 2),
       ("ST_MAIL", 5, 2, 3), ("ST_NEWS", 5, 2, 3), ("ST_PLANTER", 3, 2, 3), ("ST_BUSH", 1, 2, 3), ("ST_FLOWER", 1, 2, 3),
       ("ST_PICNIC", 3, 2, 2), ("ST_GUARD", 3, 2, 2), ("ST_UMBRELLA", 1, 2, 2), ("ST_UMBRELLA1", 1, 2, 2), ("ST_UMBRELLA2", 1, 2, 2),
       ("CAT_TABBY", 40, 1, 2), ("CAT_BLACK", 40, 1, 2), ("CAT_GREY", 40, 1, 2)]


def append(pack, lines, header, pal, lut):
    """pack: the finished sprite pack; lines: the frame table's rows. Returns both with the extra records, and the first of people's."""
    number = lambda name: int(re.search(r"#define %s (\d+)" % name, header)[1])
    count = len(lines)
    rows = [list(map(int, re.findall(r"-?\d+", l))) for l in lines]
    for r in rows:
        r[5] = 0
    fine = 0
    extra, size = [], {"near": 0, "people": 0, "far": 0}

    def add(img, ox, oy, upx, kind, packed=False):
        assert -128 <= ox and max(-ox, ox + img.shape[1]) * upx <= 60 * 256, (kind, ox, img.shape, upx)
        rows.append([img.shape[1], img.shape[0], ox, oy, upx, 0])
        extra.append(record(img, packed))
        size[kind] += len(extra[-1][0] or b"") + len(extra[-1][1]) + 20
        assert len(extra) < 65535
        assert upx < 512 or upx % (1 << max(0, upx.bit_length() - 9)) == 0, upx       # render.c upx_div halves these
        return len(extra)

    colours = np.zeros((256, 3))
    colours[104 : 104 + len(pal)] = pal / 31.0
    if os.environ.get("LOD_FAR", "1") != "0":
        jobs = [(number(n) + i, k, keep) for n, views, k, keep in FAR for i in range(views)]
        jobs += [(100 * c + i, 1, 3) for c in range(number("CAR_NSETS")) for i in range(83, 100)]
        jobs += [(number("CAR_WRECK") + i, 1, 3) for i in range(83, 100)]
        for frame, times, keep in jobs:
            w, h, ox, oy, upx, _ = rows[frame]
            img, last = image(pack, frame, w, h), rows[frame]
            for _ in range(times):
                img, ox, oy, upx = half(img, ox, oy, upx, colours, lut, keep)
                last[5] |= add(img, ox, oy, upx, "far") << 16
                last = rows[-1]
    if os.environ.get("LOD_NEAR", "1") != "0":
        for path in sorted(Path("build/base").glob("near_*.npz")):
            with np.load(path) as z:
                if "people" in path.name:         # SPR_FINE_PEOPLE.. in assets.h: 37 poses x 9 views x 12 people, in order
                    fine = count + len(extra)
                for key in z.files:
                    if key.endswith("_at"):
                        continue
                    name, i = key.rsplit("_", 1)
                    frame = number(name) + int(i)
                    ox, oy, upx = map(int, z[key + "_at"])
                    assert upx < rows[frame][4], key
                    people = "people" in path.name         # packed: only the one or two beside the camera are unpacked
                    rows[frame][5] |= add(z[key], ox, oy, upx, "people" if people else "near", people or "legs" in path.name)
    # the last record: an empty picture with room for an open car door and whoever gets in (v3.18, render.c door_compose: its columns are put together in EWRAM)
    for x, y, w, h in (PARTS, KIT):
        rows.append([w, h, x, y, 139, 0])
        extra.append(record(np.zeros((h, w), np.uint8)))
    # a longer offset table moves everything behind it
    shift = 4 * len(extra)
    tables = struct.unpack_from("<%dI" % count, pack)
    out = bytearray(pack[: 4 * count]) + bytes(shift) + pack[4 * count :]
    for t in set(tables):
        struct.pack_into("<I", out, t + shift, struct.unpack_from("<I", pack, t)[0] + shift)
    struct.pack_into("<%dI" % count, out, 0, *[t + shift for t in tables])
    for i, (cols, pixels) in enumerate(extra):
        out += bytes(-len(out) % 4)
        struct.pack_into("<I", out, 4 * (count + i), len(out))
        if cols is None:
            out += struct.pack("<I", (len(out) + 4) | 1 << 31) + pixels
        else:
            out += struct.pack("<I", len(out) + 4 + len(cols)) + cols + pixels
    out += bytes(8 + -len(out) % 4)
    print("sizes: %d extra records," % len(extra), ", ".join("%s %d bytes" % i for i in size.items()))
    return out, ["  {%d,%d,%d,%d,%d,%d}," % tuple(r) for r in rows], fine
