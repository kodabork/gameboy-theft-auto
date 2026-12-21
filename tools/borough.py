"""Original vehicle models. Metres, +X forward, +Z up. No baked reflections."""
from math import sin, cos, pi, radians
from pathlib import Path
import ctypes, re, struct
import numpy as np
from PIL import Image
from pack_masks import compress

# Name, length, width, height, sill-to-glass belt height above ground,
# axle span, roof profile (rear glass foot, rear and front roof, front glass foot
# as fractions of half length), finish, type, grille, lamp style, top speed.
models = [
 ('Kestrel RS',4.42,1.78,1.29,.80,2.54,(-.82,-.31,.14,.57),'b42b26','wing',1,1,63),
 ('Harbor LX',5.32,1.93,1.47,.91,3.07,(-.62,-.39,.20,.52),'375472','sedan',3,2,52),
 ('Canal Sport',3.71,1.66,1.41,.85,2.41,(-.95,-.74,.22,.61),'e9b637','hatch',0,0,47),
 ('Bison 4x4',5.38,2.02,1.89,1.13,3.21,(-.13,-.08,.32,.59),'256959','pickup',3,2,46),
 ('Sable V12',4.78,1.93,1.25,.78,2.74,(-.79,-.40,.03,.43),'873044','coupe',2,3,67),
 ('Union Estate',4.86,1.85,1.53,.92,2.86,(-.97,-.85,.17,.55),'a1b7bc','wagon',2,2,54),
 ('Orbit Turbo',3.89,1.74,1.34,.84,2.42,(-.82,-.45,.32,.76),'ece8d3','rally',1,0,58),
 ('Atlas XL',5.27,2.01,1.87,1.12,3.13,(-.96,-.86,.25,.55),'2f3844','suv',3,1,49),
 ('Liberty 72',5.16,1.94,1.34,.83,2.94,(-.69,-.26,.05,.37),'cd692b','muscle',0,0,57),
 ('Courier DX',4.58,1.80,1.97,1.04,2.89,(-.97,-.94,.41,.81),'d4d1bd','panel',1,2,42),
 ('Meridian S',4.67,1.82,1.45,.92,2.78,(-.74,-.34,.19,.55),'417cac','sedan',2,3,55),
 ('Pike GT',4.24,1.75,1.23,.74,2.41,(-.94,-.43,.04,.42),'47735b','coupe',0,0,60),
 ('Falconer',4.61,1.98,1.12,.69,2.72,(-.77,-.22,.27,.76),'d64423','wedge',0,3,70),
 ('Ridge Scout',4.16,1.85,1.83,1.04,2.45,(-.95,-.88,.28,.50),'c5ae79','suv',2,0,44),
 ('Delancey',5.56,2.01,1.46,.93,3.25,(-.57,-.40,.13,.43),'712d37','classic',3,1,51),
 ('Fuse XR',4.08,1.77,1.47,.94,2.56,(-.94,-.65,.17,.64),'2f6399','hatch',1,3,56),
 ('Summit ST',4.53,1.79,1.42,.90,2.66,(-.71,-.4,.18,.51),'244aa1','rally',1,2,62),
 ('Dockhand',4.86,1.83,1.68,1.00,2.96,(.01,.06,.34,.57),'96332a','pickup',0,0,45),
 ('Vesper 8',4.91,1.89,1.40,.89,2.88,(-.65,-.39,.05,.39),'414552','coupe',3,1,59),
 ('Crosstown',4.97,1.94,1.76,1.01,3.03,(-.97,-.79,.29,.76),'639293','van',1,3,49),
 ('Acadia',5.36,1.99,1.56,.96,3.13,(-.96,-.88,.10,.43),'847054','wagon',3,1,48),
 ('Bolt Club',3.32,1.54,1.38,.81,2.12,(-.91,-.81,.29,.52),'397a60','mini',2,0,43),
 ('Archer Z',4.36,1.84,1.30,.87,2.54,(-.88,-.27,.13,.51),'d69d26','wing',0,2,61),
 ('Cavalier',5.04,1.88,1.51,.94,3.03,(-.69,-.48,.17,.45),'ded8bf','sedan',3,0,53),
 ('Northstar',4.81,1.91,1.72,1.08,2.95,(-.97,-.70,.21,.62),'7b8591','suv',1,3,55),
 ('Specter R',4.47,1.95,1.17,.74,2.64,(-.63,-.25,.31,.72),'308b99','wedge',2,1,68),
 ('Stanton',4.78,1.91,1.32,.83,2.74,(-.84,-.28,-.02,.38),'673e69','muscle',2,2,58),
 ('Hudson Cab',5.08,1.92,1.62,.96,2.96,(-.72,-.55,.29,.54),'ebb333','taxi',3,0,47),
 ('Metro Cargo',4.18,1.71,1.87,.97,2.62,(-.98,-.92,.53,.87),'46618a','panel',0,1,41),
 ('Mariner GT',4.67,1.88,1.35,.86,2.81,(-.89,-.36,.12,.50),'98212c','coupe',1,3,64),
]

