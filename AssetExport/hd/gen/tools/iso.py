"""Test renderer.  Tiles sit on the game's lattice: (c,r) -> origin ((c-r)*120, (c+r)*60) at 4x (30, 15 at 1x).
orig: the original sprites, 4x nearest (the game's own look).  hd: each output pixel takes the pixel of the
tile whose exact diamond (60x30 at 1x = 240x120 at 4x, centred in the 232x120 box) contains it."""
from PIL import Image
import numpy as np
O='E:/Caesar2Updated/Caesar2Win/AssetExport/sprites/CITYFIXT'; G='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen/CITYFIXT'
def ideal_mask(W=232,H=120):
    y,x=np.mgrid[0:H,0:W]; return (np.abs(x+0.5-W/2)/(W*30/58)+np.abs(y+0.5-H/2)/(H/2))<1
def _orig(i):
    t=Image.open(f'{O}/{i:03d}.png').convert('RGBA'); b=t.resize((232,120),Image.LANCZOS); b.putalpha(t.split()[3].resize((232,120),Image.NEAREST)); return b
def render(M, kind='hd', N=None, bg=(20,20,20), gdir=G):
    cells=list(M.keys()); N=N or (max(max(c,r) for c,r in cells)+1)
    W=(2*N)*120+240; H=(2*N)*60+120; offx=(N-1)*120+4
    if kind=='orig':
        im=Image.new('RGBA',(W,H),bg+(255,))
        for (c,r),t in sorted(M.items(),key=lambda p:p[0][0]+p[0][1]): tl=_orig(t); im.alpha_composite(tl,((c-r)*120+offx,(c+r)*60))
        return im.convert('RGB')
    ids=sorted(set(M.values())); stack=np.stack([np.array(Image.open(f'{gdir}/{i:03d}.png').convert('RGB')) for i in ids]); pos={i:k for k,i in enumerate(ids)}
    y,x=np.mgrid[0:H,0:W]
    a=(x+0.5-(offx+116))/120.0; b=(y+0.5-60)/60.0
    c=np.floor((a+b)/2+0.5).astype(int); r=np.floor((b-a)/2+0.5).astype(int)
    lut=-np.ones((N+2,N+2),int)
    for (cc,rr),t in M.items(): lut[cc,rr]=pos[t]
    ok=(c>=0)&(r>=0)&(c<N)&(r<N); k=np.where(ok,lut[np.clip(c,0,N+1),np.clip(r,0,N+1)],-1)
    def sample(cc,rr):
        kk=np.where((cc>=0)&(rr>=0)&(cc<N)&(rr<N),lut[np.clip(cc,0,N+1),np.clip(rr,0,N+1)],-1)
        lx=np.clip(x-((cc-r*0+0)-rr)*120-offx,0,231) if False else np.clip(x-((cc-rr)*120+offx),0,231)
        ly=np.clip(y-(cc+rr)*60,0,119)
        v=stack[np.clip(kk,0,None),ly,lx].astype(float); return kk,v
    kA,vA=sample(c,r)
    X=x+0.5-((c-r)*120+offx+116); Y=y+0.5-((c+r)*60+60)
    d=(1-(np.abs(X)/120+np.abs(Y)/60))/np.sqrt(1/120**2+1/60**2)
    nc=np.where(Y<0,np.where(X<0,c-1,c),np.where(X<0,c,c+1)); nr=np.where(Y<0,np.where(X<0,r,r-1),np.where(X<0,r+1,r))
    kB,vB=sample(nc,nr)
    w=np.clip(d+0.5,0,1); w=np.where(kB>=0,w,1.0)
    v=vA*w[:,:,None]+vB*(1-w[:,:,None])
    out=np.full((H,W,3),bg,np.uint8); sel=kA>=0
    out[sel]=v[sel].round().astype(np.uint8)
    return Image.fromarray(out)
