import sys, glob
from PIL import Image
import numpy as np
B=int(sys.argv[2])
for f in sorted(glob.glob(sys.argv[1]+'/*.png')):
    a0=np.array(Image.open(f)).astype(float); P=B+2; a=np.pad(a0,((P,P),(P,P),(0,0))); m=a[:,:,3]>0
    good=m.copy()
    for _ in range(B): good=good&np.roll(good,1,0)&np.roll(good,-1,0)&np.roll(good,1,1)&np.roll(good,-1,1)
    todo=m&~good
    while todo.any():
        acc=np.zeros(a.shape[:2]+(3,)); cnt=np.zeros(m.shape)
        for oy in (-1,0,1):
            for ox in (-1,0,1):
                g=np.roll(np.roll(good,oy,0),ox,1); v=np.roll(np.roll(a[:,:,:3],oy,0),ox,1); acc+=v*g[:,:,None]; cnt+=g
        fix=todo&(cnt>0)
        if not fix.any(): break
        a[:,:,:3][fix]=acc[fix]/cnt[fix][:,None]; good|=fix; todo&=~fix
    Image.fromarray(a[P:-P,P:-P].clip(0,255).astype('uint8')).save(f)
print('done',sys.argv[1])