def mesh(spec):
    name,L,W,H,B,wb,profile,paint,kind,grille,lamp,top=spec
    l,w=L/2,W/2
    a,b,c,d=[x*l for x in profile]
    truck=kind in ('pickup','suv','panel','van')
    classic=kind in ('classic','muscle','mini','taxi')
    wheel=.395 if kind in ('pickup','suv') else .32 if W>1.7 else .285
    floor=.29 if truck else .16
    roof=w*(.89 if truck or classic else .76)
    black='171922'; glass='304355'; silver='a5acb0'
    tris=[]; colors=[]
    def face(points,color=paint,k=1,tag=None):
        if tag is None: tag=int(color==paint)
        rgb=[min(255,round(int(color[i:i+2],16)*k)) for i in (0,2,4)]
        for j in range(2,len(points)):
            tris.append((points[0],points[j-1],points[j]))
            colors.append(rgb+[tag])
    def join(p,q,col=paint,k=1):
        face([p[0],p[1],q[1],q[0]],col,k)
    def box(x,X,y,Y,z,Z,col):
        corners=[(x,y),(X,y),(X,Y),(x,Y)]
        face([(u,v,Z) for u,v in corners],col,1.17)
        for j in range(4):
            join([(u,v,z) for u,v in (corners[j-1],corners[j])],
                 [(u,v,Z) for u,v in (corners[j-1],corners[j])],col,.82)
    # Separate bonnet and boot slopes, beveled belt, sill and bumper returns.
    nose=.21 if kind=='wedge' else .11 if not truck and not classic else .04
    def ring(t):
        x=t*l
        y=w*(1-max(0,abs(t)-.86)*(.75 if not truck else .35))
        z=B-nose*max(0,(t-.58)/.42)-.055*max(0,(-t-.8)/.2)
        return [(x,s*y*r,h) for s,r,h in [(-1,.92,floor),(-1,1,floor+.13),(-1,1,z-.09),(-1,.92,z),(1,.92,z),(1,1,z-.09),(1,1,floor+.13),(1,.92,floor)]]
    rings=list(map(ring,[-1,-.95,-.86,-.40,.3,.58,.86,.95,1]))
    for p,q in zip(rings,rings[1:]):
        for j,k in enumerate([.55,.88,1.05,1.18,1.05,.88,.55]):
            join(p[j:j+2],q[j:j+2],paint,k)
    for s in [-1,1]:
        face(rings[0 if s<0 else -1],paint,.76)
        # lamp clusters, intake, bumper and plate
        z=ring(s)[3][2]-.145
        def trim(y,Y,h,t,col):
            x=s*(l+(.009 if col==black else .035 if col in ('424151','ed9c40') else .025))
            face([(x,y,h),(x,Y,h),(x,Y,t),(x,y,t)],col)
        trim(-w*.86,w*.86,floor+.03,floor+.12,silver if classic else black)
        trim(-w*.52,w*.52,z-(.11 if grille==3 else .06),z+.07,black)
        if s>0:
            for j in range(grille):
                h=z+.045-j*.053
                trim(-.45*w,.45*w,h,h+.018,silver)
        else:
            trim(-.205,.205,z-.092,z+.045,'ede5c8')
            trim(-.17,.17,z-.062,z-.024,'424151')
            trim(-.09,.09,z+.065,z+.098,silver)
        for side in (-1,1):
            color='f5efda' if s>0 else 'e22a20'
            y=side*w
            if lamp==0:
                for r in (.54,.75):
                    face([(s*(l+.017),y*r+.081*cos(t),z+.081*sin(t)) for t in np.arange(12)*pi/6],color)
            else:
                trim(y*(.31 if lamp==1 else .48),y*.86,z-.055,z+(.085 if lamp==2 else .03),color)
                trim(y*.77,y*.86,z-.055,z+.016,'ed9c40')
    # Roof, inset windshield, side glass, pillars, mirrors and door seams.
    for s in [-1,1]:
        p,q=(a,b) if s<0 else (d,c)
        join([(p,-.9*w,B-.02),(p,.9*w,B-.02)],[(q,-roof,H),(q,roof,H)],
             paint if kind=='panel' and s<0 else glass,1.21 if s>0 else .89)
        # Painted pillars and window gaskets against the rear glass.
        for side in (-1,1):
            def edge(t,f):
                return (p+(q-p)*t+s*.012,side*(.90*w*(1-t)+roof*t)*f,B-.02+(H-B+.02)*t)
            join([edge(0,.91),edge(0,1)],[edge(1,.91),edge(1,1)],paint,.95)
        if s<0 and kind not in ('panel','pickup'):
            join([edge(.04,-.91),edge(.04,.91)],[edge(.12,-.91),edge(.12,.91)],black)
            if not classic:
                join([edge(.81,-.20),edge(.81,.20)],[edge(.91,-.20),edge(.91,.20)],'bd2b26')
        def pane(t,u,offset=0):
            return ((a+(d-a)*t)*(1-u)+(b+(c-b)*t)*u,s*((1-u)*w*.91+u*roof+offset),B-.022+(H-B+.022)*u)
        join([pane(0,0),pane(1,0)],[pane(0,1),pane(1,1)])
        limits=[.08,.51,.95] if kind in ('sedan','rally','taxi') else [.06,.32,.62,.95] if kind in ('van','wagon','suv') else [.65,.96] if kind=='panel' else [.1,.94]
        for i,j in zip(limits,limits[1:]):
            join([pane(i,.09,.012),pane(j-.035,.09,.012)],[pane(i,.91,.012),pane(j-.035,.91,.012)],'243441')
            u=pane(i,.1)[0]
            box(u,u+.14,s*w,s*(w+.012),B-.15,B-.115,silver)
        box(d-.19,d-.06,s*.91*w,s*(w+.084),B+.03,B+.115,black)
        box(-wb/2+.39,wb/2-.39,s*w,s*(w+.008),floor+.09,floor+.145,black)
        if kind in ('wagon','suv'):
            box(b,c,s*roof*.82,s*roof*.89,H,H+.055,black)
        if kind in ('rally','wing'):
            box(-l+.13,-l+.21,s*.56,s*.62,B-.03,B+.19,black)
    box(b,c,-roof,roof,H-.04,H,'e6e3d9' if kind=='mini' else paint)
    if kind=='pickup': box(-l+.16,a-.04,-w*.8,w*.8,B,B+.026,'282a2e')
    if kind=='taxi': box(-.29,.02,-.33,.33,H,H+.14,'fff0ac')
    if kind in ('rally','wing'): box(-l+.04,-l+.28,-w,w,B+.18,B+.245,paint)
    if kind=='rally': box(.93,1.31,-.26,.26,B,B+.078,black)
    # Tyres and inset alloy hubs
    for x in [-wb/2,wb/2]:
        for s in [-1,1]:
            def rim(r,offset):
                return [(x+wheel*r*cos(t),s*(w+offset),wheel*(1+r*sin(t))) for t in np.arange(20)*pi/10]
            for r,offset,col,tag in [(1.10,.012,'13141a',0),(1,.031,'242429',0),(.69,.034,silver,5),(.56,.036,'353740',4),(.23,.04,silver,5)]:
                face(rim(r,offset),col,1,tag)
            for j in range(0,20,4):
                face([rim(.18,.041)[j],rim(.6,.041)[j],rim(.6,.041)[j+1]],silver,1,5)
            p,q=rim(1,.03),rim(1,-.22)
            for j in range(20): join([p[j-1],p[j]],[q[j-1],q[j]],black)
    return np.array(tris),np.array(colors,np.uint8).view(np.int32).ravel()

