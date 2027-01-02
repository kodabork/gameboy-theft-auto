"""Pack the pre-rendered views of all 69 cars (tools/bake_fleet.py) into the game's sprite format.

Every car takes exactly the same steps, so they look like one set: the same light sharpening, the same
match to the shared sprite palette, the same clean-up of stray pixels, the same plates and shadows.
Cars 1-39 are read from art/fleet/views, 40-69 from art/borough. The sprite palette and every other sprite
come from the base build (build/base)."""

from pathlib import Path
import json, os, re, struct
import numpy as np
import car_pack
import chase_views
import car_camera
import fleet
import sprite_lods
import pack_masks
from share_columns import compact
from scipy import ndimage

folder = Path("art/borough")
first = Path("art/fleet/views")
models = json.loads((folder / "catalog.json").read_text())
slots = fleet.load("art/fleet")["slots"]
SHARP = float(os.environ.get("SHARP_CAR", "0.30"))

# Height of the rear plate's centre above ground, in metres, by vehicle id. Cars that are missing keep
# their own plate, badge, spare wheel or exhausts.
PLATES = {
    1: 0.68, 2: 0.52, 3: 0.69, 7: 0.52, 8: 0.65, 9: 0.64, 10: 0.48, 11: 0.51, 12: 0.50, 13: 0.57, 14: 0.56,
    15: 0.55, 16: 0.50, 17: 0.51, 18: 0.48, 19: 0.43, 20: 0.43, 21: 0.45, 22: 0.44, 24: 0.50, 25: 0.51,
    26: 0.49, 27: 0.46, 28: 0.49, 29: 0.48, 30: 0.66, 31: 0.63, 32: 0.65, 33: 0.59, 34: 0.70, 35: 0.48,
    36: 0.62, 39: 0.62,
    40: 0.55, 41: 0.64, 43: 0.59, 44: 0.53, 45: 0.89, 46: 0.40, 47: 0.66, 48: 0.63, 49: 0.82, 50: 0.55,
    51: 0.70, 52: 0.48, 53: 0.46, 54: 0.69, 56: 0.48, 57: 0.64, 60: 0.46, 61: 0.76, 62: 0.48, 63: 0.49,
    64: 0.50, 65: 0.62, 66: 0.48, 67: 0.66, 68: 0.53, 69: 0.47,
}


# ------------------------------------------------------------------ the shared palette
def lab(c):
    c = np.clip(c, 0, 1)
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    m = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]])
    x = c @ m.T / np.array((0.9505, 1.0, 1.089))
    f = np.where(x > 0.008856, np.cbrt(x), 7.787 * x + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


CAR_RICH = 0.8                                        # lookup's rich for cars, here and in pack_doors.py


def lookup(pal, more=0.0):
    """nearest palette entry for every colour, 6 bits a channel. A wrong hue costs three times as much as a
    wrong brightness and a wrong saturation less, so a panel that gets darker stays in its own ramp.
    Greys only ever become greys. more: what losing saturation costs a strong colour on top (cars, v3.21: the shaded
    side of the blue bus came out slate grey, that of the orange van brown)."""
    P = lab(pal / 31.0)
    chroma = np.hypot(P[:, 1], P[:, 2])
    grid = np.stack(np.meshgrid(*[np.arange(64)] * 3, indexing="ij"), -1).reshape(-1, 3)
    out = np.empty(len(grid), np.uint8)
    for k in range(0, len(grid), 16384):
        q = lab((grid[k : k + 16384] + 0.5) / 64)
        c = np.hypot(q[:, 1], q[:, 2])
        light = (q[:, None, 0] - P[None, :, 0]) ** 2
        loss = c[:, None] - chroma[None]
        rich = loss ** 2
        hue = np.maximum(((q[:, None, 1:] - P[None, :, 1:]) ** 2).sum(-1) - rich, 0)
        keep = 0.6 + more * np.clip((c - 12) / 12, 0, 1)[:, None] * (loss > 0)
        d = light + keep * rich + 3 * hue + 400.0 * ((c < 5)[:, None] & (chroma > 7.5)[None])
        out[k : k + 16384] = 104 + d.argmin(1)
    return out.reshape(64, 64, 64)


def sharpen(rgb, solid):
    """an unsharp mask on brightness, inside the silhouette: panel gaps and window frames stay crisp"""
    l = rgb.mean(-1) * solid
    P, Q = np.pad(l, 1), np.pad(solid.astype(float), 1)
    h, w = solid.shape
    W = ((1, 2, 1), (2, 4, 2), (1, 2, 1))
    s = sum(W[i][j] * P[i : i + h, j : j + w] for i in range(3) for j in range(3))
    n = sum(W[i][j] * Q[i : i + h, j : j + w] for i in range(3) for j in range(3))
    g = np.clip((l + SHARP * (l - s / np.maximum(n, 1))) / np.maximum(l, 0.02), 0.6, 1.4)
    return np.clip(rgb * g[..., None], 0, 1)


def calm(idx, paint):
    """a lone pixel inside the paint takes the colour that three of its four neighbours share"""
    p = np.pad(idx, 1)
    q = np.pad(paint, 1)
    near = np.stack([p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]])
    inside = q[:-2, 1:-1] & q[2:, 1:-1] & q[1:-1, :-2] & q[1:-1, 2:] & paint
    out = idx.copy()
    for a in near:
        same = (near == a).sum(0) >= 3
        out = np.where(inside & same, a, out)
    return out


