"""Offline orthographic golfer. World units are cm, +Y is down the fairway,
+X is across the stance towards the ball, Z is up. No runtime 3D cost."""
from math import sin, cos, radians
import numpy as np

V = np.array
X, Y, Z = np.eye(3)
GOLF_PX = 85
SS = 4
SCALE = GOLF_PX / 176
AZ, EL = radians(32), radians(7)
RIGHT = cos(AZ)*X - sin(AZ)*Y
AWAY = sin(AZ)*X + cos(AZ)*Y
VIEW = V([RIGHT, -cos(EL)*Z - sin(EL)*AWAY, -cos(EL)*AWAY + sin(EL)*Z])
LIGHT = V([.45, -.45, .77])

def unit(v):
    return v / np.linalg.norm(v)

def perpendicular(d, v):
    return unit(v - d * (v @ d))

class Studio:
    """Ray intersections with oriented ellipsoids, with per-sample depth."""
    def __init__(self):
        self.z = np.full((128*SS, 192*SS), -np.inf)
        self.rgb = np.zeros((*self.z.shape,3))

    def solid(self, p, basis, radii, color):
        m = VIEW @ V(basis).T * radii
        u,v,w = VIEW @ p
        cx,cy = (V([u,v])*SCALE + [96,118])*SS
        rx,ry = np.linalg.norm(m[:2],axis=1)*SS*SCALE
        x0,x1 = max(0,int(cx-rx)), min(192*SS,int(cx+rx)+1)
        y0,y1 = max(0,int(cy-ry)), min(128*SS,int(cy+ry)+1)
        assert x0 < x1 and y0 < y1, (p,cx,cy)
        yy,xx = np.mgrid[y0:y1,x0:x1]
        dx,dy = (xx+.5-cx)/(SS*SCALE), (yy+.5-cy)/(SS*SCALE)
        inv = np.linalg.inv(m)
        q = inv.T @ inv
        b = q[2,0]*dx + q[2,1]*dy
        c = q[0,0]*dx*dx + 2*q[0,1]*dx*dy + q[1,1]*dy*dy - 1
        det = b*b-q[2,2]*c
        dz = (np.sqrt(np.maximum(0,det))-b)/q[2,2]
        z = self.z[y0:y1,x0:x1]
        hit = (det >= 0) & (dz+w > z)
        z[hit] = dz[hit]+w
        n = VIEW.T @ q @ V([dx[hit],dy[hit],dz[hit]])
        ndl = LIGHT @ n / np.linalg.norm(n,axis=0)
        shade = np.clip(.72 + .43*ndl,.4,1.1)
        self.rgb[y0:y1,x0:x1][hit] = V(color)*shade[:,None]

    def limb(self,a,b,r,color,pad=0):
        d = unit(b-a)
        e = perpendicular(d, Y if abs(d @ Y)<.9 else X)
        self.solid((a+b)*.5,(e,np.cross(d,e),d),(r,r,np.linalg.norm(b-a)/2+pad),color)

    def frame(self):
        mask = np.isfinite(self.z)
        def avg(a):
            return a.reshape(128,SS,192,SS,-1).mean(axis=(1,3))
        coverage = avg(mask)[:,:,0]
        rgb = avg(self.rgb)/np.maximum(.01,coverage[:,:,None])/255
        visible = coverage >= .35
        y,x = np.where(visible)
        sl = np.s_[y.min():y.max()+1,x.min():x.max()+1]
        return rgb[sl].astype('f'),visible[sl],x.min()-96,y.min()-118

# Torso turn, weight transfer, grip target, shaft direction. At impact
# the heel of the club is inboard and the toe extends out past the ball.
ADDRESS = (0,0,(36,0,80),(54,0,-76))
KEYS = [
    ADDRESS,
    (-14,0,(36,-15,82),(51,-39,-68)),
    (-29,0,(35,-30,89),(42,-75,-39)),
    (-45,0,(30,-44,102),(28,-88,4)),
    (-61,0,(19,-52,120),(12,-64,69)),
    (-77,0,(6,-55,139),(-26,-25,80)),
    (-92,0,(-19,-54,162),(-49,71,35)),
    ADDRESS,
    (21,.12,(35,20,83),(34,68,-55)),
    (42,.32,(18,47,100),(-36,83,16)),
    (67,.55,(-9,58,131),(-16,49,79)),
    (90,.83,(-13,55,154),(-35,-65,52)),
    (114,1,(-29,39,164),(26,-77,-44)),
]

def golfer_head(px_h):
    assert px_h == GOLF_PX
    return tuple(np.rint((VIEW @ V([102,2,3]))[:2]*SCALE).astype(int))

def golfer_frames(px_h):
    assert px_h == GOLF_PX
    frames = []
    # Sample each half of the swing separately. Never interpolate from the
    # top straight to impact. Intermediate poses are solved again in 3D.
    for sequence in (KEYS[:7], KEYS[7:]):
        for a,b in zip(sequence, sequence[1:]):
            frames.append(pose(*a))
            frames.append(pose(*[(np.asarray(u)+v)*.5 for u,v in zip(a,b)]))
        frames.append(pose(*sequence[-1]))
    return frames

