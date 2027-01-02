"""python3 tools/pack_hulls.py src/assets.c build/hulls.bin [folder]: the cars as solid bodies (tools/car_hull.py), for src/tumble.inc

u32[69]      where each car is; 0: it never tips over (the three big trucks)
u8[256]      what each colour looks like burnt out
u8[4096]     what is under any car, 32 x 128, as the pictures below but ready colours;  u8[256]: 223, the shadow on the ground
a car        s16[8][5]: x, waist z, half the width there, roof z, half the width there, 1/64 m; s16: sill, tail, nose, height, half the width, rear
             and front wheels' x, a spare one; then the pictures, packed as in pack_parts.py: side, top (32 x 128), rear and front (32 x 64) side by side, row by row"""
import os, re, sys
from pathlib import Path
import numpy as np
from scipy import ndimage
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import borough
from pack_parts import squeeze

BIG = ()


def under(pal):
    o = np.zeros((32, 128, 3)); o[:] = (52, 52, 54)
    o[2:30, 4:124] = (62, 62, 64)
    o[13:19, 8:120] = (44, 44, 46)                                             # the tunnel, and the shaft in it
    o[15:17, 30:96] = (96, 93, 88)
    o[21:23, 10:90] = (110, 103, 94); o[20:25, 20:36] = (118, 113, 104)        # exhaust and silencer
    for c in (26, 101): o[5:27, c - 1: c + 2] = (88, 86, 84)                   # axles
    o[9:23, 92:112] = (64, 62, 60); o[11:21, 95:108] = (80, 78, 75)            # the sump
    o[0:2] = o[30:32] = (40, 40, 42)
    P = borough.lab(pal / 31)                                                  # the nearest colour there is: no brown for a dark grey
    return (104 + ((borough.lab(o / 255)[:, :, None] - P) ** 2 * (1, 2, 2)).sum(-1).argmin(-1)).astype(np.uint8)


def burnt(pal, find):
    """soot and rust: dark, and only a hint of the paint. Lamps and windows are black holes"""
    t = np.arange(256)
    c = pal / 31; lum = c @ np.array((.3, .59, .11))
    k = .09 + .24 * lum
    rust = np.array((1.12, 1.0, .92))
    to = k[:, None] * rust * .93 + .07 * c * .5
    P = borough.lab(pal / 31); d = borough.lab(np.clip(to, 0, 1))[:, None] - P
    d[:, :, 1:] *= 1.8; t[104:104 + len(pal)] = 104 + (d ** 2).sum(-1).argmin(-1)                  # (true to the hue: no olive, no blue)
    hole = find[tuple((np.array((.05, .05, .055)) * 63).astype(int))]
    for g in (114, 118, 192, *borough.TAIL_OFF): t[g] = hole
    t[0], t[223] = 0, 223
    return t.astype(np.uint8)


def main(assets, dst, folder="art/hull"):
    text = open(assets).read()
    pal = [int(v, 0) for v in re.search(r"spr_palette\[\d*\]\s*=\s*\{(.*?)\}", text, re.S)[1].replace("\n", " ").split(",") if v.strip()]
    pal = np.array([[c & 31, c >> 5 & 31, c >> 10 & 31] for c in pal], float)[:120]
    find = borough.lookup(pal, borough.CAR_RICH)
    out, table = bytearray(4 * 69), []
    out += burnt(pal, find).tobytes() + under(pal).tobytes() + bytes([223]) * 256
    for c in [s["id"] for s in borough.slots] + [m["id"] for m in borough.models]:
        f = Path(folder) / ("%02d.npz" % c)
        if not f.exists() or c in BIG: table.append(0); continue
        out += bytes(-len(out) % 4); table.append(len(out))
        z = np.load(f)
        (tail, nose), high = z["ends"], float(z["high"])
        head = [int(round(float(v) * 64)) for v in z["at"].ravel()] + [int(round(float(v) * 64)) for v in (z["sill"], tail, nose, high, z["wide"] / 2, *z["wheels"])] + [0]
        got = []
        for name in ("side", "top", "rear", "front"):
            p = z[name].copy(); solid = p[:, :, 4] == 1; tag = p[:, :, 3]
            if c < 40: tag = np.array([0, 1, 0, 0, 5] + [0] * 251, np.uint8)[tag]
            tag = borough.two_tone(tag, p, c)
            paint = solid & (tag >= 1) & (tag <= 3)
            rgb = borough.sharpen(p[:, :, :3] / 255.0, solid)
            idx = borough.calm(find[tuple(np.minimum(rgb * 64, 63).astype(int).transpose(2, 0, 1))].astype(int), paint)
            for kind, off in ((1, borough.TAIL_OFF[1]),): idx[(p[:, :, 5] == kind) & solid] = off; paint = paint & ~((p[:, :, 5] == kind) & solid)
            v = np.where(solid, idx - 103, 0); v = v + 128 * (paint & (v > 0) & (v < 120))
            # past the outline: the nearest colour (the hull is a little larger here and there). Not under the floor: between the wheels one sees through
            foot = 32 if name == "top" else int((high - float(z["sill"])) / high * 32)
            i = ndimage.distance_transform_edt(~solid, return_distances=False, return_indices=True)
            fill = v[i[0], i[1]]
            v[:foot] = np.where(solid[:foot], v[:foot], fill[:foot])
            got.append(v.astype(np.uint8))
        raw = b"".join(a.tobytes() for a in (got[0], got[1], np.hstack(got[2:])))
        out += np.array(head, "<i2").tobytes() + squeeze(raw)
    out += bytes(-len(out) % 4)
    out[:4 * 69] = np.array(table, "<u4").tobytes()
    assert not (np.frombuffer(bytes(out), "<u4") == 0x04000800).any(), "the hulls spell the EWRAM timing register"
    Path(dst).write_bytes(out)
    n = sum(t > 0 for t in table)
    print("hulls: %d cars, %d bytes, %d a car" % (n, len(out), (len(out) - 4500) // max(n, 1)))


if __name__ == "__main__":
    main(*sys.argv[1:])
