"""Pack repeated garage material runs independently per view, for random access."""
import struct
import sys
from pathlib import Path


def compress(runs):
    # Codes 0..191 are literal (six materials x 32 lengths).
    # Codes 192..255 copy 3..66 previous runs, distance 1..256.
    out = bytearray()
    i = 0
    while i < len(runs):
        start = max(0, i-256)
        n = 3
        at = runs.rfind(runs[i:i+n], start, i+n-1) if i+n <= len(runs) else -1
        if at < 0:
            assert runs[i] < 192
            out.append(runs[i])
            i += 1
            continue
        while n < 66 and i+n < len(runs) and runs[at+n] == runs[i+n]:
            n += 1
        out.extend((192+n-3,i-at-1))
        i += n
    # Check every byte, including overlapping copies.
    check = bytearray()
    stream = iter(out)
    for code in stream:
        if code < 192:
            check.append(code)
        else:
            distance = next(stream)+1
            for _ in range(code-192+3):
                check.append(check[-distance])
    assert check == runs
    return out


def pack_masks(source, dest):
    data = Path(source).read_bytes()
    first, = struct.unpack_from('<I', data)
    out = bytearray(data[:first])
    for i in range(0,first-11*256,4):
        pos, = struct.unpack_from('<I', data, i)
        size, wing = struct.unpack_from('<HH', data, pos)
        start = pos+4+wing*2
        assert size <= 2048
        enc = compress(data[start:start+size])
        struct.pack_into('<I', out, i, len(out))
        out += data[pos:start] + enc + bytes(len(enc)%2)
    Path(dest).write_bytes(out)
    print('Garage masks saved',len(data)-len(out),'bytes')


if __name__ == '__main__':
    pack_masks(*sys.argv[1:])
