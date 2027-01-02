"""python3 tools/pack_dents.py src/assets.c build/dents.bin: what src/dent.inc needs, from art/depth (tools/car_depth.py).
u32 [69] where each car is; six tables of 256 colours, from much darker to a little lighter; u16 (128 << 12) / i for 1024 i; then for each car how far
back the camera stood (1/256 m), 33 offsets, and the nets, one column after the other."""
import re, struct, sys
import numpy as np
import car_camera, borough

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


def main(assets, dst):
    text = open(assets).read()
    pal = [int(v, 0) for v in re.search(r"spr_palette\[\d*\]\s*=\s*\{(.*?)\}", text, re.S)[1].replace("\n", " ").split(",") if v.strip()]
    pal = np.array([[c & 31, c >> 5 & 31, c >> 10 & 31] for c in pal], float)
    print(len(pal), "colours")
    at, blob = [], bytearray()
    recip = np.minimum((128 << 12) // np.maximum(np.arange(1024), 1), 65535).astype('<u2').tobytes()
    base = CARS * 4 + 6 * 256 + len(recip)
    order = [s["id"] for s in borough.slots] + [m["id"] for m in borough.models]      # the game's order is not that of the files
    assert len(order) == CARS
    for num in order:
        d = np.load("art/depth/%02d.npz" % num)
        L, _, H = d["size"]
        nets = [d["n%d" % i].T.tobytes() for i in range(33)]
        where = np.cumsum([0] + [len(n) for n in nets])
        at.append(base + len(blob))
        blob += struct.pack("<34H", round((car_camera.CAMERA[0][0] + car_camera.stand_back(L, H)) * 256), *where[:33]) + b"".join(nets)
        blob += bytes(-len(blob) % 4)
    open(dst, "wb").write(struct.pack("<%dI" % CARS, *at) + shades(pal[:120]) + recip + blob)
    print("dents:", base + len(blob), "bytes")


if __name__ == "__main__":
    main(*sys.argv[1:3])
