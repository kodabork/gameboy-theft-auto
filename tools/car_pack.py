"""Lossless frame compression for the fleet.

A packed view (v2.37) is one word, the offset of its stream with the high bit set. The stream: u16 pixel
count; per column a byte (top - last top + 8) << 4 | (end - last end + 8), or 0xF0 and the new top and end;
then the pixels. The columns' pixels follow each other, so their offsets need no storing. Other views keep
their column table and pixels as they are, to be drawn straight from ROM. Since v2.40 people's finest pictures,
bodies on the ground and burnt-out cars are packed the same way (sprite_lods.py, share_columns.py).
"""
import ctypes
import os
import struct
import subprocess


PACKED = int(os.environ.get("CAR_PACKED", "83"))


def packed(frame):
    """All but the farthest level (v2.42; the two near ones since v2.37). Farthest views stay readable in place:
    there are many of them on the street, and unpacking those too cost frame rate (100: 26.79 fps, not 27.14)."""
    return frame % 100 < PACKED


def pack_columns(spans):
    out = bytearray()
    t0 = e0 = 0
    for t, e in spans:
        if -8 <= t - t0 < 7 and -8 <= e - e0 < 8:
            out.append((t - t0 + 8) << 4 | (e - e0 + 8))
        else:
            out += bytes((0xF0, t, e))
        t0, e0 = t, e
    return out


def unpack_columns(data, pos, w):
    """[(offset, top, end)] and where the pixels' codes start"""
    out, t, e, rel = [], 0, 0, 0
    for _ in range(w):
        c = data[pos]
        pos += 1
        if c < 0xF0:
            t += (c >> 4) - 8
            e += (c & 15) - 8
        else:
            t, e = data[pos : pos + 2]
            pos += 2
        out.append((rel, t, e))
        rel += max(e - t, 0)
    return out, pos


def view(data, frame, w):
    """a car view's columns [(offset, top, end)] and pixels, from the finished pack"""
    table, = struct.unpack_from("<I", data, 4 * frame)
    start, = struct.unpack_from("<I", data, table)
    if start >> 31:
        start &= 0x7FFFFFFF
        cols, pos = unpack_columns(data, start + 2, w)
        return cols, bytes(decode(data, pos, struct.unpack_from("<H", data, start)[0]))
    cols = list(struct.iter_unpack("<HBB", data[table + 4 : table + 4 + 4 * w]))
    return cols, data[start : start + max(r + e - t for r, t, e in cols)]


def decode(data, pos, length):
    pixels = bytearray()
    while len(pixels) < length:
        code = data[pos]
        pos += 1
        if code < 121:
            pixels.append(code + 104 if code < 120 else 0)
        elif code < 128:
            pixels.extend([pixels[-1]] * (code - 119))
        else:
            distance = 1 + ((code & 3) << 8) + data[pos]
            pos += 1
            for _ in range(3 + ((code - 128) >> 2)):
                pixels.append(pixels[-distance])
    return pixels


def starts(spans):
    rel = 0
    for _, t, e in spans:
        yield rel
        rel += max(e - t, 0)


_encode = None


def stream(spans, raw):
    """A packed view: pixel count, columns [(top, end)] and the pixels, checked by unpacking them again."""
    global _encode
    if not _encode:
        subprocess.run(["cc", "-O3", "-shared", "-fPIC", "tools/car_pack.c", "-o", "build/car_pack.so"], check=True)
        _encode = ctypes.CDLL("./build/car_pack.so").encode
    assert 0 < len(raw) <= 32000 and len(raw) == sum(max(e - t, 0) for t, e in spans)
    buf = ctypes.create_string_buffer(2 * len(raw) + 16)
    size = _encode(raw, len(raw), buf)
    assert decode(buf[:size], 0, len(raw)) == raw
    out = struct.pack("<H", len(raw)) + pack_columns(spans)
    cols, end = unpack_columns(out, 2, len(spans))
    assert end == len(out) and [(t, e) for _, t, e in cols] == list(spans)
    return bytes(out) + buf[:size]


def repack(pack, count, cars):
    """Pack the near views of the cars (frames 0..cars-1); the rest is stored as it is."""
    tables = struct.unpack_from(f"<{count}I", pack)
    saved = 0
    dst = bytearray(4 * count)
    # The other sprites: their column tables, then their shared pixel blocks.
    first = min(tables[cars:])
    bases = {t: struct.unpack_from("<I", pack, t)[0] for t in set(tables[cars:])}
    pixels = min(bases.values())
    end = min(tables[:cars])
    assert first < pixels < end
    shift = len(dst) - first
    dst.extend(pack[first:end])
    for j in range(cars, count):
        struct.pack_into("<I", dst, 4 * j, tables[j] + shift)
    for t, b in bases.items():
        struct.pack_into("<I", dst, t + shift, b + shift)
    dst.extend(bytes(-len(dst) % 4))
    for i in range(cars):
        table = tables[i]
        start = struct.unpack_from("<I", pack, table)[0]
        cols = pack[table + 4:start]
        stop = start + max(off + b - a for off, a, b in struct.iter_unpack("<HBB", cols))
        raw = bytes(pack[start:stop])
        struct.pack_into("<I", dst, 4 * i, len(dst))
        if packed(i):
            spans = list(struct.iter_unpack("<HBB", cols))
            assert all(r == r0 for (r, t, e), r0 in zip(spans, starts(spans)) if e > t), i
            data = stream([(t, e) for _, t, e in spans], raw)
            dst.extend(struct.pack("<I", (len(dst) + 4) | 1 << 31) + data)
            saved += len(raw) + len(cols) - len(data)
        else:
            dst.extend(struct.pack("<I", len(dst) + 4 + len(cols)) + cols + raw)
        dst.extend(bytes(-len(dst) % 4))
    dst.extend(bytes(8))                                      # the sprite loops may read just past a column
    print("Lossless car strips saved", saved, "bytes")
    return dst
