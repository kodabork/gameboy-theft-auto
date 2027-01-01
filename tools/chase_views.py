"""Preproject common chase poses from the finished cartridge sprites.

Use the same integer sampling as render.c:blit. Each pose is a sequence
of fully opaque words followed by masked pairs for trim and shadows.
"""
import re
import struct
import sys
from pathlib import Path
import numpy as np


TAIL_OFF = (203, 156, 213)                           # as in borough.py


def project(image, frame, z, height, flip=False):
    w,h,ox,oy,upx,_ = frame
    if flip:
        ox = -(ox+w)
        image = image[:,::-1]
    inv = ((z << 16)//upx)*64//43
    i4 = inv >> 4
    ri = (1 << 30)//i4
    left = (120 << 8) + ((ox*ri) >> 10)
    top = (80 << 8) + ((height*round((172 << 16)/z)) >> 8) + ((oy*ri) >> 10)
    x = np.arange(240)
    y = np.arange(160)
    u = ((x*256+128-left)*i4) >> 20
    first = max(0,(top+127)>>8)
    v = ((((first*256+128-top)*i4)>>4) + (y-first)*inv) >> 16
    xx = (u>=0)&(u<w)&(x>=((left+127)>>8))&(x<((left+((w*ri)>>10)+127)>>8))
    yy = (v>=0)&(v<h)&(y>=first)&(y<((top+((h*ri)>>10)+127)>>8))
    return image[np.ix_(v[yy],u[xx])], int(x[xx][0]), int(y[yy][0])


def encode(image, x, y):
    # Word runs can be copied directly to Mode 4. Save the lone edge
    # pixels separately, since a byte store would smear the neighbour.
    rows = np.pad(image, ((0,0),(x%4,(-(x+image.shape[1]))%4)))
    x -= x%4
    words = rows.reshape(len(rows),-1,4)
    runs = bytearray()
    for j,row in enumerate(words):
        solid = row.all(1)
        for a,b in np.flatnonzero(np.diff(np.r_[False,solid,False])).reshape(-1,2):
            runs += struct.pack('<HH',(y+j)*240+x+a*4,b-a) + row[a:b].tobytes()
            row[a:b] = 0
    runs += bytes(4)
    pairs = rows.view('<u2')
    for j,i in zip(*np.nonzero(pairs)):
        runs += struct.pack('<HH',(y+j)*240+x+i*2,pairs[j,i])
    return struct.pack('<BBBB', x//2,(x+rows.shape[1])//2,y+len(rows),y)+runs+bytes(4)


def verify(encoded, image, x, y):
    """Check word alignment and transparent edges on a nonzero background."""
    expected = np.full((160,240), 17, dtype=np.uint8)
    np.copyto(expected[y:y+len(image),x:x+image.shape[1]], image, where=image!=0)
    actual = bytearray([17]) * expected.size
    pos = 4
    while True:
        offset,count = struct.unpack_from('<HH', encoded, pos)
        pos += 4
        if not count:
            break
        assert offset%4 == 0 and offset%240 + count*4 <= 240
        actual[offset:offset+count*4] = encoded[pos:pos+count*4]
        pos += count*4
    while True:
        offset,lo,hi = struct.unpack_from('<HBB', encoded, pos)
        pos += 4
        if not (lo or hi):
            break
        assert offset%2 == 0
        if lo:
            actual[offset] = lo
        if hi:
            actual[offset+1] = hi
    assert pos == len(encoded) and actual == expected.tobytes()


def lamp_list(codes, x, y):
    """The lamps' pixels (v3.16): place, then for the left and the right pixel 0 or 1 + its shade (render.c spr_focus)"""
    rows = np.pad(codes, ((0,0),(x%2,(x+codes.shape[1])%2)))
    x -= x%2
    out = bytearray()
    for j,i in zip(*np.nonzero(rows.reshape(len(rows),-1,2).any(2))):
        out += struct.pack('<HBB',(y+j)*240+x+i*2,*rows[j,2*i:2*i+2])
    return bytes(out)+bytes(4)


def generate(text,data,dest,lamps):
    def table(name):
        return [tuple(map(int,v.split(','))) for v in re.findall(r'\{([-0-9,]+)\}',text.split(name)[1].split('};')[0])]
    frames = table('spr_frames')
    cars = list(zip(table('car_lamps'),table('car_dims')))
    assert len(cars) == 69
    # Only the starter car, at the height and distances the Close camera uses (measured over the test
    # drives: always 36 units up, 118 to 139 away). Layout matches chase_pose in render.c.
    angles = (33,34,35,34|0x8000,35|0x8000)
    HEIGHT, Z0, NZ = 36, 118, 23
    grid = 0
    blob = bytearray(len(angles)*NZ*8)                    # the poses, then their lamps
    offsets = {}

    def add(index, z, height, flip=False):
        key = (index,z,height,flip)
        if key in offsets:
            return offsets[key]
        frame = frames[index]
        w,h = frame[:2]
        offset, = struct.unpack_from('<I',data,4*index)
        start, = struct.unpack_from('<I',data,offset)
        im = np.zeros((h,w),np.uint8)
        for x in range(w):
            rel,t,e = struct.unpack_from('<HBB',data,offset+4+x*4)
            if t<e:
                im[t:e,x] = np.frombuffer(data,'u1',e-t,start+rel)
        projected = project(im,frame,z,height,flip)
        encoded = encode(*projected)
        verify(encoded, *projected)
        shade = np.zeros((h,w),np.uint8)
        p = 0
        while lamps[index][p]:
            kind,x0,top,n = lamps[index][p:p+4]
            for k,c in enumerate(lamps[index][p+4:p+4+n]):
                for r in range(top+(c>>4), top+(c>>4)+(c&15)):
                    if im[r,x0+k] in TAIL_OFF:
                        shade[r,x0+k] = 1+TAIL_OFF.index(im[r,x0+k])
            p += 4+n
        offsets[key] = len(blob), len(blob)+len(encoded)
        blob.extend(encoded+lamp_list(*project(shade,frame,z,height,flip)))
        return offsets[key]

    for pose in angles:
        for z in range(Z0,Z0+NZ):
            at = add(pose & 0x7fff,z,HEIGHT,bool(pose & 0x8000))
            struct.pack_into('<I',blob,grid,at[0])
            struct.pack_into('<I',blob,grid+len(angles)*NZ*4,at[1])
            grid += 4
    print(len(offsets),'unique projections')
    print('Chase views',len(blob),'bytes')
    Path(dest).write_bytes(blob)

