"""Bake the material runs and optional rear aero trim for the packed fleet."""
import math
from pathlib import Path
import re
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw
import fleet
from car_finish import Finish


def hubs(slot, parts):
    # Locate the tyre contact patches in the side view. Some sheets label
    # the entire wheel as rubber, including its metal centre.
    x, y, w, h, ox, oy = slot['rects'][16]
    wheels = np.isin(parts[y:y+h, x:x+w], [3, 4, 8])
    _, scale = fleet.ELEV[0]
    for side in [-1, 1]:
        near = np.arange(w) + ox
        region = (near*side > .13*w) & (near*side < .46*w)
        cols = np.flatnonzero(region & wheels[-max(3, h//10):].any(0))
        axle = -(np.median(cols)+ox+.5)*scale if len(cols) else -side*slot['dims_m'][2]*.30
        radius = np.clip(len(cols)*scale*.55, .30, .48)
        yield axle, radius


def material(slot, axes, rect, parts, frame, view, finish, image):
    x,y,w,h,ox,oy = rect
    W,H,L = slot['dims_m']
    fw,fh,fx,fy = frame[:4]
    m = np.zeros((fh,fw), np.uint8)
    lv,heading,yaw,_ = view
    elev,source_scale = fleet.ELEV[lv]
    scale = fleet.detail_scale(lv, heading)
    # Match the axle-centred resample without blending material IDs.
    u = np.floor((np.arange(fw)+fx+.5)*(scale/source_scale)).astype(int)-ox
    v = np.floor((np.arange(fh)+fy+.5)*(scale/source_scale)).astype(int)-oy
    rows, cols = np.flatnonzero((v>=0)&(v<h)), np.flatnonzero((u>=0)&(u<w))
    m[np.ix_(rows,cols)] = parts[np.ix_(y+v[rows],x+u[cols])]
    samples = np.ix_(y+v[rows],x+u[cols])
    sn,cs = math.sin(yaw),math.cos(yaw)
    se,ce = math.sin(math.radians(elev)),math.cos(math.radians(elev))
    yy,xx = np.mgrid[:fh,:fw]
    sx,sy = (xx+fx+.5)*scale, -(yy+fy+.5)*scale
    paint = m == 1
    tags = paint.astype(np.uint8)
    # Roof and lower valance follow each column's visible body silhouette.
    bottom = fh-1-np.argmax((m != 0)[::-1], axis=0)
    tags[paint & (sy > H*ce*.86)] = 2
    tags[paint & (yy >= bottom-max(1,round(.13/scale)))] = 3
    if sn > .22:
        for axle,radius in axes:
            lat = -W*.425
            u = (sx - (lat*cs - axle*sn)) / sn
            v = (sy - (radius*ce + (axle*cs + lat*sn)*se) + u*cs*se) / ce
            dist = np.hypot(u,v)/radius
            rim = np.isin(m,[3,4,8]) & (dist < .76)
            tags[rim] = 4
            tags[rim & ((dist > .60) | (dist < .16) | (np.cos(5*np.arctan2(u,v)) > .53))] = 5

    def sample(source):
        result = np.zeros((fh,fw,3),np.uint8)
        result[np.ix_(rows,cols)] = source[samples]
        return result
    finish.apply(image, tags, m, sx, sy, slot, sn, cs, se, ce, scale,
                 sample(finish.source))

    # Project the two supports and horizontal blade onto the rear deck.
    # Tall vans use the top edge of the rear door.
    wing = Image.new('L',(fw,fh))
    if cs > .13:
        draw = ImageDraw.Draw(wing)
        z = H*(.92 if H > 1.65 else .67)
        def point(lat, up):
            f = -L*.45
            return (round((lat*cs-f*sn)/scale-fx-.5),
                    round(-(up*ce+(f*cs+lat*sn)*se)/scale-fy-.5))
        for side in (-1,1):
            draw.line([point(side*W*.28,z-.09),point(side*W*.28,z+.13)],1,max(1,round(.07/scale)))
        for dz,shade in ((.10,1),(.14,2)):
            draw.line([point(-W*.44,z+dz),point(W*.44,z+dz)],shade,max(1,round(.06/scale)))
    return tags, np.asarray(wing)


def generate(src, packed, dest, finished):
    text = Path(src).read_text()
    frames = [tuple(map(int,v.split(','))) for v in re.findall(r'\{([-0-9,]+)\}', text.split('spr_frames')[1].split('};')[0])]
    pal = np.array(list(map(int,re.findall('[0-9]+',text.split('spr_palette')[1].split('};')[0].split('{')[1]))))
    rgb = ((pal[:-1,None] >> [0,5,10]) & 31)*8
    # Shared paint ramps and satin, alloy and bronze finishes. The original
    # shaded value selects a tone, preserving panel lighting and reflections.
    ramps = bytearray()
    for target in [(215,43,40),(45,92,219),(237,170,38),(34,142,83),
                   (44,48,58),(228,231,230),(50,142,163),(224,96,39),
                   (90,96,108),(208,216,226),(195,134,54)]:
        ramp = np.arange(256,dtype=np.uint8)
        lum = rgb @ [.30,.59,.11]
        shade = np.clip(.27+lum/183, .26, 1.23)
        col = np.minimum(248,shade[:,None]*target)
        ramp[104:223] = 104 + ((col[:,None]-rgb)**2).sum(-1).argmin(-1)
        ramps.extend(ramp.tobytes())
    finish = Finish(rgb)
    data = np.fromfile(packed,np.uint8)
    words = data[:len(data)//4*4].view('<u4')
    blob = bytearray()
    offsets = []
    for slot in fleet.load('art/fleet')['slots']:
        parts = np.asarray(Image.open('art/fleet/'+slot['parts']))
        finish.source = np.asarray(Image.open('art/fleet/'+slot['sheet']).convert('RGBA'))[:,:,:3]
        axes = list(hubs(slot,parts))
        for rect,view in zip(slot['rects'],fleet.headings()):
            i = len(offsets)
            w,h,*_ = frames[i]
            p = words[i]//4
            cols = words[p+1:p+1+w]
            row = np.arange(h)[None,:]
            keep = (row >= ((cols[:,None]>>16)&255)) & (row < (cols[:,None]>>24))
            base = words[p]
            size = int(keep.sum())
            assert size == words[words[i+1]//4]-base and size <= 15000
            pixels = data[base:base+size]
            image = np.zeros((h,w), np.uint8)
            image.T[keep] = pixels
            mask,wing = material(slot,axes,rect,parts,frames[i],view,finish,image)
            tags = mask.T[keep]
            result = image.T[keep]
            assert np.array_equal(result == 0, pixels == 0)
            assert np.array_equal(result == 223, pixels == 223)
            pixels[:] = result
            tags[(pixels==0)|(pixels==223)] = 0
            overlay = wing.T[keep]
            extra = np.flatnonzero(overlay)
            indices = extra | ((overlay[extra].astype(int)-1)<<15)
            # One byte per run, high three bits material, low five length-1.
            limits = np.r_[0,np.flatnonzero(tags[1:] != tags[:-1])+1,len(tags)]
            runs = bytearray()
            for a,b in zip(limits[:-1],limits[1:]):
                tag = int(tags[a])<<5
                n = int(b-a)
                while n > 32:
                    runs.append(tag+31)
                    n -= 32
                runs.append(tag+n-1)
            offsets.append(len(blob))
            blob += struct.pack('<HH',len(runs),len(extra)) + indices.astype('<u2').tobytes() + runs
            if len(blob)&1: blob.append(0)
    assert len(offsets)==3900
    data.tofile(finished)
    tab = np.array(offsets,dtype='<u4') + 4*len(offsets) + len(ramps)
    Path(dest).write_bytes(tab.tobytes()+ramps+blob)
    print('Tuning data', Path(dest).stat().st_size, 'bytes')


if __name__ == '__main__':
    generate(*sys.argv[1:])
