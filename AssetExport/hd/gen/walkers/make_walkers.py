"""HD walkers that face the way they walk (LTLMEN1B).

The game picks a walker's picture as  set + 3 * heading + step, headings on screen being
right-up, right, right-down, down, left-down, left, left-up, up, steps: stride, passing, stride
(0x4B83CD).  The HD sheet drew nearly every one facing right and towards us, so whoever walked left or
away seemed to walk backwards.  Each set is rebuilt here from a few of its own pictures in one outfit:
as they are for right / down, mirrored for left, and turned round (hair instead of the face, a plain
back) for the headings that lead away.  Run:  python make_walkers.py  -> out/NNN.png, 64 x 64."""
import os, numpy as np
from PIL import Image
D=os.path.dirname(os.path.abspath(__file__)); SRC=os.path.join(D,'source_2026-12-13'); OUT=os.path.join(D,'out'); os.makedirs(OUT,exist_ok=True)
# set: (stride, passing or None = made from the stride, other stride), colour the back of the head takes, is it a soldier
SETS={0:((3,None,5),(74,46,28),0),27:((41,None,42),(70,44,28),0),54:((70,76,77),(84,46,26),0),81:((98,None,102),(62,64,78),0),
      110:((118,121,119),(150,118,66),1),137:((157,159,145),(78,52,32),0),166:((179,180,178),(80,50,30),0)}
H=62; HEADX=33
def load(n): return np.asarray(Image.open(os.path.join(SRC,'%03d.png'%n)).convert('RGBA')).astype(float)
def box(a):
    m=a[...,3]>60; ys=np.where(m.sum(1)>1)[0]; xs=np.where(m.sum(0)>0)[0]; return xs[0],ys[0],xs[-1]+1,ys[-1]+1
def prem(a): a=a.copy(); a[...,:3]*=a[...,3:]/255; return a
def unprem(a): a=a.copy(); k=np.maximum(a[...,3:],1)/255; a[...,:3]=np.where(a[...,3:]>0,a[...,:3]/k,0); return np.clip(a,0,255)
def resize(a,w,h): return np.stack([np.asarray(Image.fromarray(a[...,i].astype(np.float32),'F').resize((w,h),Image.LANCZOS)) for i in range(4)],-1)
def headx(a):
    n=max(3,int(a.shape[0]*.17)); w=(a[:n,:,3]>90).sum(0); return (w*np.arange(a.shape[1])).sum()/max(1,w.sum())
def clean(a):
    """bits of the old background that stayed with the figure (dark green-grey feet, shadow blobs)"""
    r,g,b=a[...,0],a[...,1],a[...,2]; h=a.shape[0]; low=np.arange(h)[:,None]>h*.72
    blob=low&(b>r*1.02)&(a[...,3]>0); a[blob,3]=0
    foot=low&(np.arange(h)[:,None]>h*.88)&(g>r*.92)&(a[...,3]>0)          # a foot lost to the green: leather
    l=(r*.3+g*.6+b*.1)[foot]; a[foot,0]=70+l*.9; a[foot,1]=42+l*.6; a[foot,2]=26+l*.4
    return a
def figure(n):
    a=load(n); x0,y0,x1,y1=box(a); a=clean(a[y0:y1,x0:x1].copy()); k=H/a.shape[0]
    return np.clip(resize(prem(a),max(4,round(a.shape[1]*k)),H),0,255)     # premultiplied from here on
def passing(f):
    """legs together: the part below the hem drawn in towards the body's middle"""
    hem=int(H*.66); out=f.copy(); hx=headx(f); w=f.shape[1]; xs=np.arange(w)
    for y in range(hem,H):
        t=min(1,(y-hem)/(H*.14)); k=1-.5*t; s=hx+(xs-hx)/k                   # sample wider = draw narrower
        i=np.floor(s).astype(int); fr=s-i; ok=(i>=0)&(i<w-1); row=np.zeros((w,4))
        row[ok]=f[y,i[ok]]*(1-fr[ok,None])+f[y,i[ok]+1]*fr[ok,None]; out[y]=row
    return out
def back(f,hair,soldier):
    a=unprem(f); h,w=a.shape[:2]; r,g,b,al=[a[...,i] for i in range(4)]; lum=r*.3+g*.59+b*.11; y=np.arange(h)[:,None]*np.ones((1,w)); x=np.arange(w)[None,:]*np.ones((h,1)); hx=headx(f)
    sat=(r-b); skin=(r>g*1.12)&(sat>28)&(al>40)
    head=(y<h*(.245 if soldier else .205))&(al>30)
    if soldier: face=head&(y>h*.085)&~((r>g*2.2)&(r>90))
    else: face=head&(skin|(lum>95))&~((g>r*1.02))
    t=np.clip(lum/170,.25,1.15)
    shade=np.clip(1.05-.16*((x-hx)/(h*.07))**2,.6,1.1)*np.where(y>h*.17,.85,1)
    for i in range(3): a[...,i]=np.where(face,hair[i]*(.62+.45*t)*shade,a[...,i])
    neck=(not soldier)&(y>=h*.185)&(y<h*.215)&(abs(x-hx)<h*.045)&(al>30)
    for i,v in enumerate((176,112,76)): a[...,i]=np.where(neck,v*.9,a[...,i])
    if not soldier:
        half=h*.115
        for yy in range(int(h*.215),int(h*.45)):
            c=(abs(x[yy]-hx)<half)&(al[yy]>90); warm=(r[yy]>g[yy]*1.28)
            if yy>h*.40: warm&=lum[yy]>105                                    # the belt stays
            cloth=c&~warm
            if cloth.sum()<2:
                cloth=(al[yy]>90)&~warm
                if cloth.sum()<2: continue
            col=np.median(a[yy,cloth,:3],0); k=c&warm
            a[yy,k,:3]=col*(.94+.05*np.sin(x[yy,k]*1.7)[:,None])
            m=c&(abs(x[yy]-hx)<1.2); a[yy,m,:3]*=.9                            # the fold down the back
    return prem(a)
def place(f):
    c=np.zeros((64,64,4)); dx=HEADX-headx(f); x=int(round(dx)); w=f.shape[1]
    a0=max(0,-x); a1=min(w,64-x); c[64-H-1:63,x+a0:x+a1]=f[:,a0:a1]; return c
def save(c,n): Image.fromarray(np.round(unprem(c)).astype(np.uint8),'RGBA').save(os.path.join(OUT,'%03d.png'%n))
for base,(trio,hair,sol) in SETS.items():
    A=figure(trio[0]); B=figure(trio[2]); M=figure(trio[1]) if trio[1] else passing(A)
    front=[place(v) for v in (A,M,B)]; rear=[place(back(v,hair,sol)) for v in (A,M,B)]
    mir=lambda c:c[:,::-1]
    for d,fr in enumerate((rear,front,front,front,[mir(c) for c in front],[mir(c) for c in front],[mir(c) for c in rear],rear)):
        for s in range(3): save(fr[s],base+3*d+s)
print(len(os.listdir(OUT)))
