"""aligned\\NN.png -> HOUSES1\\NNN.png, one picture per sprite: 232 wide, bottom 120 rows = the ground diamond
(opaque), above it the part of the building that the sprite's hat covers (soft alpha), 16 spare rows on top.
Also built\\NN.png: every stage put together again the way the game draws it."""
import csv, glob, json, os, sys
import numpy as np
from PIL import Image, ImageFilter
sys.path.insert(0,'E:/Caesar2Updated/Caesar2Win/tools'); sys.argv=sys.argv[:1]
import export_buildings as eb
here=os.path.dirname(os.path.abspath(__file__)); R=os.path.join(here,'..'); B='E:/Caesar2Updated/Caesar2Win/BuildingExport'
pl=None
for n in ('PL8','Pl8','load_pl8','read_pl8','parse_pl8'):
    if hasattr(eb,n): pl=getattr(eb,n); break
P=pl('E:/Caesar2Updated/Caesar2Win/Game/HOUSES1.PL8') if pl else None
M=16; TOP=16; DIA=np.zeros((120,232)); yy,xx=np.mgrid[0:120,0:232]+.5
dd=1-np.abs(xx-116)/120-np.abs(yy-60)/60                          # the true diamond (half pitch 120 x 60)
DIA=np.clip(dd*53.7+.5,0,1)
os.makedirs(f'{R}/HOUSES1',exist_ok=True); os.makedirs(f'{R}/built',exist_ok=True)
def grow(m,r): return np.array(Image.fromarray((m*255).astype('uint8')).filter(ImageFilter.MaxFilter(2*r+1)))>127
def fill(c,ok,n=60):
    """spread good colours outward over the rest"""
    c=c.copy(); ok=ok.copy()
    for _ in range(n):
        if ok.all(): break
        a=np.zeros_like(c); k=np.zeros(ok.shape)
        for oy,ox in ((0,1),(0,-1),(1,0),(-1,0),(1,1),(-1,-1),(1,-1),(-1,1)):
            g=np.roll(np.roll(ok,oy,0),ox,1); v=np.roll(np.roll(c,oy,0),ox,1); a+=v*g[...,None]; k+=g
        f=~ok&(k>0); c[f]=a[f]/k[f][:,None]; ok|=f
    return c
