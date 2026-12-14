"""Line every generated building up with its original (scale + shift that correlate best inside the
original's outline) and write it on the original's canvas at x4: ..\\aligned\\NN.png (RGBA, alpha = not magenta)."""
import json, glob, os, sys
import numpy as np
from PIL import Image, ImageFilter
here=os.path.dirname(os.path.abspath(__file__)); R=os.path.join(here,'..')
src='E:/Caesar2Updated/Caesar2Win/BuildingExport/zoom0/01_house'
L=json.load(open(f'{R}/inputs/layout.json')); os.makedirs(f'{R}/aligned',exist_ok=True)
def key(a):
    """alpha and un-mixed colour from a magenta ground"""
    a=a.astype(float); r,g,b=a[...,0],a[...,1],a[...,2]
    m=np.clip((np.minimum(r,b)-g)/255.,0,1)                      # share of magenta
    m=np.where((np.abs(r-b)<90),m,0); al=1-np.clip((m-.12)/.70,0,1)
    k=np.clip(1-al,0,1)[...,None]; c=np.where(al[...,None]>.05,(a-k*np.array([255,0,255]))/np.maximum(al[...,None],.05),0)
    return np.clip(c,0,255),al
def ncc(A,B,w):
    s=0
    for c in range(3):
        a,b=A[...,c],B[...,c]; n=w.sum(); ma=(a*w).sum()/n; mb=(b*w).sum()/n
        s+=((a-ma)*(b-mb)*w).sum()/np.sqrt((((a-ma)**2)*w).sum()*(((b-mb)**2)*w).sum()+1e-6)
    return s/3
rep={}
for sh,d in L.items():
    G=Image.open(glob.glob(f'{R}/{sh}_out/**/generated_image.png',recursive=True)[0]).convert('RGB'); assert G.size==(d['W'],d['H'])
    for it in d['items']:
        o=Image.open(f"{src}/{it['name']}.png").convert('RGBA'); w,h=o.size; s=it['scale']; q=2
        bg=Image.new('RGBA',o.size,(120,110,90,255)); bg.alpha_composite(o)
        O=np.array(bg.convert('RGB').resize((w*q,h*q),Image.BICUBIC).filter(ImageFilter.GaussianBlur(1.2))).astype(float)
        W=(np.array(o.getchannel('A').resize((w*q,h*q),Image.NEAREST))>0).astype(float)
        cx,cy=it['x']+it['w']/2,it['y']+it['h']/2
        best=(-9,)
        def test(a,dx,dy,best):                       # a: generated size / guide size; dx,dy in logical px
            ww,hh=it['w']*a,it['h']*a; X,Y=cx+dx*s-ww/2,cy+dy*s-hh/2
            t=G.transform((w*q,h*q),Image.AFFINE,(ww/(w*q),0,X,0,hh/(h*q),Y),Image.BILINEAR)
            return t
        red=G.resize((G.width*q//s,G.height*q//s),Image.LANCZOS) if False else None
        # coarse: shrink the sheet once per scale, slide
        for a in np.arange(.86,1.261,.02):
            k=q/(s*a); g=G.crop((int(cx-it['w']*.85),int(cy-it['h']*1.0),int(cx+it['w']*.85),int(cy+it['h']*1.0)))
            ox,oy=int(cx-it['w']*.85),int(cy-it['h']*1.0)
            g=g.resize((round(g.width*k),round(g.height*k)),Image.BOX).filter(ImageFilter.GaussianBlur(1.0)); g=np.array(g).astype(float)
            bx,by=(cx-ox)*k-w*q/2,(cy-oy)*k-h*q/2
            st=2 if w<100 else 3; rg=range(-20,21,st)
            for ddy in rg:
                for ddx in rg:
                    x0,y0=round(bx+ddx),round(by+ddy)
                    if x0<0 or y0<0 or x0+w*q>g.shape[1] or y0+h*q>g.shape[0]: continue
                    v=ncc(O[::2,::2],g[y0:y0+h*q,x0:x0+w*q][::2,::2],W[::2,::2])
                    if v>best[0]: best=(v,a,a,(x0-bx)/k/s,(y0-by)/k/s)
        # fine: separate x / y scale and sub-pixel shift, coordinate descent
        def score(p):
            ax,ay,dx,dy=p; ww,hh=it['w']*ax,it['h']*ay; X,Y=cx+dx*s-ww/2,cy+dy*s-hh/2; n=3
            t=G.transform((w*q*n,h*q*n),Image.AFFINE,(ww/(w*q*n),0,X,0,hh/(h*q*n),Y),Image.BILINEAR).resize((w*q,h*q),Image.BOX).filter(ImageFilter.GaussianBlur(1.0))
            return ncc(O,np.array(t).astype(float),W)
        p=list(best[1:]); v=score(p)
        for step in (.02,.5),(.01,.25),(.005,.12):
            moved=True
            while moved:
                moved=False
                for i in range(4):
                    for sg in (-1,1):
                        r=p[:]; r[i]+=sg*(step[0] if i<2 else step[1])
                        if abs(r[0]/r[1]-1)>.05: continue
                        nv=score(r)
                        if nv>v+1e-5: p,v,moved=r,nv,True
        ax,ay,dx,dy=p; ww,hh=it['w']*ax,it['h']*ay; X,Y=cx+dx*s-ww/2,cy+dy*s-hh/2
        M=16                                                     # margin around the x4 canvas
        kx,ky=ww/(w*4),hh/(h*4)
        n=2; t=G.transform(((w*4+2*M)*n,(h*4+2*M)*n),Image.AFFINE,(kx/n,0,X-M*kx,0,ky/n,Y-M*ky),Image.BICUBIC)
        c,al=key(np.array(t)); pm=np.dstack([c*al[...,None],al*255]).clip(0,255).astype('uint8')
        out=Image.fromarray(pm,'RGBa').resize((w*4+2*M,h*4+2*M),Image.BOX).convert('RGBA'); out.save(f"{R}/aligned/{it['id']:02d}.png")
        rep[it['id']]=[round(z,4) for z in (v,ax,ay,dx,dy)]; print(it['name'],rep[it['id']],flush=True)
json.dump(rep,open(f'{R}/aligned/fit.json','w'))
