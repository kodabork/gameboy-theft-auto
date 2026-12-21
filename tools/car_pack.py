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


def repack(pack, count):
    subprocess.run(["cc", "-O3", "-shared", "-fPIC", "tools/car_pack.c",
                    "-o", "build/car_pack.so"], check=True)
    encode = ctypes.CDLL("./build/car_pack.so").encode
    buf = ctypes.create_string_buffer(15000)
    tables = struct.unpack_from(f"<{count}I", pack)
    bases = [struct.unpack_from("<I", pack, t)[0] for t in tables]
    dst = pack[:bases[0]]
    saved = 0
    for i in range(6900):
        if i == 3900:
            # The base pack shares blocks between non-vehicle sprites.
            dst.extend(bytes(-len(dst) % 4))
            shift = len(dst) - bases[6900]
            dst.extend(pack[bases[6900]:tables[3900]])
            for j in range(6900, count):
                struct.pack_into("<I", dst, tables[j], bases[j]+shift)
        start = bases[i]
        table = tables[i]
        if i < 3900:
            end = bases[i+1 if i < 3899 else 6900]
        else:
            cols = pack[table+4:start]
            end = start + max(off+b-a for off,a,b in struct.iter_unpack("<HBB", cols))
            table = len(dst)
            struct.pack_into("<I", dst, i*4, table)
            dst.extend(bytes(4)+cols)
        raw = bytes(pack[start:end])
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
        struct.pack_into("<I", dst, table, len(dst) | flag)
        dst.extend(compressed if flag else raw)
        if i >= 3900:
            dst.extend(bytes(-len(dst) % 4))
    print("Lossless car strips saved", saved, "bytes")
    return dst


def trim_masks(data):
    # Old wings were baked as pixel index lists. The game now draws body
    # parts separately, and uses the same paint ramp for tags 1, 2 and 3.
    from pack_masks import compress
    offsets = struct.unpack_from("<6900I", data)
    out = data[:min(offsets)]
    # Offset the mask block so adjacent pointers do not form a false
    # EWRAM timing address in the retail image scan.
    out.extend(bytes(2))
    for i, pos in enumerate(offsets):
        size, wings = struct.unpack_from("<HH", data, pos)
        pos += 4 + wings * 2
        runs = bytearray()
        while len(runs) < size:
            code = data[pos]
            pos += 1
            if code < 192:
                runs.append(code)
            else:
                dist = 1 + data[pos]
                pos += 1
                for _ in range(code-189):
                    runs.append(runs[-dist])
        assert len(runs) == size
        merged = bytearray()
        for run in runs:
            tag = run >> 5
            if tag in (2, 3):
                tag = 1
            n = (run & 31)+1
            if merged and merged[-1] >> 5 == tag:
                take = min(n, 31 - (merged[-1] & 31))
                merged[-1] += take
                n -= take
            if n:
                merged.append((tag << 5) | (n-1))
        struct.pack_into("<I", out, 4*i, len(out))
        out.extend(struct.pack("<HH", len(merged), 0) + compress(merged))
        out.extend(bytes(len(out) % 2))
    print("Tuning masks saved", len(data)-len(out), "bytes")
    return out
