"""Six more citizens (four women) as a sheet of their own, PEOPLE: picture = 24 * look + 3 * heading + step.
   python make_citizens.py            render with Blender (no window), then everything below
   python make_citizens.py post       only the pictures, sheets and previews from the last render"""
import os, sys, subprocess, numpy as np
from PIL import Image, ImageDraw, ImageFont
D=os.path.dirname(os.path.abspath(__file__)); R=os.path.join(D,'source','render'); OUT=os.path.join(D,'out','PEOPLE'); BIG=os.path.join(D,'source','cells256')
BLENDER=os.environ.get('BLENDER','blender'); SIZE=640
NAMES=['0 matron','1 young woman','2 working woman','3 noble lady','4 workman','5 old man in a toga']; HEAD=['right-up','right','right-down','down','left-down','left','left-up','up']; TALL=[60.2,60.0,59.8,60.4,62.3,61.8]; OLD=os.path.join(D,'..','people','out','LTLMEN1B')
def pre(im): a=np.asarray(im.convert('RGBA')).astype(np.float32); a[...,:3]*=a[...,3:]/255; return a
def rs(a,w,h,box=None): a=np.ascontiguousarray(a,np.float32); return np.stack([np.asarray(Image.fromarray(np.ascontiguousarray(a[...,i]),'F').resize((w,h),Image.LANCZOS,box=box)) for i in range(4)],-1)
def img(a): q=np.clip(a,0,255).copy(); k=np.maximum(q[...,3:],1)/255; q[...,:3]=np.clip(q[...,:3]/k,0,255); q[q[...,3]<5]=0; return Image.fromarray(np.round(q).astype(np.uint8),'RGBA')
def blur(a,s):
    r=int(s*3+.5); k=np.exp(-np.arange(-r,r+1)**2/(2*s*s)); k/=k.sum()
    for ax in (0,1): a=sum(np.take(a,np.clip(np.arange(a.shape[ax])+i-r,0,a.shape[ax]-1),ax)*k[i] for i in range(2*r+1))
    return a
def paint(a):
    """the render made to look like the painted sheets: stronger folds, a darker edge, less even light"""
    al=a[...,3:]/255; c=a[...,:3]/np.maximum(al,.02); wide=blur(a[...,:3],9)/np.maximum(blur(al,9),.02); near=blur(a[...,:3],2)/np.maximum(blur(al,2),.02)
    c=c+(near-wide)*.45+(c-near)*.35; L=c@np.array([.3,.59,.11],np.float32); t=np.clip(L/255,0,1); t2=np.clip(t**1.12+.16*(t-.45)*(1-abs(2*t-1)),0,1); c*=(t2/np.maximum(t,.01))[...,None]
    edge=np.clip(blur(al,2.0)[...,0]*2-1,0,1); c*=(.60+.40*np.clip(edge*1.25,0,1))[...,None]; return np.concatenate([np.clip(c,0,255)*al,a[...,3:]],-1)
def figures():
    """every render at 256 x 256 (4 x the game's picture): the body's axis at x = 33 * 4, feet on line 63 * 4, the same scale and place in all three steps"""
    res={}
    for k in range(6):
        A={(h,s):pre(Image.open(os.path.join(R,'%d_%d_%d.png'%(k,h,s)))) for h in range(8) for s in range(3)}; B={}
        for q,a in A.items(): ys=np.where((a[...,3]>120).sum(1)>2)[0]; B[q]=(ys[0],ys[-1]+1)
        z=TALL[k]*4/max(max(B[h,s][1] for s in range(3))-min(B[h,s][0] for s in range(3)) for h in range(8))
        for h in range(8):
            foot=max(B[h,s][1] for s in range(3)); w=256/z; x0=SIZE/2-33*4/z; y0=foot-63*4/z
            for s in range(3):
                a=np.zeros((SIZE*3,SIZE*3,4),np.float32); a[SIZE:2*SIZE,SIZE:2*SIZE]=A[h,s]; res[24*k+3*h+s]=paint(rs(a,256,256,(x0+SIZE,y0+SIZE,x0+SIZE+w,y0+SIZE+w)))
    return res
def small(a):
    g=rs(a,64,64); al=g[...,3:]/255; b=blur(g,.7); g[...,:3]+=(g[...,:3]-b[...,:3])*.32*(al>.6); g=np.clip(g,0,255); g[...,:3]=np.minimum(g[...,:3],g[...,3:]); return img(g)
# ---- the sheet to paint over; import_sheet.py reads the same layout ----
GROUND=(36,168,72); CW,CH,LX,TY,GAP=168,264,150,56,24
def cells(person=None):
    """(width, height, {picture: (x, y) of its 168 x 256 piece}) of the whole sheet (24 x 6) or of one person's (8 x 3)"""
    if person is None: return LX+24*CW+10,TY+6*(CH+GAP)+10,{24*k+3*h+s:(LX+(3*h+s)*CW,TY+k*(CH+GAP)+GAP) for k in range(6) for h in range(8) for s in range(3)}
    return LX+8*CW+10,TY+3*(CH+GAP)+10,{24*person+3*h+s:(LX+h*CW,TY+s*(CH+GAP)+GAP) for h in range(8) for s in range(3)}
