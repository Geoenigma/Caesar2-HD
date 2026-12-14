"""CITYTOP1 49-52 (gate roofs) and 53-58 (aqueduct arches over a road), which the game draws over people under
them: cut from the HD gate (BUILD1B 20-23) and arch (CITYFIXT 112-117) so that they match."""
import os
import numpy as np
from PIL import Image, ImageFilter
here=os.path.dirname(os.path.abspath(__file__)); R=os.path.join(here,'..'); ROOT='E:/Caesar2Updated/Caesar2Win'; os.makedirs(f'{R}/CITYTOP1',exist_ok=True)
raw=lambda s,i:np.array(Image.open(f'{ROOT}/BuildingExport/raw/{s}/{i:03d}.png').convert('RGBA'))[...,3]>0
grow=lambda m,r:np.array(Image.fromarray((m*255).astype('uint8')).filter(ImageFilter.MaxFilter(2*r+1)))>127
k4=lambda m:np.kron(m,np.ones((4,4),bool))
for t in range(49,59):
    if t<53: sh,i,dx,dy,hd,top=('BUILD1B',t-29,0,1,f'{R}/BUILD1B',16)
    else: sh,i,dx,dy,hd,top=('CITYFIXT',t+59,16 if t<56 else 0,0,f'{ROOT}/AssetExport/hd/CITYFIXT',0)
    m=raw('CITYTOP1',t); p=raw(sh,i); h,w=m.shape; P=np.zeros((h,w),bool); q=p[dy:dy+h,dx:dx+w]; P[:q.shape[0],:q.shape[1]]=q
    a=np.array(Image.open(f'{hd}/{i:03d}.png').convert('RGBA')).astype(float); c=np.zeros((h*4,w*4,4)); s=a[top+dy*4:top+(dy+h)*4,dx*4:(dx+w)*4]; c[:s.shape[0],:s.shape[1]]=s
    M=k4(m)|(grow(k4(m),4)&~k4(P)); M=np.array(Image.fromarray((M*255).astype('uint8')).filter(ImageFilter.GaussianBlur(.8)))/255.
    c[...,3]*=M; Image.fromarray(c.clip(0,255).astype('uint8')).save(f'{R}/CITYTOP1/{t:03d}.png')
print('10 overlays')
