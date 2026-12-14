"""Line every generated building up with its original (scale + shift that correlate best inside the original's
outline) and write it on the original's canvas at x4 with a 16 px margin: ..\\aligned\\<folder>__<state>.png
(RGBA).  register.py [sheet ...]"""
import json, glob, os, sys
from multiprocessing import Pool
import numpy as np
from PIL import Image, ImageFilter, ImageDraw, ImageOps
here=os.path.dirname(os.path.abspath(__file__)); R=os.path.join(here,'..')
src='E:/Caesar2Updated/Caesar2Win/BuildingExport/zoom0'
L=json.load(open(f'{R}/inputs/layout.json')); M=16
SKIP={('culture','08_praefecture/base'),('culture','14_grammaticus_school/base')}|{('plazas',f'33_garden/variant{i}') for i in range(4)}
MIRROR={'23_circus_maximus/EW_even_year_D':'23_circus_maximus/NS_even_year_D','23_circus_maximus/EW_odd_year_F':'23_circus_maximus/NS_odd_year_F'}
name=lambda k:k.replace('/','__')
def key(a):
    a=a.astype(float); r,g,b=a[...,0],a[...,1],a[...,2]
    m=np.clip((np.minimum(r,b)-g)/255.,0,1); m=np.where((np.abs(r-b)<90),m,0); al=1-np.clip((m-.12)/.70,0,1)
    k=np.clip(1-al,0,1)[...,None]; c=np.where(al[...,None]>.05,(a-k*np.array([255,0,255]))/np.maximum(al[...,None],.05),0)
    return np.clip(c,0,255),al
def unwhite(G):
    """a sheet that came back on white: the white that hangs together with the border becomes magenta"""
    a=np.array(G); w=Image.fromarray(((a.min(2)>243)*255).astype('uint8')).copy()
    for p in ((0,0),(G.width//2,G.height//2),(G.width-1,0),(0,G.height-1),(G.width-1,G.height-1)):
        if w.getpixel(p)==255: ImageDraw.floodfill(w,p,128)
    m=np.array(w)==128; a[m]=(255,0,255); return Image.fromarray(a)
def solid_key(G):
    '''purple inside a plot is not background: everything the border's magenta does not reach becomes opaque'''
    a=np.array(G).astype(int); m=((np.minimum(a[...,0],a[...,2])-a[...,1])>110)&(abs(a[...,0]-a[...,2])<90)
    w=Image.fromarray((m*255).astype('uint8')).copy(); ImageDraw.floodfill(w,(0,0),128); return np.array(w)==128
def ncc(A,B,w):
    s=0; n=w.sum()
    for c in range(3):
        a,b=A[...,c],B[...,c]; ma=(a*w).sum()/n; mb=(b*w).sum()/n
        s+=((a-ma)*(b-mb)*w).sum()/np.sqrt((((a-ma)**2)*w).sum()*(((b-mb)**2)*w).sum()+1e-6)
    return s/3
def sheet(sh):
    d=L[sh]; out=[]
    G=Image.open(max(glob.glob(f'{R}/out/{sh}/**/generated_image.png',recursive=True),key=os.path.getmtime)).convert('RGB')
    if np.array(G)[:4].min()>200 and np.array(G)[:4,:,1].mean()>200: G=unwhite(G); print(sh,'white ground')
    if G.size!=(d['W'],d['H']): G=G.resize((d['W'],d['H']),Image.LANCZOS)
    done=set()
    for it in d['items']:
        k0=it['key']
        if (sh,k0) in SKIP or k0 in MIRROR or k0 in done: continue
        done.add(k0); o=Image.open(f"{src}/{k0}.png").convert('RGBA'); w,h=o.size; s=it['scale']; q=2
        bg=Image.new('RGBA',o.size,(120,110,90,255)); bg.alpha_composite(o)
        O=np.array(bg.convert('RGB').resize((w*q,h*q),Image.BICUBIC).filter(ImageFilter.GaussianBlur(1.2))).astype(float)
        W=(np.array(o.getchannel('A').resize((w*q,h*q),Image.NEAREST))>0).astype(float)
        cx,cy=it['x']+it['w']/2,it['y']+it['h']/2
        def take(p,n,m=0):
            ax,ay,dx,dy=p; ww,hh=it['w']*ax,it['h']*ay; X,Y=cx+dx*s-ww/2,cy+dy*s-hh/2; kx,ky=ww/(w*n),hh/(h*n)
            return G.transform((w*n+2*m,h*n+2*m),Image.AFFINE,(kx,0,X-m*kx,0,ky,Y-m*ky),Image.BILINEAR if n<8 else Image.BICUBIC)
        def score(p): return ncc(O,np.array(take(p,q*3).resize((w*q,h*q),Image.BOX).filter(ImageFilter.GaussianBlur(1.0))).astype(float),W)
        best=(-9,)
        for a in (.94,.97,1,1.03,1.06):
            for dy in range(-6,7,2):
                for dx in range(-6,7,2):
                    v=ncc(O,np.array(take((a,a,dx,dy),q)).astype(float),W)
                    if v>best[0]: best=(v,[a,a,float(dx),float(dy)])
        p=best[1]; v=score(p)
        for st in (.02,1),(.01,.5),(.005,.25),(.0025,.12):
            moved=True
            while moved:
                moved=False
                for i in range(4):
                    for sg in (-1,1):
                        r=p[:]; r[i]+=sg*(st[0] if i<2 else st[1])
                        if abs(r[0]/r[1]-1)>.05: continue
                        nv=score(r)
                        if nv>v+1e-5: p,v,moved=r,nv,True
        t=take(p,8,2*M); c,al=key(np.array(t))
        if sh in ('plazas','gardens'):
            bg=solid_key(t); near=np.array(Image.fromarray((bg*255).astype('uint8')).filter(ImageFilter.MaxFilter(9)))>0
            al=np.where(near,al,1); c=np.where(near[...,None],c,np.array(t).astype(float))
        pm=np.dstack([c*al[...,None],al*255]).clip(0,255).astype('uint8')
        im=Image.fromarray(pm,'RGBa').resize((w*4+2*M,h*4+2*M),Image.BOX).convert('RGBA'); im.save(f"{R}/aligned/{name(k0)}.png")
        out.append((k0,round(v,3),[round(z,3) for z in p]))
        for e,n in MIRROR.items():
            if n==k0: ImageOps.mirror(im).save(f'{R}/aligned/{name(e)}.png'); out.append((e,'mirror',n))
    return sh,out
if __name__=='__main__':
    os.makedirs(f'{R}/aligned',exist_ok=True); fit=f'{R}/aligned/fit.json'; rep=json.load(open(fit)) if os.path.exists(fit) else {}
    with Pool(8) as P:
        for sh,o in P.imap_unordered(sheet,sys.argv[1:] or list(L)):
            for k,v,p in o: rep[k]=[v,p]; print(sh,k,v,p,flush=True)
    json.dump(rep,open(fit,'w'),indent=1)