def pose(turn, t, target, direction):
    studio = Studio()
    solid, limb = studio.solid, studio.limb
    skin, hair = (220,146,93),(56,33,31)
    shirt, trim = (22,119,151),(19,45,72)
    pants = (220,200,157)
    white, black = (252,253,250),(23,28,40)
    hip = V([-11+9*t,18*t,94+4*t])
    spine = unit((.54-.61*t)*X+.06*t*Y+Z)
    shoulders = hip+spine*51
    def axes(angle):
        a = radians(angle)
        f = np.cross(Y,spine)
        return f*cos(a)+Y*sin(a), Y*cos(a)-f*sin(a), spine
    front, side, up = axes(turn)
    waist = axes(turn*.44)
    for s in (-1,1):
        # The lead foot stays planted. The trail heel lifts over a fixed toe.
        heel = V([0,30*s,6.]) + (t*V([6,9,14]) if s<0 else 0)
        toe = V([21,30*s+4,3])
        ankle = heel+Z*3
        knee = V([6-8*t,23*s+(25 if s<0 else 4)*t,49])
        thigh = hip+s*waist[1]*10-Z*6
        limb(thigh,knee,10.8,pants,8)
        limb(knee+Z*6,ankle,8.2,pants,6)
        solid(knee,(X,Y,Z),(9,8.3,10),pants)
        solid(ankle+Z*5,(X,Y,Z),(7.5,7.6,8),pants)
        limb(heel-3*Z,toe-2*Z,6,trim,5)
        limb(heel,toe,6.7,white,5)
        limb(heel+4*X-6*Y,heel+12*X-6*Y+2*Z,1.7,trim,1)
    solid(hip-7*Z,waist,(14,19,13),pants)
    solid(hip,waist,(14.4,19.4,3.8),black)
    solid(hip+up*3,waist,(14.6,19.1,4),shirt)
    solid(hip+up*19,axes(turn*.68),(14,18,24),shirt)
    solid(shoulders-up*10,(front,side,up),(15,23,20),shirt)
    solid(shoulders-up*2,(front,side,up),(14,22,10),shirt)
    solid(shoulders+up*5,(front,side,up),(11,13,4),trim)
    neck = shoulders+up*11
    limb(shoulders+up*4,neck+Z*6,6.7,skin,3)
    # Keep eyes on the ball until the weight moves to the lead foot.
    gaze = radians(86*t)
    f = cos(gaze)*X+sin(gaze)*Y
    l = np.cross(Z,f)
    head = neck+Z*8+f*5
    pitch = .42-.44*t
    h = f*cos(pitch)-Z*sin(pitch)
    n = np.cross(h,l)
    hat = (h,l,n)
    solid(head,hat,(10,9,12.5),skin)
    solid(head-4*h+2*n,hat,(8.5,9.6,11),hair)
    solid(head+10*h-n,hat,(2,2,3),skin)
    solid(head-9*l,hat,(2.3,2,3.5),skin)
    solid(head+6*n,hat,(12,11,9),white)
    solid(head+3*n,hat,(12.3,11.2,2),trim)
    solid(head+12*h+4*n,hat,(9,10,1.5),white)
    solid(head+7*n-10*l,hat,(3,1,1.5),shirt)

    shaft = unit(V(direction))
    grip = V(target,dtype=float)
    # Project the grip into the overlap of both reach spheres, then solve
    # elbows on their joint circles. The wrists stay on the same handle.
    joints = []
    for s in (-1,1):
        shoulder = shoulders+s*side*19
        offset = -s*shaft*3.5
        joints.append((s,shoulder,offset))
    for _ in range(6):
        for s,a,offset in joints:
            delta = grip+offset-a
            if np.linalg.norm(delta)>67.8:
                grip = a-offset+unit(delta)*67.8
    for s,a,offset in joints:
        hand = grip+offset
        d = hand-a
        pole = perpendicular(unit(d),s*side-.8*Z-.45*front)
        elbow = a+d*.5+pole*np.sqrt(34**2-d@d*.25)
        limb(a,elbow,6,skin,4)
        limb(elbow,hand,4.7,skin,4)
        limb(elbow,elbow*.45+hand*.55,5.2,skin,3)
        cuff = .36*a+.64*elbow
        limb(a,cuff,8.8,shirt,8)
        limb(cuff-2*unit(d),cuff,7.6,trim,2)
        limb(hand-shaft*2,hand+shaft*2,5,white if s>0 else skin,3)
    heel = grip+shaft*np.linalg.norm(ADDRESS[3])
    limb(grip-11*shaft,grip+16*shaft,1.9,black,1)
    limb(grip+12*shaft,heel,1.45,(180,201,214),1)
    toe = X.copy()
    # Rotate the head with the shaft. The toe points outwards at address.
    base = unit(V(ADDRESS[3]))
    axis = np.cross(base,shaft)
    toe += np.cross(axis,toe)+np.cross(axis,np.cross(axis,toe))/(1+base@shaft)
    tip = heel+toe*11
    limb(heel-2*toe,tip,4.2,black,2)
    limb(heel-3*Y,tip-3*Y,1.8,(95,116,139),1)
    return studio.frame()
