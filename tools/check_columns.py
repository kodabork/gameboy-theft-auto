"""Compare every sprite column that share_columns.py packed (all but the cars) with its source.
Usage after build.sh: python3 tools/check_columns.py build
"""
from pathlib import Path
import struct
import sys


def verify(folder):
    raw = (folder/'columns.raw').read_bytes()
    packed = (folder/'base'/'sprpack.bin').read_bytes()
    n = struct.unpack_from('<I', raw)[0]//4
    tables = struct.unpack_from('<%dI' % n, raw) + struct.unpack_from('<I', raw, struct.unpack_from('<I', raw)[0])
    for i in range(3900, n):
        a, b = struct.unpack_from('<I', raw, tables[i])[0], struct.unpack_from('<I', packed, tables[i])[0]
        for p in range(tables[i]+4, tables[i+1], 4):
            (x, t, e), (y, u, v) = struct.unpack_from('<HBB', raw, p), struct.unpack_from('<HBB', packed, p)
            assert (t, e) == (u, v) and (e <= t or raw[a+x:a+x+e-t] == packed[b+y:b+y+v-u]), (i, p)
    print('Verified', n-3900, 'sprites')


if __name__ == '__main__':
    verify(Path(sys.argv[1]))
