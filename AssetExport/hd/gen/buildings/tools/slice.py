"""aligned\\*.png -> ..\\<SHEET>\\NNN.png, one picture per sprite: 232 wide, the lowest 120 rows = the ground
diamond (opaque), above it what the sprite's hat covers (soft alpha), 16 spare rows on top.  ..\\built\\*.png:
every building put together again the way the game draws it."""
import csv, json, os, sys
import numpy as np
from PIL import Image, ImageFilter
sys.path.insert(0,'E:/Caesar2Updated/Caesar2Win/tools'); sys.argv=sys.argv[:1]
import export_buildings as eb
here=os.path.dirname(os.path.abspath(__file__)); R=os.path.join(here,'..'); ROOT='E:/Caesar2Updated/Caesar2Win'; B=ROOT+'/BuildingExport'
pl=next(getattr(eb,n) for n in ('PL8','Pl8','load_pl8','read_pl8','parse_pl8') if hasattr(eb,n))
M,TOP=16,16
yy,xx=np.mgrid[0:120,0:232]+.5; DIA=np.clip((1-np.abs(xx-116)/120-np.abs(yy-60)/60)*53.7+.5,0,1)
blur=lambda m,r:np.array(Image.fromarray((m*255).astype('uint8')).filter(ImageFilter.GaussianBlur(r)))/255.
grow=lambda m,r:np.array(Image.fromarray((m*255).astype('uint8')).filter(ImageFilter.MaxFilter(2*r+1)))>127
def fill(c,ok,n=40):
    c=c.copy(); ok=ok.copy()
    for _ in range(n):
        if ok.all(): break
        a=np.zeros_like(c); k=np.zeros(ok.shape)
        for oy,ox in ((0,1),(0,-1),(1,0),(-1,0),(1,1),(-1,-1),(1,-1),(-1,1)):
            g=np.roll(np.roll(ok,oy,0),ox,1); v=np.roll(np.roll(c,oy,0),ox,1); a+=v*g[...,None]; k+=g
        f=~ok&(k>0); c[f]=a[f]/k[f][:,None]; ok|=f
    return c
def grass(c): r,g,b=c[...,0],c[...,1],c[...,2]; return (g>r*1.08)&(g>b*1.5)&(g>45)&(g<170)
ref=np.array(Image.open(ROOT+'/Game/hd/CITYFIXT/014.png').convert('RGBA')).astype(float); rm=ref[ref[...,3]>250][:,:3].mean(0)
P={}; used={}; n=0
for r in csv.DictReader(open(f'{B}/index.csv')):
    if r['zoom']!='zoom0': continue
    key=r['png'][len('zoom0/'):-4]; f=f"{R}/aligned/{key.replace('/','__')}.png"
    if not os.path.exists(f): continue
    sh=r['source_files'].split(';')[0][:-4]; P.setdefault(sh,pl(f'{ROOT}/Game/{sh}.PL8')); os.makedirs(f'{R}/{sh}',exist_ok=True)
    idx=[int(v) for v in r['sprite_indices_row_major'].split(';')]; orig=np.array(Image.open(f"{B}/{r['png']}").convert('RGBA')); orig[orig[...,3]==0]=0
    if key.startswith('04_') and key.endswith('tier0') or key.endswith('tier3_dry'): pass
    oh,ow=orig.shape[:2]; N=int(round(len(idx)**.5)); cells=[]
    if N*N==len(idx): cells=[(s,)+divmod(j,N) for j,s in enumerate(idx)]
    else:                                                          # two square halves
        h=len(idx)//2; N=int(round(h**.5)); ew='EW_' in key
        for j,s in enumerate(idx):
            row,col=divmod(j%h,N); cells.append((s,row+(0 if ew else (j//h)*N),col+((j//h)*N if ew else 0)))
    rows=max(c[1] for c in cells)+1; cols=max(c[2] for c in cells)+1
    lay=sorted(((s,row+col,(col-row)*30+(rows-1)*30,(row+col)*15) for s,row,col in cells),key=lambda t:t[1])
    W=(rows+cols)*30-2; offy=130; full=np.zeros(((rows+cols-2)*15+30+offy,W,4),'uint8'); hats={}
    for s,dep,x,y in lay:
        w,th,yl,base,roof=eb.decode_layers(P[sh],s); hats[s]=(yl,np.frombuffer(roof,'uint8').reshape(th,w)>0)
        ra=np.array(Image.open(f'{B}/raw/{sh}/{s:03d}.png').convert('RGBA')); t=full[offy+y-yl:offy+y+30,x:x+58]; a=ra[...,3]>0; t[a]=ra[a]
    best=min(((np.abs(full[ty:ty+oh,tx:tx+ow].astype(int)-orig).sum(),ty,tx) for ty in range(full.shape[0]-oh+1) for tx in range(W-ow+1)))
    if best[0]: print('NOT THE SAME',key,best); continue
    ty,tx=best[1:]
    al=np.array(Image.open(f)).astype(float); C=np.zeros((full.shape[0]*4+64,W*4+64,4)); oy,ox=ty*4+32-M,tx*4+32-M; C[oy:oy+al.shape[0],ox:ox+al.shape[1]]=al
    a=C[...,3]/255; solid=~grow(~(a>.97),2); col=fill(np.where(solid[...,None],C[...,:3],0),solid)
    if key[:2] in ('10','11','28','29','24'):                      # grass plots: the terrain's tone
        g=grass(col)&solid
        if g.sum()>1500: gm=col[g].mean(0); soft=blur(g,2)[...,None]; col=np.clip(col*(1+soft*(rm/gm-1)),0,255)
    out=np.zeros_like(C)
    for s,dep,x,y in lay:
        yl,ro=hats[s]; X,Y=x*4+32,(offy+y)*4+32; h=(30+yl)*4+TOP
        c=col[Y+120-h:Y+120,X:X+232]; aa=a[Y+120-h:Y+120,X:X+232]; m=np.zeros((h,232),bool)
        if ro.any(): m[TOP:]=np.kron(ro,np.ones((4,4),bool)); m=grow(m,4)
        A=blur(m,.8)*aa*m; A[-120:]=np.maximum(A[-120:],DIA)
        im=Image.fromarray(np.dstack([c,A*255]).clip(0,255).round().astype('uint8'))
        if used.get((sh,s),key)!=key: print('sprite shared',sh,s,used[(sh,s)],key)
        else: im.save(f'{R}/{sh}/{s:03d}.png'); n+=1
        used[(sh,s)]=key
        t=out[Y+120-h:Y+120,X:X+232]; t[...,:3]=t[...,:3]*(1-A[...,None])+c*A[...,None]; t[...,3]=t[...,3]*(1-A)+A*255
    o=out[max(ty*4+24,0):(ty+oh)*4+40,tx*4+24:(tx+ow)*4+40]; k=np.maximum(o[...,3:],1)/255
    os.makedirs(f'{R}/built',exist_ok=True); Image.fromarray(np.dstack([o[...,:3]/k,o[...,3]]).clip(0,255).astype('uint8')).save(f"{R}/built/{key.replace('/','__')}.png")
print('sprites',n,{s:len(os.listdir(f'{R}/{s}')) for s in P})
