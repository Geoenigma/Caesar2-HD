"""Make both sides of every open joint the same picture.  Per direction one reference tile gives the
strip along its NW (or NE) edge; every tile open on that edge takes that strip there, and every tile open
on the opposite SE (or SW) edge takes the same strip folded across the joint along the run's own axis
(so a deck, kerb or bank running along the axis stays straight).  At the joint both tiles then show the
same pixels; the strip fades into the tile's own art between W0 and W1 px from the edge."""
import sys, glob, os
from PIL import Image
import numpy as np
G='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen'; SRC=G+'/backup_before_harmonize'; DST=G+'/CITYFIXT'
W0,W1=6.0,18.0
load=lambda i:np.array(Image.open(f'{SRC}/{i:03d}.png')).astype(float)
y,x=np.mgrid[0:120,0:232].astype(float); X=x+0.5-116; Y=y+0.5-60
K=np.sqrt(1/120**2+1/60**2)
dE={'NW':(1+X/120+Y/60)/K,'NE':(1-X/120+Y/60)/K,'SW':(1+X/120-Y/60)/K,'SE':(1-X/120-Y/60)/K}  # px inside, per edge line
quad={'NW':(X<0)&(Y<0),'NE':(X>=0)&(Y<0),'SW':(X<0)&(Y>=0),'SE':(X>=0)&(Y>=0)}
def bilinear(R,px,py):
    px=np.clip(px-0.5,0,230.999); py=np.clip(py-0.5,0,118.999); x0=np.floor(px).astype(int); y0=np.floor(py).astype(int); fx=(px-x0)[...,None]; fy=(py-y0)[...,None]
    return (R[y0,x0,:3]*(1-fx)*(1-fy)+R[y0,x0+1,:3]*fx*(1-fy)+R[y0+1,x0,:3]*(1-fx)*fy+R[y0+1,x0+1,:3]*fx*fy)
AQ=set(range(118,124))
def strip(R,edge,ref):
    """the reference's picture for this edge, in this tile's pixel coordinates.  Aqueducts (arches are
    not a flat texture, so they must not be folded) take the reference's own strip on every edge: their
    joints are then the straight piece's joint with itself, which is clean."""
    if edge in ('NW','NE') or ref in AQ: return R[:,:,:3]
    d=dE[edge]; s=d*np.sqrt(5)/2
    if edge=='SE': qx=x+0.5-120+s*2; qy=y+0.5-60+s*1          # across to the next tile's NW edge, back along (2,1)
    else:          qx=x+0.5+120-s*2; qy=y+0.5-60+s*1          # SW -> next tile's NE edge, back along (-2,1)
    return bilinear(R,qx,qy)
J={}
def add(ids,edges,ref):
    for i in ids:
        for e in edges: J.setdefault(i,{})[e]=ref
RIV_C,RIV_R=46,54
add(range(46,54),'NW SE'.split(),None); add(range(54,62),'NE SW'.split(),None)
add(list(range(62,66))+list(range(70,74)),'NE SE'.split(),None); add(list(range(66,70))+list(range(74,78)),'NW SW'.split(),None)
add(list(range(78,82))+list(range(90,94)),'NW NE'.split(),None); add(range(82,90),'SE SW'.split(),None)
for i in J:                                                  # rivers: c-axis edges from 46, r-axis from 54
    for e in J[i]: J[i][e]=RIV_C if e in ('NW','SE') else RIV_R
ROAD={98:'NE SW',99:'NW SE',100:'NE SE',101:'SE SW',102:'NW SW',103:'NW NE',104:'NE SE SW',105:'NW SE SW',106:'NW NE SW',107:'NW NE SE',108:'NW NE SE SW'}
for i,es in ROAD.items():
    for e in es.split(): J.setdefault(i,{})[e]=99 if e in ('NW','SE') else 98
for i in (94,95): J[i]={'NE':98,'SW':98,'NW':RIV_C,'SE':RIV_C}
for i in (96,97): J[i]={'NW':99,'SE':99,'NE':RIV_R,'SW':RIV_R}
for s in range(3):
    c,r=118+s,121+s
    J[112+s]={'NW':c,'SE':c,'SW':98}; J[115+s]={'NE':r,'SW':r,'SE':99}
    J[118+s]={'NW':c,'SE':c}; J[121+s]={'NE':r,'SW':r}
    J[124+s]={'SE':c}; J[127+s]={'SE':c,'SW':r}; J[130+s]={'SW':r}
refs={}
for i,es in sorted(J.items()):
    a=load(i); acc=np.zeros((120,232,3)); wsum=np.zeros((120,232)); best=np.full((120,232),1e9)
    for e,ref in es.items():
        R=refs.setdefault(ref,load(ref)); d=dE[e]
        w=np.clip((W1-d)/(W1-W0),0,1)*quad[e]
        S=strip(R,e,ref)
        acc+=S*w[...,None]; wsum+=w
    w=np.clip(wsum,0,1); S=acc/np.maximum(wsum,1e-6)[...,None]
    a[:,:,:3]=a[:,:,:3]*(1-w[...,None])+S*w[...,None]
    Image.fromarray(a.clip(0,255).round().astype('uint8')).save(f'{DST}/{i:03d}.png')
print('harmonized',len(J),'tiles')