# ------------------------------------------------------------------ lamps (v3.16)
# A lamp lights up in its own shape: render.c car_lamps changes the colours of its pixels. Three shades of a tail lamp
# that is off; render.c has the three that take their place (lamp_run, lamp_brake).
TAIL_OFF = (203, 156, 213)
LAMP_LEVELS = 3                                       # the farthest level has dots (game.c car_lights)


def patches(lamp, solid, level):
    """the lamps of a view as patches: kind, first column, top row, and (rows down to it, rows) for each column"""
    out = []
    least = (5, 4, 3)[level]
    for kind in 1, 2:
        on = (lamp == kind) & solid
        q = np.pad(on, 2)                                 # holes and ragged edges
        cross = lambda a, f: f.reduce([a, np.roll(a, 1, 0), np.roll(a, -1, 0), np.roll(a, 1, 1), np.roll(a, -1, 1)])
        on = on | (cross(cross(q, np.logical_or), np.logical_and)[2:-2, 2:-2] & solid)
        parts, n = ndimage.label(on, np.ones((3, 3)))
        for k in range(1, n + 1):
            part = parts == k
            if part.sum() < least:
                continue
            run = []
            for x in np.nonzero(part.any(0))[0]:
                ys = np.nonzero(part[:, x])[0]
                cut = np.split(ys, np.nonzero(np.diff(ys) > 1)[0] + 1)
                best = max(cut, key=len)
                for a in range(0, len(best), 15):
                    run.append((int(x), int(best[a]), len(best[a : a + 15])))
            while run:                                    # columns side by side whose tops lie within 15 rows
                x0 = run[0][0]
                take, x, lo, hi = [], x0, 255, 0
                for r in list(run):
                    if r[0] == x and max(hi, r[1]) - min(lo, r[1]) <= 15:
                        take.append(r)
                        run.remove(r)
                        lo, hi, x = min(lo, r[1]), max(hi, r[1]), x + 1
                out.append((kind, x0, lo, [(t - lo, m) for _, t, m in take]))
    return out


def lamp_bytes(found):
    data = bytearray()
    for kind, x0, top, columns in found:
        data += bytes((kind, x0, top, len(columns))) + bytes(t << 4 | m for t, m in columns)
    return bytes(data + b"\0")


