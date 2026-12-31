"""How far a car model stands turned against its own middle (v3.13): the plane its left and right halves mirror in.
    python3 tools/car_symmetry.py <model dir> <scratch dir> 6 9 40 ...
Prints the turn in degrees; put minus that into YAW of bake_fleet.py (add it to what is there). Needs scipy."""
import sys,json,os,numpy as np
sys.path.insert(0,'tools'); import gltf_load
from pathlib import Path
from math import *
# yaw of the mirror plane, by surface samples: best angle/offset over the middle section
models,scratch=sys.argv[1:3]; nums=[int(a) for a in sys.argv[3:]]
sys.argv=['x',models]
os.environ.setdefault('CAR_HDRI','art/hdri/wide_street_01_1k.hdr')
src=open('tools/bake_fleet.py').read().split('jobs = ')[0]
exec(compile(src.replace('"build/fleet_raster','"'+scratch+'/fr'),'bake','exec'))
from scipy.spatial import cKDTree
def sample(t,n=30000,seed=1):
    r=np.random.default_rng(seed); a=np.linalg.norm(np.cross(t[:,1]-t[:,0],t[:,2]-t[:,0]),axis=1); k=r.choice(len(t),n,p=a/a.sum()); u=r.random((n,2)); f=u.sum(1)>1; u[f]=1-u[f]
    return t[k,0]+u[:,:1]*(t[k,1]-t[k,0])+u[:,1:]*(t[k,2]-t[k,0])
def sym(t):
    P=sample(t); T=cKDTree(P); Q=P[::6]
    def cost(a,o):
        n=np.array([-sin(a),cos(a),0]); d=Q@n-o; R=Q-2*d[:,None]*n
        return np.minimum(T.query(R)[0],0.10).mean()
    best=(cost(0,0),0,0)
    for sa,so,rn in((radians(1),.03,8),(radians(.25),.01,4),(radians(.06),.003,4)):
        c=best
        for i in range(-rn,rn+1):
            for j in range(-3,4):
                a=c[1]+i*sa;o=c[2]+j*so;e=cost(a,o)
                if e<best[0]:best=(e,a,o)
    return cost(0,0),best

slots={s["id"]:s for s in json.load(open("art/fleet/fleet.json"))["slots"]}; byid={c["id"]:c for c in cars}
for n in nums:
    try:
        geo=load(byid[n]) if n>=40 else load_first(slots[n],cache/("%d.glb"%n))
        z,b=sym(geo["t"]); print("%d yaw %.2f off %.3f cost %.4f from %.4f"%(n,degrees(b[1]),b[2],b[0],z),flush=True)
    except Exception as e: print(n,'ERR',repr(e)[:200],flush=True)
