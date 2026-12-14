"""Aqueduct-over-road tiles 112-117: put the plain road tile's road (98 / 99) under the arch, so the
paving and kerbs continue exactly into the neighbouring road tiles.  The aqueduct's own shading (the
shadow under the deck) is carried over as a smooth brightness ratio."""
import sys; sys.path.insert(0, __file__.rsplit('/',1)[0] if '/' in __file__ else '.')
from PIL import Image, ImageDraw
import numpy as np
from underpoly import P
G='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen'
SRC=G+'/backup_before_smooth'; DST=G+'/CITYFIXT'
def gauss(a,s):
    r=int(3*s); k=np.exp(-np.arange(-r,r+1)**2/(2*s*s)); k/=k.sum()
    p=np.pad(a,((r,r),(r,r)),mode='edge')
    p=np.apply_along_axis(lambda v:np.convolve(v,k,'valid'),1,p)
    return np.apply_along_axis(lambda v:np.convolve(v,k,'valid'),0,p)
def polymask(pts,S=4):
    im=Image.new('L',(232*S,120*S),0); ImageDraw.Draw(im).polygon([(x*S,y*S) for x,y in pts],fill=255)
    return np.array(im.resize((232,120),Image.BOX)).astype(float)/255
lum=lambda a:a[:,:,:3]@[0.299,0.587,0.114]
for t in range(112,118):
    base=98 if t<115 else 99
    A=np.array(Image.open(f'{SRC}/{t:03d}.png')).astype(float); R=np.array(Image.open(f'{SRC}/{base:03d}.png')).astype(float)
    m=gauss(polymask(P[t]),2.0)
    w=polymask(P[t])*(A[:,:,3]>0)*(R[:,:,3]>0)
    la=gauss(lum(A)*w,9)/np.maximum(gauss(w,9),1e-3); lr=gauss(lum(R)*w,9)/np.maximum(gauss(w,9),1e-3)
    ratio=np.clip(la/np.maximum(lr,1),0.3,1.1)
    out=A.copy(); out[:,:,:3]=A[:,:,:3]*(1-m[:,:,None])+R[:,:,:3]*ratio[:,:,None]*m[:,:,None]
    out[:,:,3]=np.maximum(A[:,:,3],R[:,:,3]*(m>0.5))*(A[:,:,3]>0) if False else A[:,:,3]
    Image.fromarray(out.clip(0,255).astype('uint8')).save(f'{DST}/{t:03d}.png')
print('ok')