def render(model,geo,angle,elevation,step):
    triangles,colors=geo
    _,L,W,*_=model
    sn,cs=sin(angle),cos(angle)
    up,flat=sin(radians(elevation)),cos(radians(elevation))
    view=np.array([[-sn,cs,0],[-cs*up,-sn*up,-flat],[cs*flat,sn*flat,-up]])
    p=triangles@view.T
    # Render with 3x coverage sampling and preserve crisp material boundaries.
    low=np.floor(p[:,:,:2].min((0,1))/step).astype(int)-3
    w,h=np.ceil(p[:,:,:2].max((0,1))/step).astype(int)-low+3
    p[:,:,:2]=(p[:,:,:2]/step-low)*3-.5
    p=np.ascontiguousarray(p,np.float32)
    rgba=np.zeros((h*3,w*3,4),np.uint8)
    depth=np.full(rgba.shape[:2],100,np.float32)
    raster(int(w*3),int(h*3),len(colors),*[ctypes.c_void_p(a.ctypes.data) for a in (p,colors,rgba,depth)])
    coverage=(depth<100).reshape(h,3,w,3).sum((1,3))
    rgb=rgba[:,:,:3].reshape(h,3,w,3,3).sum((1,3))/np.maximum(coverage,1)[:,:,None]
    tag=rgba[1::3,1::3,3].copy()
    solid=coverage>=4
    X,Y=np.meshgrid((np.arange(w)+low[0]+.5)*step,(np.arange(h)+low[1]+.5)*step/up)
    shadow=(np.abs(Y*cs-X*sn)<L*.49)&(np.abs(Y*sn+X*cs)<W*.5)
    idx=lut[tuple((rgb/8).astype(int).transpose(2,0,1))]
    idx[~solid]=0
    tag[~solid]=0
    idx[shadow&~solid]=223
    yy,xx=np.nonzero(idx)
    i,j=xx.min(),xx.max()+1
    t,b=yy.min(),yy.max()+1
    return idx[t:b,i:j],tag[t:b,i:j],i+low[0],t+low[1],round(step*4096)

