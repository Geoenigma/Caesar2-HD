"""Give every HD tile the true diamond outline instead of the original's 4x staircase.
The tiles sit on a 60x30 lattice (240x120 at 4x); the original's rows (2, 6, ... 58 px) are that
diamond sampled at row centres, so the HD edge is the straight line |x-116|/120 + |y-60|/60 = 1.
Pixels the staircase cut off inside that line (and a 3 px margin outside it, for the game's blending)
are filled from half a stair further along the same edge: same distance from the edge, inside the old
cut, so lines that meet the edge (deck, kerb, bank) carry on straight.  Alpha = coverage of the line."""
import sys, glob
from PIL import Image
import numpy as np
D=sys.argv[1]
y,x=np.mgrid[0:120,0:232]; X=x+0.5-116; Y=y+0.5-60
dist=(1-(np.abs(X)/120+np.abs(Y)/60))/np.sqrt(1/120**2+1/60**2)   # px inside the line (+) / outside (-)
# along-edge half-stair shift per quadrant, toward the middle of that edge
sx=np.where(X<0,1,-1); sy=np.where(Y<0,1,-1)             # unit inward signs
# edge direction for quadrant: (+-2,-+1); pick the sign that moves toward the edge's middle
toward_mid=np.where(np.abs(X)/120 > np.abs(Y)/60, 1, -1)  # nearer the side corner -> move toward the top/bottom corner
dx=np.where(toward_mid>0, sx*4, -sx*4); dy=np.where(toward_mid>0, -sy*2*-1, sy*2*-1)
# toward the top/bottom corner along the edge: x toward 0 (sx) and y away from centre (-sy)
dx=np.where(toward_mid>0, sx*4, -sx*4); dy=np.where(toward_mid>0, -sy*2, sy*2)
need_all=dist>-3
for f in sorted(glob.glob(D+'/*.png')):
    a=np.array(Image.open(f)).astype(float); valid=a[:,:,3]>0
    todo=need_all&~valid
    for k in (1,3):
        yy=np.clip(y+dy*k,0,119); xx=np.clip(x+dx*k,0,231)
        ok=todo&valid[yy,xx]
        a[ok,:3]=a[yy[ok],xx[ok],:3]; valid=valid|ok; todo&=~ok
    while todo.any():                                         # what no shift reaches: neighbour average
        acc=np.zeros((120,232,3)); cnt=np.zeros((120,232))
        for oy in (-1,0,1):
            for ox in (-1,0,1):
                g=np.roll(np.roll(valid,oy,0),ox,1); v=np.roll(np.roll(a[:,:,:3],oy,0),ox,1); acc+=v*g[:,:,None]; cnt+=g
        fix=todo&(cnt>0)
        if not fix.any(): break
        a[fix,:3]=acc[fix]/cnt[fix][:,None]; valid|=fix; todo&=~fix
    a[:,:,3]=np.clip(dist+0.5,0,1)*255
    Image.fromarray(a.clip(0,255).round().astype('uint8')).save(f)
print('done')