CUT=48                                                                             # a piece shows x 48..216 of the 256 wide picture
def font(n,b=''): return ImageFont.truetype('C:/Windows/Fonts/segoeui%s.ttf'%b,n)
def sheet(F,person=None):
    W,H,C=cells(person); S=Image.new('RGB',(W,H),GROUND); d=ImageDraw.Draw(S); lt=(196,236,204)
    d.text((10,8),'PEOPLE  '+('six citizens, 8 headings x 3 steps (stride, passing, other stride)' if person is None else NAMES[person]+': columns = heading, rows = step'),font=font(24,'b'),fill=lt)
    for n,(x,y) in C.items():
        d.line((x+6,y+253,x+CW-6,y+253),fill=(46,182,84)); f=img(F[n]).crop((CUT,0,CUT+CW,256)); S.paste(f,(x,y),f); d.text((x+4,y-GAP+2),str(n),font=font(15),fill=lt)
    if person is None:
        for k in range(6):
            for i,w in enumerate(NAMES[k].split(' ')[1:]): d.text((10,TY+k*(CH+GAP)+90+i*26),w,font=font(20,'b'),fill=lt)
        for h in range(8): d.text((LX+3*h*CW+130,TY-20),HEAD[h],font=font(19,'b'),fill=lt)
    else:
        for h in range(8): d.text((LX+h*CW+44,TY-18),HEAD[h],font=font(18,'b'),fill=lt)
        for s,w in enumerate(('stride','passing','other stride')): d.text((10,TY+s*(CH+GAP)+130),w,font=font(20,'b'),fill=lt)
    return S
# ---- previews ----
BG=(86,104,60); ROAD=(206,196,172)
def get(n): return Image.open(os.path.join(OUT,'%03d.png'%n)).convert('RGBA')
def old(n): return Image.open(os.path.join(OLD,'%03d.png'%n)).convert('RGBA')
def previews():
    P=os.path.join(D,'preview'); os.makedirs(P,exist_ok=True); rows=[('137 citizen (there now)',lambda h,s:old(137+3*h+s))]+[(NAMES[k],lambda h,s,k=k:get(24*k+3*h+s)) for k in range(6)]
    S=Image.new('RGB',(24*80+10,7*86),BG); d=ImageDraw.Draw(S)
    for j,(t,f) in enumerate(rows):
        d.text((4,j*86),t,font=font(13),fill='white')
        for h in range(8):
            for s in range(3): a=f(h,s); S.paste(a,(5+(3*h+s)*80+8,j*86+20),a)
    S.save(os.path.join(P,'PEOPLE_64.png'))
    S=Image.new('RGB',(8*216,7*212),BG); d=ImageDraw.Draw(S)
    for j,(t,f) in enumerate(rows):
        for h in range(8): a=f(h,(0,1,2)[h%3]).resize((208,208),Image.BICUBIC); S.paste(a,(h*216+4,j*212+2),a)
        d.text((4,j*212),t,font=font(15),fill='white')
    S.save(os.path.join(P,'PEOPLE_large.png'))
    fr=[]
    for st in (0,1,2,1):
        S=Image.new('RGB',(8*140+8,7*142),BG); d=ImageDraw.Draw(S); d.rectangle((0,7*142-1,9999,9999),fill=ROAD)
        for j,(t,f) in enumerate(rows):
            d.rectangle((0,j*142+100,8*140+8,j*142+136),fill=ROAD); d.text((4,j*142),t,font=font(13),fill='white')
            for h in range(8): a=f(h,st); b=a.resize((128,128),Image.BICUBIC); S.paste(b,(h*140+2,j*142+6),b); c=a.resize((32,32),Image.LANCZOS); S.paste(c,(h*140+108,j*142+100),c)
        fr.append(S)
    fr[0].save(os.path.join(P,'PEOPLE_moving.webp'),save_all=True,append_images=fr[1:],duration=170,loop=0,quality=90)
def check():
    bad=[]; px=[]
    for n in range(144):
        a=np.asarray(get(n)).astype(int); m=a[...,3]>100
        if a.shape!=(64,64,4) or m.sum()<400: bad.append(n); continue
        ys,xs=np.where(m); g=(a[...,1]>a[...,0]+25)&(a[...,1]>a[...,2]+25)&(a[...,3]>20); px.append((n,ys.min(),ys.max(),xs.min(),xs.max(),xs.mean(),int(g.sum())))
    p=np.array(px); print('files',len(os.listdir(OUT)),'bad',bad,'| top',p[:,1].min(),'-',p[:,1].max(),'feet',p[:,2].min(),'-',p[:,2].max(),'x',p[:,3].min(),'-',p[:,4].max(),'| green pixels',int(p[:,6].max()))
    q=p.reshape(48,3,-1); print('within a heading: middle moves up to %.1f px, feet up to %d px, top up to %d px'%(np.ptp(q[...,5],1).max(),np.ptp(q[...,2],1).max(),np.ptp(q[...,1],1).max()))
if __name__=='__main__':
    if 'post' not in sys.argv:
        r=subprocess.run([BLENDER,'-b','--factory-startup','-P',os.path.join(D,'model_citizens.py'),'--',R,str(SIZE)],capture_output=True,text=True,creationflags=0x08000000)
        if 'DONE' not in r.stdout: sys.exit(r.stdout[-1500:]+r.stderr[-1500:])
    F=figures(); os.makedirs(OUT,exist_ok=True); os.makedirs(os.path.join(D,'sheet'),exist_ok=True)
    for n,a in F.items(): small(a).save(os.path.join(OUT,'%03d.png'%n))
    sheet(F).save(os.path.join(D,'sheet','PEOPLE_sheet.png'))
    for k in range(6): sheet(F,k).save(os.path.join(D,'sheet','PERSON_%d.png'%k))
    previews(); check()