def store(frame):
    img,tags,x0,y0,upx=frame
    h,w=img.shape
    assert h<=79 and max(-x0,x0+w)*upx<=60*256
    cols=bytearray()
    pixels=bytearray()
    runs=bytearray()
    for x in range(w):
        ys=np.nonzero(img[:,max(x-2,0):x+3])[0]
        t,e=(ys.min(),ys.max()+1) if len(ys) else (0,0)
        cols.extend(struct.pack('<HBB',len(pixels),t,e))
        pixels.extend(img[t:e,x].tobytes())
        for tag in tags[t:e,x].tolist():
            if runs and runs[-1]>>5==tag and runs[-1]&31!=31:
                runs[-1]+=1
            else:
                runs.append(tag<<5)
    assert len(runs)<=2048 and len(pixels)<15000
    table=len(pack)
    pack.extend(struct.pack('<I',table+4+4*w)+cols+pixels+bytes(8))
    pack.extend(bytes(-len(pack)%4))
    mask=len(mods)
    mods.extend(struct.pack('<HH',len(runs),0)+compress(runs))
    mods.extend(bytes(len(mods)%2))
    desc='  {%d,%d,%d,%d,%d,0},'%(w,h,x0,y0,upx)
    return table,mask,desc

def relocate(data,n,extra):
    # Make room for the additional 100 frame references per model.
    dst=bytearray(data[:3900*4]+bytes(extra)+data[3900*4:])
    addresses=np.frombuffer(dst,'<u4',n,0)
    addresses[addresses!=0]+=extra
    return dst

def put(path,content):
    path=Path(path)
    if not path.exists() or path.read_bytes()!=content:
        path.write_bytes(content)