def dots(lamp, solid, ox, oy, upx):
    """the lamps of a far view for game.c car_lights: two tail lamps, two headlamps, each so far right and so high (1/16 m, -128: none)"""
    out = []
    for kind in 1, 2:
        parts, n = ndimage.label((lamp == kind) & solid, np.ones((3, 3)))
        found = sorted(((int((parts == k).sum()), k) for k in range(1, n + 1)), reverse=True)
        at = []
        for area, k in found[:2]:
            if area < 2 or area * 4 < found[0][0]:
                continue
            ys, xs = np.nonzero(parts == k)
            if len(found) < 2 and np.ptp(xs) + 1 > lamp.shape[1] * 0.5:   # one band across the tail: its ends
                at += [(xs.min() + 1, ys.mean()), (xs.max() - 1, ys.mean())]
            else:
                at.append((xs.mean(), ys.mean()))
        for x, y in at[:2]:
            out += [round((x + 0.5 + ox) * upx / 256), round(-(y + 0.5 + oy) * upx / 256)]
        out += [-128, 0] * (2 - len(at[:2]))
    assert all(-128 <= v < 128 for v in out)
    return out


far_dots = []


def two_tone(tag, pixels, num):
    """the bus keeps its white top and bumpers whatever the garage paints it"""
    if num != 7:
        return tag
    c = pixels[:, :, :3].astype(int)
    return np.where((tag == 1) & (c.max(2) - c.min(2) < 24), 0, tag).astype(np.uint8)


def view(views, level, i, num, length, tall):
    key = f"v{level}_{i}"
    pixels = views[key]
    tag, mask = pixels[:, :, 3].copy(), pixels[:, :, 4]
    ox, oy, upx = map(int, views[key + "_pivot"])
    if num < 40:                       # part numbers to the garage's tags: 1 paint, 4 hub, 5 rim
        tag = np.array([0, 1, 0, 0, 5] + [0] * 251, np.uint8)[tag]
    tag = two_tone(tag, pixels, num)
    solid = mask == 1
    rgb = sharpen(pixels[:, :, :3] / 255.0, solid)
    idx = lut[tuple(np.minimum(rgb * 64, 63).astype(int).transpose(2, 0, 1))]
    idx = calm(idx, solid & (tag == 1))
    found = patches(pixels[:, :, 5], solid, level) if level < LAMP_LEVELS else []
    if level == LAMP_LEVELS:
        far_dots.append(dots(pixels[:, :, 5], solid, ox, oy, upx))
    for kind, x0, top, columns in found:
        spots = [(y, x0 + k) for k, (t, m) in enumerate(columns) for y in range(top + t, top + t + m)]
        light = np.array([rgb[y, x].mean() for y, x in spots])
        for (y, x), l in zip(spots, light / max(np.median(light), 0.01)):
            tag[y, x] = 0
            if kind == 1:
                idx[y, x] = TAIL_OFF[0 if l < 0.88 else 2 if l > 1.1 else 1]
    height = PLATES.get(num, 0)
    if height and level < 2 and i <= 10:
        # Drawn at sprite resolution so that the border survives.
        yaw = i * np.pi / 32
        scale = 4096 / upx
        along = 0.481 * length
        far, high = car_camera.CAMERA[level]                            # as in bake_fleet.py render()
        far += car_camera.stand_back(length, tall)
        near = far / (far - along * np.cos(yaw))
        u = round(along * np.sin(yaw) * near * scale - ox)
        v = round(((high - height) * near - high) * scale - oy)
        half = max(1, round(0.169 * scale * near * np.cos(yaw)))
        for y in range(max(v - 2, 0), min(v + 2, len(mask))):
            for x in range(max(u - half - 1, 0), min(u + half + 1, mask.shape[1])):
                if solid[y, x]:
                    edge = y in (v - 2, v + 1) or x in (u - half - 1, u + half)
                    idx[y, x] = PLATE[0 if edge else 1]
                    tag[y, x] = 0
    idx[mask == 0] = 0
    idx[mask == 2] = 223
    tag[~solid] = 0
    lamps_found.append(lamp_bytes(found))
    return idx, tag, ox, oy, upx


