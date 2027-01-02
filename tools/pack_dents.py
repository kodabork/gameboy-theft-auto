"""python3 tools/pack_dents.py src/assets.c build/sprpack_pairs.bin build/dents.bin: what src/dent.inc needs, from art/depth (tools/car_depth.py).
u32 [69] where each car is; six tables of 256 colours, from much darker to a little lighter; u16 (128 << 12) / i for 1024 i; then for each car how far
back the camera stood (1/256 m), 33 offsets, and the nets, one column after the other.
Before the cars: what each colour is (0 leave alone, 1 paint, 2 glass), what paint looks like scraped off, and every car's rear window."""
import re, struct, sys
from pathlib import Path
import numpy as np
from scipy import ndimage
import car_camera, borough, car_pack

CARS = 69


def shades(pal):
    """the sheet metal darker or lighter, in the colours there are"""
    find = borough.lookup(pal, borough.CAR_RICH)
    out = []
    for k in (0.42, 0.58, 0.78, 1, 1.18, 1.38):
        t = np.arange(256)
        if k != 1:
            c = np.clip(pal / 31 * k, 0, 1)
            t[104:104 + len(pal)] = find[tuple(np.minimum(c * 64, 63).astype(int).T)]
        for keep in (*borough.TAIL_OFF, 223):            # lamps and the shadow on the ground
            t[keep] = keep
        t[0] = 0
        out.append(t.astype(np.uint8).tobytes())
    return b"".join(out)


GLASS = (114, 118, 192)                                  # every window on every car is one of these (tools/bake_fleet.py)


def kinds(pal):
    """what a crash may scrape (not glass, tyres, lamps or the shadow), and the metal under the paint: grey, darker on a light car"""
    kind, bare = np.zeros(256, np.uint8), np.arange(256)
    c = pal / 31
    lum = c @ np.array((.3, .59, .11))
    grey = np.where(lum[:, None] > .5, np.array((.36, .36, .39)), np.array((.60, .60, .63)))
    bare[104:104 + len(pal)] = borough.lookup(pal, borough.CAR_RICH)[tuple(np.minimum((c * .2 + grey * .8) * 64, 63).astype(int).T)]
    kind[104:104 + len(pal)] = lum > .15
    kind[list(borough.TAIL_OFF) + [223]] = 0
    kind[list(GLASS)] = 2
    return kind.tobytes() + bare.astype(np.uint8).tobytes()


def window(data, rec, at, far, net):
    """the rear window, from the picture from behind: s8 x at its top, x at its foot (1/16 m), u8 z there (1/32 m), half its width, and its middle (s8); 0: none"""
    w, h, ox, oy = rec[:4]
    off = struct.unpack_from('<I', data, struct.unpack_from('<I', data, 4 * at)[0])[0] & 0x7fffffff
    cols, pos = car_pack.unpack_columns(data, off + 2, w)
    px = bytes(car_pack.decode(data, pos, struct.unpack_from('<H', data, off)[0]))
    a = np.zeros((h, w), np.uint8)
    for x, (rel, top, end) in enumerate(cols):
        if end > top: a[top:end, x] = np.frombuffer(px, np.uint8, end - top, rel)
    lab, n = ndimage.label(np.isin(a, GLASS))
    best = None
    for k, s in enumerate(ndimage.find_objects(lab)):
        size = (lab[s] == k + 1).sum()
        if size >= 150 and s[0].start < h * .45 and s[1].start < w * .6 and s[1].stop > w * .4 and (not best or size > best[0]): best = size, s
    if not best: return bytes(8)
    r0, r1, c0, c1 = best[1][0].start, best[1][0].stop - 1, best[1][1].start, best[1][1].stop - 1
    mid, out = (c0 + c1) // 2, []
    for r in (r0 + 1, r1 - 1):
        t = net[min((r + 4) // 8, len(net) - 1), (mid + 4) // 8] / 16
        out.append((t, 2.25 - ((oy + r) * 139 / 4096 + 2.25) * (far + t) / far))
    side = (far + out[0][0]) / far * 139 / 4096
    v = (out[0][0] * 16, out[1][0] * 16, out[0][1] * 32, out[1][1] * 32, (c1 - c0) / 2 * side * 32, -(ox + mid) * side * 32)
    return struct.pack('<bbBBBbxx', *(int(round(q)) for q in v))


def main(assets, pack, dst):
    text = open(assets).read()
    pal = [int(v, 0) for v in re.search(r"spr_palette\[\d*\]\s*=\s*\{(.*?)\}", text, re.S)[1].replace("\n", " ").split(",") if v.strip()]
    pal = np.array([[c & 31, c >> 5 & 31, c >> 10 & 31] for c in pal], float)
    print(len(pal), "colours")
    at, blob = [], bytearray()
    recip = np.minimum((128 << 12) // np.maximum(np.arange(1024), 1), 65535).astype('<u2').tobytes()
    base = CARS * 4 + 6 * 256 + len(recip) + 512 + CARS * 8
    data, glass = Path(pack).read_bytes(), b''
    rec = [[int(v) for v in r.split(',')] for r in re.findall(r'\{([-0-9,]+)\}', text.split('spr_frames[')[1].split('};')[0])]
    order = [s["id"] for s in borough.slots] + [m["id"] for m in borough.models]      # the game's order is not that of the files
    assert len(order) == CARS
    for slot, num in enumerate(order):
        d = np.load("art/depth/%02d.npz" % num)
        L, _, H = d["size"]
        nets = [d["n%d" % i].T.tobytes() for i in range(33)]
        where = np.cumsum([0] + [len(n) for n in nets])
        at.append(base + len(blob))
        glass += window(data, rec[slot * 100], slot * 100, car_camera.CAMERA[0][0] + car_camera.stand_back(L, H), d["n0"])
        blob += struct.pack("<34H", round((car_camera.CAMERA[0][0] + car_camera.stand_back(L, H)) * 256), *where[:33]) + b"".join(nets)
        blob += bytes(-len(blob) % 4)
    open(dst, "wb").write(struct.pack("<%dI" % CARS, *at) + shades(pal[:120]) + recip + kinds(pal[:120]) + glass + blob)
    print("dents:", base + len(blob), "bytes")


if __name__ == "__main__":
    main(*sys.argv[1:4])
