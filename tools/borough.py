"""Pack licensed, pre-rendered vehicle views into the existing game sprite format."""

from pathlib import Path
import json, re, struct
import numpy as np
from PIL import Image
from pack_masks import compress

folder = Path("art/borough")
models = json.loads((folder / "catalog.json").read_text())


# Rear plate centre above ground, in metres, measured on the normalized meshes.
# A zero leaves the original textured plate or engine/exhaust assembly intact.
PLATES = (
    0.55,
    0.58,
    0,
    0.51,
    0.53,
    0.89,
    0.40,
    0.66,
    0.63,
    0.62,
    0.55,
    0.59,
    0.48,
    0.46,
    0.69,
    0,
    0.48,
    0.64,
    0,
    0,
    0.46,
    0.69,
    0.48,
    0.49,
    0.50,
    0.62,
    0.44,
    0.64,
    0.47,
    0.47,
)


def view(views, n, i, model):
    key = f"v{n}_{i}"
    pixels = views[key]
    tag, mask = pixels[:, :, 3], pixels[:, :, 4]
    ox, oy, upx = map(int, views[key + "_pivot"])
    height = PLATES[model["id"] - 40]
    if height and n == 16 and i <= 5:
        # Resample at sprite resolution so the border survives palette quantization.
        yaw = i * np.pi / n
        scale = 4096 / upx
        along = 0.481 * model["size"][0]
        u = round(along * np.sin(yaw) * scale - ox)
        v = round(
            (
                along * np.cos(yaw) * np.sin(np.radians(13))
                - height * np.cos(np.radians(13))
            )
            * scale
            - oy
        )
        half = max(1, round(0.169 * scale * np.cos(yaw)))
        for y in range(v - 2, v + 2):
            for x in range(u - half - 1, u + half + 1):
                if not (
                    0 <= x < mask.shape[1]
                    and 0 <= y < mask.shape[0]
                    and mask[y, x] == 1
                ):
                    continue
                edge = y in (v - 2, v + 1) or x in (u - half - 1, u + half)
                pixels[y, x, :3] = [42, 43, 48] if edge else [211, 198, 153]
                tag[y, x] = 0
    idx = lut[tuple((pixels[:, :, :3] >> 3).transpose(2, 0, 1))]
    idx[mask == 0] = 0
    idx[mask == 2] = 223
    return idx, tag, ox, oy, upx


def store(frame):
    img, tags, x0, y0, upx = frame
    h, w = img.shape
    assert h <= 79 and max(-x0, x0 + w) * upx <= 60 * 256
    cols = bytearray()
    pixels = bytearray()
    runs = bytearray()
    for x in range(w):
        ys = np.nonzero(img[:, max(x - 2, 0) : x + 3])[0]
        t, e = (ys.min(), ys.max() + 1) if len(ys) else (0, 0)
        cols.extend(struct.pack("<HBB", len(pixels), t, e))
        pixels.extend(img[t:e, x].tobytes())
        for tag in tags[t:e, x].tolist():
            if runs and runs[-1] >> 5 == tag and runs[-1] & 31 != 31:
                runs[-1] += 1
            else:
                runs.append(tag << 5)
    assert len(runs) <= 2048 and len(pixels) < 15000
    table = len(pack)
    pack.extend(struct.pack("<I", table + 4 + 4 * w) + cols + pixels + bytes(8))
    pack.extend(bytes(-len(pack) % 4))
    mask = len(mods)
    mods.extend(struct.pack("<HH", len(runs), 0) + compress(runs))
    mods.extend(bytes(len(mods) % 2))
    desc = "  {%d,%d,%d,%d,%d,0}," % (w, h, x0, y0, upx)
    return table, mask, desc


def relocate(data, n, extra):
    # Make room for the additional 100 frame references per model.
    dst = bytearray(data[: 3900 * 4] + bytes(extra) + data[3900 * 4 :])
    addresses = np.frombuffer(dst, "<u4", n, 0)
    addresses[addresses != 0] += extra
    return dst


def put(path, content):
    path = Path(path)
    if not path.exists() or path.read_bytes() != content:
        path.write_bytes(content)


