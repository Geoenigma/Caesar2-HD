"""Cuts a repainted sheet back into out\\PEOPLE.   python import_sheet.py <picture>            the whole sheet (24 x 6)
   python import_sheet.py <picture> <0-5>      one person's sheet (8 x 3)        ... out=<folder>  write somewhere else
Any overall size, PNG or JPEG. The ground must still be one flat colour; the figures may have moved a little."""
import sys, os, shutil, time, numpy as np
from PIL import Image
from make_citizens import cells, small, blur, rs, OUT, CW, CUT, D
def key(a):
    """premultiplied RGBA of a piece painted on a flat ground (the ground's colour is taken from the piece's rim)"""
    rim=np.concatenate([a[:,:5].reshape(-1,3),a[:,-5:].reshape(-1,3)]); bg=np.median(rim,0); d=np.sqrt(((a-bg)**2).sum(-1)); b=int(np.argmax(bg)); o=[i for i in range(3) if i!=b]
    cast=(a[...,b]-np.maximum(a[...,o[0]],a[...,o[1]]))/max(1.,bg[b]-max(bg[o[0]],bg[o[1]]))          # 1 = pure ground, 0 = nothing of it
    al=np.where(cast>.10,np.clip(1-(cast-.10)/.62,0,1),1.); al=np.minimum(al,np.clip((d-16)/40,0,1)); solid=blur((al>.6)*1.,2.)>.97; al=np.where(solid&(cast<.25),1,al)
    c=(a-(1-al[...,None])*bg)/np.maximum(al,.2)[...,None]; lim=np.maximum(c[...,o[0]],c[...,o[1]])*1.06; c[...,b]=np.where(al<.98,np.minimum(c[...,b],lim),c[...,b]); return np.dstack([np.clip(c,0,255)*al[...,None],al*255]).astype(np.float32)
def biggest(m):
    """the figure: everything joined to the largest piece, found on a coarse grid"""
    g=m[:m.shape[0]//4*4,:m.shape[1]//4*4].reshape(m.shape[0]//4,4,m.shape[1]//4,4).any((1,3)); best=None; left=g.copy()
    while left.any():
        y,x=np.argwhere(left)[0]; q=np.zeros_like(g); q[y,x]=1
        while True:
            n=q.copy(); n[1:]|=q[:-1]; n[:-1]|=q[1:]; n[:,1:]|=q[:,:-1]; n[:,:-1]|=q[:,1:]; n&=g
            if (n==q).all(): break
            q=n
        left&=~q
        if best is None or q.sum()>best.sum(): best=q
    o=np.zeros_like(m)
    if best is not None: k=np.kron(best,np.ones((4,4),bool)); o[:k.shape[0],:k.shape[1]]=k
    return o
def run(path,person=None,out=OUT):
    S=Image.open(path).convert('RGB'); W,H,C=cells(person); kx,ky=S.width/W,S.height/H; M=10; F={}; off={}
    for n,(x,y) in C.items():
        p=S.crop((round((x-M)*kx),round((y-M)*ky),round((x+CW+M)*kx),round((y+256+M-4)*ky))).resize((CW+2*M,256+2*M-4),Image.LANCZOS); a=key(np.asarray(p).astype(float)); a[...]*=biggest(a[...,3]>90)[...,None]; F[n]=a
        ys,xs=np.where(a[...,3]>128); off[n]=(ys.max()+1-M,(a[...,3].sum(0)*np.arange(a.shape[1])).sum()/a[...,3].sum()-M) if len(ys)>300 else None
    miss=[n for n in off if off[n] is None]
    if miss: sys.exit('no figure found in picture(s) %s: nothing written'%miss)
    # the painter's sheet may be stretched a little: put every heading's lowest foot on the line, and its three steps share one shift
    for q in sorted({n//3 for n in F}):
        g=[q*3+s for s in range(3)]; dy=252-max(off[n][0] for n in g); dy=max(-12,min(12,dy))
        for n in g:
            full=np.zeros((256+64,256+64,4),np.float32); a=F[n]; Y=32+dy-M; X=32+CUT-M; y0=max(0,-Y); h=min(a.shape[0],320-Y); full[Y+y0:Y+h,X:X+a.shape[1]]=a[y0:h]; F[n]=full[32:288,32:288]
    os.makedirs(out,exist_ok=True)
    if out==OUT and os.listdir(OUT): k=os.path.join(D,'source','out_'+time.strftime('%Y%m%d_%H%M%S')); shutil.copytree(OUT,k); print('the pictures so far are kept in',k)
    for n,a in F.items(): small(a).save(os.path.join(out,'%03d.png'%n))
    print(len(F),'pictures written to',out)
if __name__=='__main__':
    a=[v for v in sys.argv[1:] if not v.startswith('out=')]; o=[v[4:] for v in sys.argv[1:] if v.startswith('out=')]
    if not a: sys.exit(__doc__)
    run(a[0],int(a[1]) if len(a)>1 else None,*(o or [OUT]))
