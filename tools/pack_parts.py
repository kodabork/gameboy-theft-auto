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
    while i < len(b):
        best = (0, 0)
        for d in range(1, min(i, 256) + 1):
            n = 0
            while n < 130 and i + n < len(b) and b[i + n] == b[i + n - d]: n += 1
            if n > best[0]: best = n, d
        if best[0] >= 3: flush(); out.extend((128 + best[0] - 3, best[1] - 1)); i += best[0]
        else: lit.append(b[i]); i += 1
    flush()
    return bytes(out)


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
                for s in pics if have else ():
                    p = z[name + "_" + s]; solid = p[:, :, 4] == 1
                    tag = p[:, :, 3]
                    if c < 40: tag = np.array([0, 1, 0, 0, 5] + [0] * 251, np.uint8)[tag]
                    tag = borough.two_tone(tag, p, c)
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