if __name__ == "__main__":
    base = Path("build/base")
    src = (base / "assets.c").read_text()
    header = (base / "assets.h").read_text()
    old = int(re.search(r"#define SPR_NFRAMES (\d+)", header)[1])
    count = 100 * len(models)
    assert old + count <= 16384 and len(models) == 30
    for field in ("name", "path", "sha256"):
        assert len({m[field] for m in models}) == len(models)
    original = Path("art/fleet/CREDITS.md").read_text()
    assert all(Path(m["path"]).stem not in original for m in models)
    pack = relocate((base / "sprpack.bin").read_bytes(), old + count, count * 4)
    for address in set(np.frombuffer(pack, "<u4", old + count).tolist()) - {0}:
        struct.pack_into(
            "<I", pack, address, struct.unpack_from("<I", pack, address)[0] + count * 4
        )
    pack.extend(bytes(-len(pack) % 4))
    mods = relocate((base / "mods.bin").read_bytes(), 3900 + count, count * 4)
    pal = np.array(
        list(
            map(
                int,
                re.findall(
                    r"\d+", src.split("spr_palette")[1].split("};")[0].split("{")[1]
                ),
            )
        )
    )
    pal = (pal[:, None] >> np.array([0, 5, 10])) & 31
    lut = np.empty((32, 32, 32), np.uint8)
    for r in range(32):
        rgb = np.stack(np.broadcast_arrays(r, *np.ogrid[:32, :32]), axis=-1)
        lut[r] = 104 + (((rgb[:, :, None, :] - pal[:-1]) ** 2) * [3, 4, 2]).sum(
            -1
        ).argmin(-1)
    sheet = Image.new("RGB", (5 * 174, 6 * 68), "#858789")
    desc = []
    dims = []
    lamps = []
    names = []
    handling = []
    ids = []
    for m, model in enumerate(models):
        assert model["id"] == 40 + m
        name, top = model["name"], model["speed"]
        L, W, H, wb = model["size"]
        B = 0.50 * H + 0.16
        atlas = np.load(folder / f"{model['id']}.npz")
        token = "CAR_" + re.sub("[^A-Z0-9]+", "_", name.upper())
        ids.append("#define %s %d" % (token, 3900 + 100 * m))
        dims.append((round((L - 0.1) * 8), round(W * 8)))
        lamps.append(
            (
                round((B - 0.23) * 16),
                round((B - 0.19) * 16),
                round(W * 5.5),
                round(W * 5.5),
                round(H * 16),
            )
        )
        names.append('"' + name.upper() + '"')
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
                round(24 - mass / 2),
            )
        )
        # Share adjacent elevations and headings without changing the game frame IDs.
        for n in (16, 8):
            views = []
            for i in range(n + 1):
                frame = view(atlas, n, i, model)
                views.append(store(frame))
                if n == 16 and i in (5, 15):
                    img = frame[0]
                    rgb = pal[np.maximum(0, img.astype(int) - 104)] * 255 // 31
                    rgb[img == 0] = [133, 135, 137]
                    rgb[img == 223] = [56, 57, 60]
                    sheet.paste(
                        Image.fromarray(rgb.astype("u1")),
                        (
                            174 * (m % 5) + (0 if i == 5 else 106),
                            68 * (m // 5) + 59 - img.shape[0],
                        ),
                    )
            for level in range(2):
                for j in range(n * 2 + 1):
                    table, mask, line = views[(j + 1) // 2]
                    offset = 4 * (3900 + len(desc))
                    struct.pack_into("<I", pack, offset, table)
                    struct.pack_into("<I", mods, offset, mask)
                    desc.append(line)
        atlas.close()
    sheet.save("build/borough.png")
    assert len(desc) == count
    lines = src.splitlines()
    lines[3903:3903] = desc
    src = "\n".join(lines) + "\n"
    src = src.replace("spr_frames[%d]" % old, "spr_frames[%d]" % (old + count))
    for table, rows in [("car_lamps", lamps), ("car_dims", dims)]:
        src = src.replace(table + "[39]", table + "[69]")
        end = src.index("};", src.index(table))
        src = (
            src[:end]
            + "  "
            + "".join("{" + ",".join(map(str, row)) + "}," for row in rows)
            + "\n"
            + src[end:]
        )
    header = re.sub(
        r"(#define \w+ )(\d+)",
        lambda m: m[1] + str(int(m[2]) + count) if int(m[2]) >= 3900 else m[0],
        header,
    )
    header = header.replace("CAR_NSETS 39", "CAR_NSETS 69").replace(
        "#define PED_PLAYER", "\n".join(ids) + "\n#define PED_PLAYER"
    )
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
    put("build/sprpack.bin", pack)
    put("build/mods.bin", mods)
    print("Expanded sprite and tuning data", len(pack), len(mods))