lamps_found = []                                      # of each view, in the order of the pictures
TAGS = (0, 1, 1, 1, 4, 5)


def store(frame, number):
    img, tags, x0, y0, upx = frame
    h, w = img.shape
    assert h <= 255 and w <= 255 and max(-x0, x0 + w) * upx < 64 * 256                   # scene.s .Lnarrow: shown up to 4 m beside the picture
    cols = bytearray()
    mask = bytearray()
    # Equal and overlapping columns (pixel and material alike) are stored once, except in the packed views
    # (car_pack.py): there the packing finds them, and the columns simply follow each other.
    spans = []
    for x in range(w):
        ys = np.nonzero(img[:, max(x - 2, 0) : x + 3])[0]
        t, e = (ys.min(), ys.max() + 1) if len(ys) else (0, 0)
        pair = np.stack((img[t:e, x], tags[t:e, x]), 1).astype("u1").tobytes()
        spans.append((t, e, pair))
    if car_pack.packed(number):
        blob = b"".join(p for t, e, p in spans)
        rel = 0
        for t, e, pair in spans:
            cols.extend(struct.pack("<HBB", rel, t, e))
            rel += e - t
    else:
        blob, offset = compact([p for t, e, p in spans if e > t], 2)
        for t, e, pair in spans:
            cols.extend(struct.pack("<HBB", offset[pair] if e > t else 0, t, e))
    pixels = blob[::2]
    # The garage paints tags 1 to 3 alike, and leaves transparent pixels and the shadow alone whatever their
    # tag: those carry on the tag before them (v2.37).
    last = 0
    for colour, tag in zip(pixels, blob[1::2]):
        tag = TAGS[tag]
        if colour in (0, 223):
            tag = last
        last = tag
        mask.append(tag)
    assert len(pixels) < 32000
    table = len(pack)
    pack.extend(struct.pack("<I", table + 4 + 4 * w) + cols + pixels + bytes(8))
    pack.extend(bytes(-len(pack) % 4))
    masks.append((pixels, bytes(mask)))
    return table, "  {%d,%d,%d,%d,%d,0}," % (w, h, x0, y0, upx)


def paint_ramps(rgb):
    """The garage's shared paint ramps and satin, alloy and bronze finishes: the shaded value of the original
    pixel selects the tone, so panel light and reflections stay."""
    out = bytearray()
    for target in [(215, 43, 40), (45, 92, 219), (237, 170, 38), (34, 142, 83), (44, 48, 58), (228, 231, 230),
                   (50, 142, 163), (224, 96, 39), (90, 96, 108), (208, 216, 226), (195, 134, 54)]:
        ramp = np.arange(256, dtype=np.uint8)
        shade = np.clip(0.27 + rgb @ [0.30, 0.59, 0.11] / 183, 0.26, 1.23)
        col = np.minimum(248, shade[:, None] * target)
        ramp[104:223] = 104 + ((col[:, None] - rgb) ** 2).sum(-1).argmin(-1)
        out.extend(ramp.tobytes())
    return out


def put(path, content):
    path = Path(path)
    if not path.exists() or path.read_bytes() != content:
        path.write_bytes(content)


