"""Swing cels in screen coordinates relative to the grass between the shoes."""
import numpy as np
from PIL import Image, ImageDraw

GOLF_PX = 80
# Shared grip, club toe, trail elbow, lead elbow. The downswing reverses
# the takeaway. The shaft foreshortens as it passes the camera.
POSES = [
    ((13,-34),(33,0),(8,-46),(14,-48)),
    ((17,-36),(45,-9),(11,-46),(16,-49)),
    ((21,-41),(56,-26),(12,-47),(17,-50)),
    ((23,-48),(61,-52),(12,-48),(17,-53)),
    ((23,-56),(49,-84),(11,-50),(17,-57)),
    ((20,-64),(26,-102),(9,-53),(16,-60)),
    ((19,-71),(-5,-102),(8,-58),(14,-62)),
    ((13,-34),(33,0),(8,-46),(14,-48)),
    ((3,-35),(-9,-5),(8,-47),(0,-48)),
    ((-9,-43),(-40,-26),(1,-49),(-12,-51)),
    ((-16,-55),(-49,-73),(-4,-54),(-17,-57)),
    ((-17,-68),(-23,-106),(-6,-61),(-19,-62)),
    ((-17,-81),(12,-105),(-6,-70),(-18,-66)),
]

def golfer_head(px_h):
    assert px_h == GOLF_PX
    return POSES[0][1]

def golfer_frames(px_h):
    assert px_h == GOLF_PX
    return [draw(i, *pose) for i, pose in enumerate(POSES)]

def draw(i, grip, toe, elbow, far_elbow):
    im = Image.new('RGBA', (560,480))
    d = ImageDraw.Draw(im)
    def pt(p):
        return round((p[0]+65)*4), round((p[1]+114)*4)
    def dot(c,p,r):
        x,y = pt(p)
        r = round(r*4)
        d.ellipse((x-r,y-r,x+r,y+r),'#'+c)
    def stroke(c,w,*p):
        d.line(list(map(pt,p)), '#'+c, round(w*4), joint='curve')
        for v in p:
            dot(c,v,w/2)
    def shift(p,x,y):
        return p[0]+x,p[1]+y

    ink, navy, blue, edge = '121528','212c47','334764','526885'
    dark, red, light = '74172a','c92133','f64b41'
    skin, tan, glow = '75392b','b96b49','edaa75'
    white, grey = 'fffdf3','a6b5c4'
    turn = max(0,i-7)/5
    twist = i/6 if i < 7 else 0
    hip = (-4-4*turn,-38-2*turn)
    chest = (3-10*turn,-59-5*turn)
    near = shift(chest,-1+6*turn-2*twist,1-3*twist)
    far = shift(chest,6-12*turn,-1+2*twist)

    def leg(h,k,a,front):
        stroke(ink,10,h,k)
        stroke(ink,8,k,a)
        stroke(blue if front else navy,8,h,k)
        stroke(blue if front else navy,6,k,a)
        stroke(edge if front else blue,1.5,shift(h,3,1),shift(k,3,0),shift(a,2,0))
        stroke(ink,1,shift(k,-3,-1),shift(k,1,1))
        x,y = a
        stroke(ink,4,(x-2,y+2),(x+8,y+2))
        stroke(grey,3,(x-2,y+1),(x+2,y),(x+8,y+2))
        stroke(white,1.5,(x+2,y),(x+5,y+1),(x+8,y+2))
        stroke(navy,1,(x-1,y),(x+1,y+2),(x+4,y+1))
    leg(shift(hip,-4,1),(-8-3*turn,-22),(-15,-7),False)
    leg(shift(hip,4,0),(6-7*turn,-21),(4-3*turn,-4-turn),True)
    stroke(navy,10,shift(hip,-4,2),shift(hip,4,2))
    stroke(ink,3,shift(hip,-7,0),shift(hip,7,0))
    stroke(edge,1,shift(hip,-4,0),shift(hip,1,0))

    def arm(s,e,front):
        stroke(skin,5.8,s,e)
        stroke(skin,5,e,grip)
        stroke(tan if front else skin,4,s,e,grip)
        stroke(glow if front else tan,1.5,shift(e,.7,-1),shift(grip,.7,-1))
        cuff = tuple(.4*a+.6*b for a,b in zip(s,e))
        stroke(dark,8,s,cuff)
        stroke(red,6.5,s,shift(cuff,0,-1))
        stroke(light,2,shift(s,1,-2),shift(cuff,1,-2))
    arm(far,far_elbow,False)
    stroke(dark,15,shift(hip,0,-3),chest)
    stroke(red,13,shift(hip,0,-4),shift(chest,-1,0))
    stroke(light,3,shift(chest,-5,1),shift(hip,-5,-8))
    stroke(dark,1,shift(hip,-5,-4),shift(hip,3,-6))
    stroke(light,1,shift(hip,-6,-3),shift(hip,1,-4))
    stroke(ink,2,shift(hip,-7,1),shift(hip,6,1))
    head = shift(chest,5-6*turn,-11)
    x,y = head
    stroke(skin,6,chest,head)
    stroke(dark,3,shift(chest,-4,-4),shift(chest,3,-2))
    stroke(light,1,shift(chest,-4,-5),shift(chest,3,-3))
    dot(ink,head,5.5)
    stroke(tan,5,(x+3,y),(x+3,y+4))
    dot(skin,(x+4,y+1),1)
    dot(glow,(x,y+1),1.2)
    dot(grey,(x,y-3),5.7)
    dot(white,(x+1,y-4),4.6)
    stroke(ink,1.5,(x-5,y-2),(x+8,y))
    stroke(white,1.5,(x-5,y-3),(x+9,y-1))
    stroke(red,1.5,(x+3,y-6),(x+4,y-4))
    arm(near,elbow,True)
    # Both gloves and the handle share one axis throughout the swing.
    axis = np.subtract(toe,grip)
    axis = axis / np.linalg.norm(axis)
    stroke(ink,2,grip,toe)
    stroke(grey,1,grip,toe)
    stroke(ink,2.5,grip-axis*4,grip+axis*6)
    stroke(ink,3,toe,toe+axis[::-1]*[-4,4])
    stroke(edge,1.5,toe,toe+axis[::-1]*[-4,4])
    dot(skin,grip+axis,2.7)
    dot(glow,grip+axis,1.9)
    dot(navy,grip-axis*2,2.8)
    dot(white,grip-axis*2,2.2)

    small = im.resize((140,120),Image.Resampling.BOX)
    x,y,r,b = small.getbbox()
    pixels = np.asarray(small.crop((x,y,r,b)))
    return pixels[:,:,:3].astype(np.float32)/255, pixels[:,:,3]>=108,x-65,y-114
