"""contact sheets and moving pictures of out/ against the old art -> preview/ ; and the checks"""
import os, sys, numpy as np
from PIL import Image, ImageDraw
D=os.path.dirname(os.path.abspath(__file__)); A=os.path.join(D,'..','..','..'); OUT=os.path.join(D,'out'); PV=os.path.join(D,'preview'); os.makedirs(PV,exist_ok=True); G=(86,104,62)
def o(sh,n): return Image.open(os.path.join(A,'sprites',sh,'%03d.png'%n)).convert('RGBA')
def new(sh,n): return Image.open(os.path.join(OUT,sh,'%03d.png'%n)).convert('RGBA')
def soldier(sh):
    N=[new(sh,n) for n in range(178)]; cw=max(i.width for i in N)+6; rows=[range(20*h,20*h+20) for h in range(8)]+[range(160,168)]; hs=[max(N[n].height for n in r)+6 for r in rows]
    W=Image.new('RGB',(20*cw,2*sum(hs)),G); d=ImageDraw.Draw(W); y=0
    for r,h in zip(rows,hs):
        for i,n in enumerate(r):
            q=o(sh,n); q=q.resize((q.width*4,q.height*4),0); W.paste(q,(i*cw,y),q); W.paste(N[n],(i*cw,y+h),N[n]); d.text((i*cw+1,y+h-11),str(n),fill=(255,255,0))
        y+=2*h
    W.save(os.path.join(PV,sh+'_sheet.png')); fr=[]
    H=max(i.height for i in N)+6; seq=[('walk',list(range(1,10))*2),('attack',[10,11,12,13,14,15]*2),('parry',[16,17,18,19,18,17])]
    for _,s in seq:
        for p in s:
            F=Image.new('RGB',(8*cw,2*H+50),G)
            for h in range(8):
                n=20*h+p; q=o(sh,n); Z=q.resize((q.width*4,q.height*4),0); F.paste(Z,(h*cw,0),Z); F.paste(N[n],(h*cw,H),N[n]); t=N[n].resize((max(1,N[n].width//4*1),max(1,N[n].height//4*1)),Image.LANCZOS); F.paste(q,(h*cw+4,2*H+4),q); F.paste(t,(h*cw+50,2*H+4),t)
            fr.append(F)
    fr[0].save(os.path.join(PV,sh+'_moving.webp'),save_all=True,append_images=fr[1:],duration=130,loop=0,quality=88)
B=[0,27,54,81,110,137,166]
def city():
    def old(n): p=os.path.join(A,'hd','LTLMEN1B','%03d.png'%n); return Image.open(p).convert('RGBA')
    W=Image.new('RGB',(24*66,7*134),G); d=ImageDraw.Draw(W)
    for j,b in enumerate(B):
        for i in range(24): 
            for k,f in enumerate((old,lambda n:new('LTLMEN1B',n))): q=f(b+i); W.paste(q,(i*66,j*134+k*66),q)
    W=W.resize((W.width*3//2,W.height*3//2),Image.LANCZOS); W.save(os.path.join(PV,'LTLMEN1B_sheet.png')); fr=[]
    for st in (0,1,2,1):
        F=Image.new('RGB',(8*70*2,7*70+10),G)
        for j,b in enumerate(B):
            for h in range(8):
                q=new('LTLMEN1B',b+3*h+st); F.paste(q,(h*70,j*70),q); t=q.resize((32,32),Image.LANCZOS); F.paste(t,(8*70+h*70+18,j*70+16),t)
        fr.append(F)
    fr[0].save(os.path.join(PV,'LTLMEN1B_moving.webp'),save_all=True,append_images=fr[1:],duration=180,loop=0,quality=90)
def check():
    bad=0
    for sh in sorted(os.listdir(OUT)):
        fs=sorted(os.listdir(os.path.join(OUT,sh))); em=[]; green=[]; wrong=[]
        for f in fs:
            n=int(f[:3]); a=np.asarray(new(sh,n)).astype(int); want=(64,64) if sh=='LTLMEN1B' else tuple(v*4 for v in o(sh,n).size)
            if (a.shape[1],a.shape[0])!=want: wrong.append(n)
            m=a[...,3]>40
            if not m.any(): em.append(n); continue
            g=m&(a[...,1]>a[...,0]*1.06)&(a[...,1]>a[...,2]*1.12); p=g.sum()*100/m.sum()
            if p>1: green.append((n,round(float(p),1)))
        print(sh,len(fs),'pictures; wrong size',wrong,'; empty',em,'; green >1%',green); bad+=len(wrong)
    return bad
if __name__=='__main__':
    for q in sys.argv[1:] or ['city']+[s for s in ('RO2SWDA','AF2KNFB','AR2SWDB','GM2SWDA','GL2SWDA','HN2SWDB')]: city() if q=='city' else soldier(q)
    check()