if __name__=='__main__':
    base=Path('build/base')
    src=(base/'assets.c').read_text()
    header=(base/'assets.h').read_text()
    old=int(re.search(r'#define SPR_NFRAMES (\d+)',header)[1])
    count=100*len(models)
    assert old+count<=16384 and len(models)==30
    pack=relocate((base/'sprpack.bin').read_bytes(),old+count,count*4)
    for address in set(np.frombuffer(pack,'<u4',old+count).tolist())-{0}:
        struct.pack_into('<I',pack,address,struct.unpack_from('<I',pack,address)[0]+count*4)
    pack.extend(bytes(-len(pack)%4))
    mods=relocate((base/'mods.bin').read_bytes(),3900+count,count*4)
    raster=ctypes.CDLL('build/fleet_raster.so').raster
    raster.restype=None
    pal=np.array(list(map(int,re.findall(r'\d+',src.split('spr_palette')[1].split('};')[0].split('{')[1]))))
    pal=(pal[:,None]>>np.array([0,5,10]))&31
    lut=np.empty((32,32,32),np.uint8)
    for r in range(32):
        rgb=np.stack(np.broadcast_arrays(r,*np.ogrid[:32,:32]),axis=-1)
        lut[r]=104+(((rgb[:,:,None,:]-pal[:-1])**2)*[3,4,2]).sum(-1).argmin(-1)
    sheet=Image.new('RGB',(5*174,6*68),'#858789')
    desc=[]; dims=[]; lamps=[]; names=[]; handling=[]; ids=[]
    for m,model in enumerate(models):
        name,L,W,H,B,wb,profile,paint,kind,grille,lamp,top=model
        geo=mesh(model)
        token='CAR_'+name.upper().replace(' ','_')
        ids.append('#define %s %d'%(token,3900+100*m))
        dims.append((round((L-.1)*8),round(W*8)))
        lamps.append((round((B-.23)*16),round((B-.19)*16),round(W*5.5),round(W*5.5),round(H*16)))
        names.append('"'+name.upper()+'"')
        mass=round(L*W*H*1.34)
        grip=12 if top>=60 else 9 if H>1.6 else 10
        handling.append((top,round(3*top-53),round(top/2),grip,grip-3,round(wb*17),13+mass//5,mass,round(24-mass/2)))
        # Share adjacent elevations and headings without changing the game frame IDs.
        for n,el,step in [(16,13,.056),(8,6,.083)]:
            views=[]
            for i in range(n+1):
                frame=render(model,geo,pi*i/n,el,step)
                views.append(store(frame))
                if n==16 and i in (5,15):
                    img=frame[0]
                    rgb=pal[np.maximum(0,img.astype(int)-104)]*255//31
                    rgb[img==0]=[133,135,137]
                    rgb[img==223]=[56,57,60]
                    sheet.paste(Image.fromarray(rgb.astype('u1')),(174*(m%5)+(0 if i==5 else 106),68*(m//5)+59-img.shape[0]))
            for level in range(2):
                for j in range(n*2+1):
                    table,mask,line=views[(j+1)//2]
                    offset=4*(3900+len(desc))
                    struct.pack_into('<I',pack,offset,table)
                    struct.pack_into('<I',mods,offset,mask)
                    desc.append(line)
    sheet.save('build/borough.png')
    assert len(desc)==count
    lines=src.splitlines()
    lines[3903:3903]=desc
    src='\n'.join(lines)+'\n'
    src=src.replace('spr_frames[%d]'%old,'spr_frames[%d]'%(old+count))
    for table,rows in [('car_lamps',lamps),('car_dims',dims)]:
        src=src.replace(table+'[39]',table+'[69]')
        end=src.index('};',src.index(table))
        src=src[:end]+'  '+''.join('{'+','.join(map(str,row))+'},' for row in rows)+'\n'+src[end:]
    header=re.sub(r'(#define \w+ )(\d+)',lambda m:m[1]+str(int(m[2])+count) if int(m[2])>=3900 else m[0],header)
    header=header.replace('CAR_NSETS 39','CAR_NSETS 69').replace('#define PED_PLAYER','\n'.join(ids)+'\n#define PED_PLAYER')
    put('src/assets.c',src.encode())
    put('src/assets.h',header.encode())
    put('src/borough.inc',(''.join('VEHICLE(%s,%s,%s)\n'%(line.split()[1],name,','.join(map(str,row))) for line,name,row in zip(ids,names,handling))).encode())
    put('build/sprpack.bin',pack)
    put('build/mods.bin',mods)
    print('Expanded sprite and tuning data',len(pack),len(mods))
