"""Lossless frame compression for the fleet. High bit marks packed strips."""
import ctypes
import struct
import subprocess


def decode(data, pos):
    length = struct.unpack_from("<H", data, pos)[0]
    pos += 2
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


def repack(pack, count, cars):
    """Pack the near, slanted views of the cars (frames 0..cars-1); the rest is stored as it is."""
    subprocess.run(["cc", "-O3", "-shared", "-fPIC", "tools/car_pack.c",
                    "-o", "build/car_pack.so"], check=True)
    encode = ctypes.CDLL("./build/car_pack.so").encode
    buf = ctypes.create_string_buffer(15000)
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
        assert 0 < len(raw) <= 15000
        size = encode(raw, len(raw), buf)
        compressed = struct.pack("<H", len(raw)) + buf[:size]
        assert decode(compressed, 0) == raw, i
        # Keep every distant sprite and common near straight/rear turns
        # directly addressable in ROM to avoid decode time on the road.
        pose = i % 100
        flag = 1 << 31 if 5 <= pose < 31 or 38 <= pose < 63 else 0
        if flag:
            saved += len(raw) - len(compressed)
        struct.pack_into("<I", dst, 4 * i, len(dst))
        dst.extend(struct.pack("<I", (len(dst) + 4 + len(cols)) | flag) + cols)
        dst.extend(compressed if flag else raw)
        dst.extend(bytes(-len(dst) % 4))
    dst.extend(bytes(8))                                      # the sprite loops may read just past a column
    print("Lossless car strips saved", saved, "bytes")
    return dst