if __name__ == "__main__":
    base = Path("build/base")
    src = (base / "assets.c").read_text()
    header = (base / "assets.h").read_text()
    old = int(re.search(r"#define SPR_NFRAMES (\d+)", header)[1])
    assert len(slots) == 39 and len(models) == 30
    count = 100 * len(models)
    cars = 3900 + count
    total = old + count
    assert total <= 16384
    for field in ("name", "path", "sha256"):
        assert len({m[field] for m in models}) == len(models)
    original = Path("art/fleet/CREDITS.md").read_text()
    assert all(Path(m["path"]).stem not in original for m in models)

    pal = np.array(list(map(int, re.findall(r"\d+", src.split("spr_palette")[1].split("};")[0].split("{")[1]))))
    pal = (pal[:, None] >> np.array([0, 5, 10])) & 31
    lut = lookup(pal[:-1], CAR_RICH)
    PLATE = [int(lut[tuple(np.array(c) >> 2)]) for c in ((42, 43, 48), (211, 198, 153))]

    # A table for all frames; the base build's sprites after its own 3900 car frames; then every car.
    given = (base / "sprpack.bin").read_bytes()
    tables = struct.unpack_from(f"<{old}I", given)[3900:]
    start = tables[0]
    pack = bytearray(4 * total)
    shift = len(pack) - start
    # Skip the pixel offsets of the base cars: only the column tables and pixels of the others are copied.
    pack.extend(given[start:])
    for t in dict.fromkeys(tables):
        struct.pack_into("<I", pack, t + shift, struct.unpack_from("<I", given, t)[0] + shift)
    struct.pack_into(f"<{len(tables)}I", pack, 4 * cars, *[t + shift for t in tables])
    pack.extend(bytes(-len(pack) % 4))
    mods, masks = bytearray(4 * cars) + paint_ramps(pal[:-1] * 8), []

    lamp = json.loads((folder / "lamps.json").read_text()) if (folder / "lamps.json").exists() else {}
    desc, dims, lamps, names, handling, ids = [], [], [], [], [], []

    def add(num, length, tall, where):
        with np.load(where) as atlas:
            for level, angles in enumerate(fleet.CAR_ANGLES):
                for i in range(angles // 2 + 1):
                    table, line = store(view(atlas, level, i, num, length, tall), len(desc))
                    struct.pack_into("<I", pack, 4 * len(desc), table)
                    desc.append(line)

    for slot in slots:
        add(slot["id"], slot["dims_m"][2], slot["dims_m"][1], first / ("%02d.npz" % slot["id"]))
        lamps.append(lamp.get(str(slot["id"]), fleet.lamps(slot)))
        dims.append(fleet.dims(slot))
    for m, model in enumerate(models):
        assert model["id"] == 40 + m
        name, top = model["name"], model["speed"]
        L, W, H, wb = model["size"]
        B = 0.50 * H + 0.16
        token = "CAR_" + re.sub("[^A-Z0-9]+", "_", name.upper())
        ids.append("#define %s %d" % (token, 3900 + 100 * m))
        dims.append((round((L - 0.1) * 8), round(W * 8)))
        lamps.append(lamp.get(str(model["id"]), (round((B - 0.23) * 16), round((B - 0.19) * 16), round(W * 5.5), round(W * 5.5), round(H * 16))))
        names.append('"' + model["garage"] + '"')  # made-up; "name" only makes the CAR_ token
        mass = round(L * W * H * 1.34)
        grip = 12 if top >= 60 else 9 if H > 1.6 else 10
        handling.append(
            (
                top,
                round(3 * top - 53),
                round(top / 2),
                grip,
                grip - 3,
                round(wb * 17),
                13 + mass // 5,
                mass,
            )
        )
        add(model["id"], L, H, folder / f"{model['id']}.npz")
    assert len(desc) == cars
    # the garage's masks: a table of guesses per car after the ramps, then the views
    sets = [pack_masks.pack(masks[i : i + 100]) for i in range(0, cars, 100)]
    for table, _ in sets:
        mods.extend(table)
    # where the lamps are (render.c car_lamps): after the guesses the place of: a word per car, two bytes per view
    at = len(mods)
    assert at == 4 * cars + 11 * 256 + 120 * (cars // 100) and at % 4 == 0
    mods.extend(bytes(4))
    def clean(block):
        return not any(block[k : k + 4] == b"\x00\x08\x00\x04" for k in range(0, len(block), 4))
    table, blob = bytearray(cars // 100 * 4 + cars * 2), bytearray()
    for car in range(cars // 100):
        begin, have = len(table) + len(blob), {}
        struct.pack_into("<I", table, 4 * car, begin)
        for i in range(100):
            data = lamps_found[100 * car + i]
            if data not in have:
                have[data] = len(table) + len(blob) - begin
                blob.extend(data)
        for i in range(100):
            struct.pack_into("<H", table, cars // 100 * 4 + 2 * (100 * car + i), have[lamps_found[100 * car + i]])
    struct.pack_into("<I", mods, at, len(mods))
    print("Lamps: %d bytes" % (len(table) + len(blob)))
    assert clean(table + blob), "the lamps spell the EWRAM timing register"
    mods.extend(table + blob)
    mods.extend(bytes(-len(mods) % 4))
    for i, stream in enumerate(m for _, streams in sets for m in streams):
        mods.extend(bytes(len(mods) % 2))
        # build.sh's crash guard refuses any aligned word 0x04000800: a view that spells it by chance moves 2 bytes
        for shift in 0, 2:
            data = bytes((len(mods) + shift) % 4) + stream
            if not any(data[k : k + 4] == b"\x00\x08\x00\x04" for k in range(0, len(data), 4)):
                break
        else:
            raise SystemExit("mask %d spells the EWRAM timing register either way" % i)
        mods.extend(bytes(shift))
        struct.pack_into("<I", mods, 4 * i, len(mods))
        mods.extend(stream)
    lines = src.splitlines()
    assert lines[2].startswith("const SprFrame spr_frames")
    lines[3:3903] = desc
    src = "\n".join(lines) + "\n"
    src = src.replace("spr_frames[%d]" % old, "spr_frames[%d]" % total)
    for table, rows in [("car_lamps", lamps), ("car_dims", dims)]:
        src = src.replace(table + "[39]", table + "[69]")
        at = src.index("{", src.index(table)) + 1
        end = src.index("};", at)
        src = src[:at] + "\n  " + "".join("{" + ",".join(map(str, row)) + "}," for row in rows) + "\n" + src[end:]
    header = re.sub(
        r"(#define \w+ )(\d+)",
        lambda m: m[1] + str(int(m[2]) + count) if int(m[2]) >= 3900 else m[0],
        header,
    )
    header = header.replace("CAR_NSETS 39", "CAR_NSETS 69").replace(
        "#define PED_PLAYER", "\n".join(ids) + "\n#define PED_PLAYER"
    )
    chase_views.generate(src, pack, "build/chase.bin", lamps_found)
    finished = car_pack.repack(pack, total, cars)
    head, rows = src.split("const SprFrame spr_frames[%d] = {\n" % total, 1)
    rows, tail = rows.split("\n};", 1)
    finished, rows, fine = sprite_lods.append(finished, rows.split("\n"), header, pal[:-1], lut)
    header = re.sub(r"(#define SPR_NFRAMES \d+\n)", r"\g<1>#define SPR_FINE_PEOPLE %d\n#define SPR_RECORDS %d\n" % (fine or len(rows), len(rows)), header)
    src = head + "const SprFrame spr_frames[%d] = {\n" % len(rows) + "\n".join(rows) + "\n};" + tail
    put("src/assets.c", src.encode())
    put("src/assets.h", header.encode())
    put(
        "src/borough.inc",
        (
            "".join(
                "VEHICLE(%s,%s,%s)\n" % (line.split()[1], name, ",".join(map(str, row)))
                for line, name, row in zip(ids, names, handling)
            )
        ).encode(),
    )
    rows = ["{" + ",".join("{%s}" % ",".join(map(str, d)) for d in far_dots[i : i + 17]) + "}," for i in range(0, len(far_dots), 17)]
    put("src/car_dots.h", ("/* tools/borough.py: where the lamps are in the farthest pictures of each car (game.c car_lights) */\n"
        "static const s8 car_dots[CAR_NSETS][17][8] = {\n" + "\n".join(rows) + "\n};\n").encode())
    put("build/sprpack.bin", finished)
    put("build/mods.bin", mods)