def grass(c): r,g,b=c[...,0],c[...,1],c[...,2]; return (g>r*1.08)&(g>b*1.5)&(g>45)&(g<170)
ref=np.array(Image.open('E:/Caesar2Updated/Caesar2Win/Game/hd/CITYFIXT/014.png').convert('RGBA')).astype(float)
rm=ref[ref[...,3]>250][:,:3].mean(0); print('terrain grass',rm.round())
rows=[r for r in csv.DictReader(open(f'{B}/index.csv')) if r['zoom']=='zoom0' and r['building']=='house']
for r in rows:
    i=int(r['state'][:2]); idx=[int(v) for v in r['sprite_indices_row_major'].split(';')]; N=int(round(len(idx)**.5))
    orig=np.array(Image.open(f"{B}/{r['png']}").convert('RGBA')); orig[orig[...,3]==0]=0; oh,ow=orig.shape[:2]
    lay=[]                                                        # per cell: idx, diamond x,y from the canvas bottom-left
    for j,s in enumerate(idx):
        row,col=divmod(j,N); lay.append((s,row+col,(col-row)*30+(N-1)*30,(row+col)*15))
    W=N*60-2; H0=(N-1)*30+30
    # the exported picture is trimmed: find its place on the untrimmed canvas
    full=np.zeros((H0+90,W,4),'uint8'); offy=90
    hats={}; mats=[]
    for s,dep,x,y in sorted(lay,key=lambda t:t[1]):
        w,th,yl,base,roof=eb.decode_layers(P,s); ro=np.frombuffer(roof,'uint8').reshape(th,w)>0
        hats[s]=(yl,ro)
        ra=np.array(Image.open(f'{B}/raw/HOUSES1/{s:03d}.png').convert('RGBA')); assert ra.shape[:2]==(th,w),(ra.shape,th,w)
        t=full[offy+y-yl:offy+y+30,x:x+58]; a=ra[...,3]>0; t[a]=ra[a]
    best=min(((np.abs(full[ty:ty+oh,tx:tx+ow].astype(int)-orig).sum(),ty,tx) for ty in range(full.shape[0]-oh+1) for tx in range(W-ow+1)))
    assert best[0]==0,(i,best)
    ty,tx=best[1:]
    al=np.array(Image.open(f'{R}/aligned/{i:02d}.png')).astype(float)
    C=np.zeros((full.shape[0]*4+64,W*4+64,4)); oy,ox=ty*4+32-M,tx*4+32-M; C[oy:oy+al.shape[0],ox:ox+al.shape[1]]=al
    a=C[...,3]/255; col=C[...,:3]
    solid=a>.97; solid=~grow(~solid,2); col=fill(np.where(solid[...,None],col,0),solid,40)   # no background mixed into edges
    if i==5:                                                      # its tiled roof came out orange: the original's dark red
        bg=full.astype(float); k=np.kron((bg[...,0]>bg[...,1]*1.7)&(bg[...,3]>0),np.ones((4,4)))>0
        q=np.zeros(a.shape,bool); q[32:32+k.shape[0],32:32+k.shape[1]]=k; q=grow(q,6)&(col[...,0]>col[...,1]*1.45)&(col[...,0]>95)
        t0=bg[(bg[...,0]>bg[...,1]*1.7)&(bg[...,3]>0)][:,:3].mean(0); t1=col[q].mean(0); w5=np.array(Image.fromarray((q*255).astype('uint8')).filter(ImageFilter.GaussianBlur(1.2)))[...,None]/255.
        print('roof 05',t1.round(),'->',t0.round()); col=np.clip(col*(1+w5*(t0/t1-1)),0,255)
    g=grass(col)&solid
    if i<=13 and g.sum()>3000:                                    # plots' grass: the terrain's tone
        gm=col[g].mean(0); soft=np.array(Image.fromarray((g*255).astype('uint8')).filter(ImageFilter.GaussianBlur(2)))[...,None]/255.
        col=np.clip(col*(1+soft*(rm/gm-1)),0,255)
    out=np.zeros_like(C)
    for s,dep,x,y in sorted(lay,key=lambda t:t[1]):
        yl,ro=hats[s]; X,Y=x*4+32,(offy+y)*4+32; h=(30+yl)*4+TOP
        c=col[Y+120-h:Y+120,X:X+232]; aa=a[Y+120-h:Y+120,X:X+232]
        m=np.zeros((h,232),bool); m[TOP:]=np.kron(ro,np.ones((4,4),bool))
        if ro.any():
            core=m.copy(); m=grow(m,2 if 20<=i<=25 else 12 if i>=30 else 4)
            if 20<=i<=25:                                         # the lawn the generator put round the plot
                inner=~grow(~(m|np.pad(np.ones((118,232),bool),((h-118,0),(0,0)))),9); lawn=grow((c[...,1]>c[...,0]*.97)&(c[...,1]>c[...,2]*1.3)&(c[...,1]>40),1)&~inner
                aa=np.where(lawn,0,aa)
        A=np.where(m,aa,0); A=np.array(Image.fromarray((m*255).astype('uint8')).filter(ImageFilter.GaussianBlur(.8)))/255.*aa*(m) if ro.any() else A
        A[-120:]=np.maximum(A[-120:],DIA)
        im=np.dstack([c,A*255]).clip(0,255).round().astype('uint8'); Image.fromarray(im).save(f'{R}/HOUSES1/{s:03d}.png')
        t=out[Y+120-h:Y+120,X:X+232]; t[...,:3]=t[...,:3]*(1-A[...,None])+c*A[...,None]; t[...,3]=t[...,3]*(1-A)+A*255
    o=out[ty*4+32-8:(ty+oh)*4+32+8,tx*4+32-8:(tx+ow)*4+32+8]; al8=np.maximum(o[...,3:],1)/255
    Image.fromarray(np.dstack([o[...,:3]/np.where(o[...,3:]>0,al8,1),o[...,3]]).clip(0,255).astype('uint8')).save(f'{R}/built/{i:02d}.png')
    hole=(a[32:,:][...]<.5)
    print(r['state'],'cells',len(idx),'hat rows',[hats[s][0] for s in idx],'trim',ty,tx)
