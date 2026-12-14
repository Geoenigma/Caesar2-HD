"""The generator darkened the grass in a ~7 px strip along each tile's lower (SW, SE) edges, and a
little along the upper ones.  Measure the mean grass brightness by distance from each edge over the
plain grass tiles and divide that profile out of every tile's grass (greenness-weighted)."""
from PIL import Image
import numpy as np, glob, os
D='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen/CITYFIXT'
y,x=np.mgrid[0:120,0:232]
dist=(1-(np.abs(x+0.5-116)/120+np.abs(y+0.5-60)/60))/np.sqrt(1/120**2+1/60**2)
lum=lambda a:0.3*a[:,:,0]+0.59*a[:,:,1]+0.11*a[:,:,2]
greenw=lambda a:np.clip((a[:,:,1]-np.maximum(a[:,:,0],a[:,:,2])-4)/14,0,1)
sides={'NW':(x<116)&(y<60),'NE':(x>=116)&(y<60),'SW':(x<116)&(y>=60),'SE':(x>=116)&(y>=60)}
plain=[14,15,32,33,34,35,36,37,38,39,40,41,42,44,45]
P={i:np.array(Image.open(f'{D}/{i:03d}.png')).astype(float) for i in plain}
bins=np.arange(-3,14,1.0); corr=np.ones((120,232))
for s,m in sides.items():
    prof=[]
    for b in bins:
        v=np.concatenate([lum(a)[m&(dist>=b)&(dist<b+1)&(greenw(a)>0.5)] for a in P.values()]); prof.append(v.mean())
    prof=np.array(prof); ref=prof[-4:].mean(); c=ref/prof; c[-4:]=1
    print(s,np.round(c,3))
    corr[m]=np.interp(dist[m],bins+0.5,c,left=c[0],right=1)
for f in sorted(glob.glob(D+'/*.png')):
    a=np.array(Image.open(f)).astype(float); w=np.clip(greenw(a)*1.5,0,1)
    a[:,:,:3]*=(1+w*(corr-1))[:,:,None]
    Image.fromarray(a.clip(0,255).round().astype('uint8')).save(f)
print('done')
