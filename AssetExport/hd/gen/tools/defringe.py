import sys, glob
from PIL import Image
import numpy as np
tot=0
for f in sorted(glob.glob(sys.argv[1]+'/*.png')):
    a=np.array(Image.open(f)).astype(float); m=a[:,:,3]>0
    inner=m.copy()
    for _ in range(2): inner=inner&np.roll(inner,1,0)&np.roll(inner,-1,0)&np.roll(inner,1,1)&np.roll(inner,-1,1)
    band=m&~inner; r,g,b=a[:,:,0],a[:,:,1],a[:,:,2]
    bad=band&(r-g>25)&(b-g>25)
    n=int(bad.sum()); tot+=n
    for _ in range(8):
        if not bad.any(): break
        good=m&~bad; acc=np.zeros(a.shape[:2]+(3,)); cnt=np.zeros(bad.shape)
        for oy in (-1,0,1):
            for ox in (-1,0,1):
                gg=np.roll(np.roll(good,oy,0),ox,1); v=np.roll(np.roll(a[:,:,:3],oy,0),ox,1); acc+=v*gg[:,:,None]; cnt+=gg
        fix=bad&(cnt>0); a[:,:,:3][fix]=acc[fix]/cnt[fix][:,None]; bad&=~fix
    Image.fromarray(a.clip(0,255).astype('uint8')).save(f)
print(sys.argv[1], 'fixed', tot)
