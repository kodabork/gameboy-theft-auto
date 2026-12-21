"""Compare all source and shared sprite columns, including every car's material tags.
Usage after build.sh: python3 tools/check_columns.py build
"""
from pathlib import Path
import struct
import sys
from share_columns import material


def columns(data, index, n):
    pos, = struct.unpack_from('<I', data, 4*index)
    stop, = struct.unpack_from('<I', data, 4*(index+1) if index+1 < n else 4*n)
    base, = struct.unpack_from('<I', data, pos)
    return base, list(struct.iter_unpack('<HBB', data[pos+4:stop]))


def verify(folder):
    raw = (folder/'columns.raw').read_bytes()
    packed = (folder/'sprpack.bin').read_bytes()
    masks = (folder/'masks.raw').read_bytes()
    slim = (folder/'masks.shared').read_bytes()
    cars = (struct.unpack_from('<I', masks)[0]-11*256)//4
    n = struct.unpack_from('<I',raw)[0]//4
    for i in range(n):
        a, before = columns(raw,i,n)
        b, after = columns(packed,i,n)
        assert len(before) == len(after)
        if i < cars:
            old, new = material(masks,i), material(slim,i)
        for (x,t,e),(y,u,v) in zip(before,after):
            assert (t,e) == (u,v)
            if t >= e:
                continue
            size = e-t
            assert raw[a+x:a+x+size] == packed[b+y:b+y+size], (i,x)
            if i < cars:
                assert old[x:x+size] == new[y:y+size], (i,x)
    print('Verified', n, 'sprite frames and', cars, 'vehicle masks')


if __name__ == '__main__':
    verify(Path(sys.argv[1]))
