"""Compare every sprite column that share_columns.py packed (all but the cars) with its source.
Usage after build.sh: python3 tools/check_columns.py build
"""
from pathlib import Path
import struct
import sys

import car_pack


def verify(folder):
    raw = (folder/'columns.raw').read_bytes()
    packed = (folder/'base'/'sprpack.bin').read_bytes()
    n = struct.unpack_from('<I', raw)[0]//4
    tables = struct.unpack_from('<%dI' % n, raw) + struct.unpack_from('<I', raw, struct.unpack_from('<I', raw)[0])
    for i in range(3900, n):
        a = struct.unpack_from('<I', raw, tables[i])[0]
        old = list(struct.iter_unpack('<HBB', raw[tables[i]+4:tables[i+1]]))
        new, pixels = car_pack.view(packed, i, len(old))
        for (x, t, e), (y, u, v) in zip(old, new):
            assert (e <= t and v <= u) or ((t, e) == (u, v) and raw[a+x:a+x+e-t] == pixels[y:y+v-u]), i
    print('Verified', n-3900, 'sprites')


if __name__ == '__main__':
    verify(Path(sys.argv[1]))
