"""Even out the grass across tiles: every tile's sunlit grass is brought to one brightness and hue with
a smooth per-tile gain field (normalised blur of the sunlit grass, sigma 14 px), then the average
brightness profile across the outline (0-14 px from the edge, all tiles) is levelled.  Trees, shadows,
roads and water keep their shading relative to the grass around them."""
from PIL import Image
import numpy as np, glob, os
G='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen'; SRC=G+'/backup_before_flatten'; DST=G+'/CITYFIXT'
def gauss(a,s):
    r=int(3*s); k=np.exp(-np.arange(-r,r+1)**2/(2*s*s)); k/=k.sum()
    p=np.pad(a,((r,r),(r,r)),mode='edge')
    p=np.apply_along_axis(lambda v:np.convolve(v,k,'valid'),1,p)
    return np.apply_along_axis(lambda v:np.convolve(v,k,'valid'),0,p)
greenw=lambda a:np.clip((a[:,:,1]-np.maximum(a[:,:,0],a[:,:,2])-4)/14,0,1)
lum=lambda a:0.3*a[:,:,0]+0.59*a[:,:,1]+0.11*a[:,:,2]
y,x=np.mgrid[0:120,0:232]
dist=(1-(np.abs(x+0.5-116)/120+np.abs(y+0.5-60)/60))/np.sqrt(1/120**2+1/60**2)
inside=dist>-2
files=sorted(glob.glob(SRC+'/*.png'))
def sunlit(a):
    w=(greenw(a)>0.5)&(dist>0)
    if w.sum()<60: return None
    L=lum(a)[w]; lo,hi=np.percentile(L,25),np.percentile(L,97)
    return w&(lum(a)>=lo)&(lum(a)<=hi)
plain=[14,15,32,33,34,35,36,37,38,39,40,41,42,44,45]
ref=[]
for i in plain:
    a=np.array(Image.open(f'{SRC}/{i:03d}.png')).astype(float); s=sunlit(a); ref.append(a[s][:,:3].mean(0))
T=np.mean(ref,0); TL=0.3*T[0]+0.59*T[1]+0.11*T[2]; print('target',T.round(1),round(TL,1))
out={}
for f in files:
    a=np.array(Image.open(f)).astype(float); s=sunlit(a)
    if s is None: out[f]=a; continue
    sw=gauss(s.astype(float),14)
    if s.sum()<400: sw=np.maximum(sw,1e-3)
    field=np.stack([gauss(a[:,:,c]*s,14) for c in range(3)],2)/np.maximum(sw,1e-3)[:,:,None]
    # where little sunlit grass is near, fall back to the tile's own sunlit mean
    m=a[s][:,:3].mean(0); k=np.clip(sw/0.15,0,1)[:,:,None]; field=field*k+m*(1-k)
    gain=np.clip(T/np.maximum(field,1),0.75,1.3)
    w=np.clip(greenw(a)*1.5,0,1)[:,:,None]
    a[:,:,:3]=a[:,:,:3]*(1+w*(gain-1)); out[f]=a
# edge profile: mean sunlit-grass brightness by distance from the outline, over all tiles
bins=np.arange(-2,16); prof=[]
for b in bins:
    v=[]
    for f,a in out.items():
        s=sunlit(a) if os.path.basename(f)[:3] not in () else None
        if s is None: continue
        sel=s&(dist>=b)&(dist<b+1); v.append(lum(a)[sel])
    v=np.concatenate(v); prof.append(v.mean() if len(v) else TL)
prof=np.array(prof); print('edge profile',prof.round(1))
corr=np.interp(dist,bins+0.5,TL/prof); corr=np.where(dist>15,1,corr)
for f,a in out.items():
    w=np.clip(greenw(a)*1.5,0,1)
    a[:,:,:3]=a[:,:,:3]*(1+w*(corr-1))[:,:,None]
    Image.fromarray(a.clip(0,255).round().astype('uint8')).save(DST+'/'+os.path.basename(f))
print('done')
