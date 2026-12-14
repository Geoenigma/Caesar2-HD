import os, sys, numpy as np
from PIL import Image
D=os.path.dirname(os.path.abspath(__file__)); SP=os.path.join(D,'..','..','..','sprites'); K=4096/2700
SRC={'ro':'upscaled_6eaa5f0b-4d93-4f65-b5f6-81078dc96152.jpeg','br':'upscaled_8590ab29-ef55-46a8-88ee-5b7e84e9b3f2.jpeg'}
_o={}
def orig(sheet,n):
    if (sheet,n) not in _o: _o[sheet,n]=np.asarray(Image.open(os.path.join(SP,sheet,'%03d.png'%n)).convert('RGBA')).astype(float)
    return _o[sheet,n]
def blur(a,s):
    r=max(1,int(s*3+.5)); k=np.exp(-np.arange(-r,r+1)**2/(2*s*s)); k/=k.sum(); o=a
    for ax in (0,1): o=sum(np.take(o,np.clip(np.arange(o.shape[ax])+i-r,0,o.shape[ax]-1),ax)*k[i] for i in range(2*r+1))
    return o
def grow(m,n=1):
    for _ in range(n):
        q=m.copy(); q[1:]|=m[:-1]; q[:-1]|=m[1:]; q[:,1:]|=m[:,:-1]; q[:,:-1]|=m[:,1:]; m=q
    return m
def labels(m):
    """4-connected components: label picture (0 = none) and sizes"""
    h,w=m.shape; lab=np.where(m,np.arange(1,h*w+1).reshape(h,w),0)
    while True:
        q=lab.copy()
        for ax in (0,1):
            for rev in (0,1):
                a=np.flip(q,ax) if rev else q; a=np.moveaxis(a,ax,0); mm=np.moveaxis(np.flip(m,ax) if rev else m,ax,0)
                for i in range(1,a.shape[0]): a[i]=np.where(mm[i],np.maximum(a[i],a[i-1]),0)
        if (q==lab).all(): break
        lab=q
    ids,inv,c=np.unique(lab,return_inverse=True,return_counts=True); return inv.reshape(h,w),c
# ---- the two sheets ----
# the sheets came back a little wider and higher than the grid they were made from: measured shifts in HD pixels
DX=[2,4,5.5,7,8,9.5,11,12.5,15,16,11.5,13.5,15.5,17,18,19,20.5,22.5,24.5,26.5]; DY={'ro':[-2,0,0,0,2,2,3,4,6],'br':[-5,-2,0,0,3,4,6,9,12]}
ROWS=[list(range(20*h,20*h+20)) for h in range(8)]+[list(range(160,168))]
def layout():
    s={n:orig('RO2SWDA',n).shape for r in ROWS for n in r}; cw=max(s[n][1] for n in s)*4+8; y=44; pos={}
    for r in ROWS:
        for i,n in enumerate(r): pos[n]=(140+i*cw,y+24,s[n][1]*4,s[n][0]*4)
        y+=max(s[n][0] for n in r)*4+28
    return pos,cw
POS,CW=layout(); _s={}; M=22            # M: HD pixels kept round each box (crests and swords stick out)
def sheet(k):
    if k not in _s: _s[k]=np.asarray(Image.open(os.path.join(D,'source',SRC[k])).convert('RGB')).astype(float)
    return _s[k]
_c={}
def cut(k,n):
    """figure n of a sheet, premultiplied RGBA at the sheet's size; its origin is the box's corner less M"""
    if (k,n) in _c: return _c[k,n].copy()
    x,y,w,h=POS[n]; i=(n-160 if n>159 else n%20); x+=DX[i]; y+=DY[k][min(8,n//20)]; x0=round((x-M)*K); y0=round((y-M)*K); x1=round((x+w+M)*K); y1=round((y+h+M)*K); S=sheet(k)
    a=S[y0:min(y1,S.shape[0]),x0:min(x1,S.shape[1])]; hh,ww=a.shape[:2]; f=np.empty((y1-y0,x1-x0,3)); f[:]=np.median(S[::40,::40].reshape(-1,3),0); f[:hh,:ww]=a; a=f
    H,W=a.shape[:2]; r,g,b=a[...,0],a[...,1],a[...,2]
    d0=np.abs(a-np.median(a.reshape(-1,3)[(g>r)[...].ravel()&(g>b*1.4).ravel()],0)).sum(2); bgc=np.median(a[d0<30],0)
    Y,X=np.mgrid[:H,:W]
    txt=(Y<(M-1)*K)&(r>118)&(g>112)&(b<g*.80)&(abs(r-g)<40)&(X<(M+28)*K); txt=grow(txt,3)&(Y<(M+3)*K)&~((r>g*1.5)&(r>60))
    df=a-bgc; dist=np.sqrt((df**2).sum(2)); ch=np.abs((r-g)-(bgc[0]-bgc[1]))+np.abs((g-b)-(bgc[1]-bgc[2])); near=(dist<30)&(ch<34)|txt
    lab,c=labels(near); edge=set(lab[0])|set(lab[-1])|set(lab[:,0])|set(lab[:,-1]); bg=np.zeros_like(near)
    for i in range(1,len(c)):
        if i in edge or (c[i]>45 and dist[lab==i].mean()<27 and (g-r)[lab==i].mean()>7): bg|=lab==i
    bg&=near; fg=~bg
    lab,c=labels(fg); keep=np.zeros_like(fg)
    if len(c)>1:
        big=1+int(np.argmax(c[1:])); near2=grow(lab==big,16)
        for i in range(1,len(c)):
            m=lab==i
            if i==big or (c[i]>40 and (m&near2).any() and np.where(m)[0].mean()>(M+4)*K and (M-4)*K<np.where(m)[1].mean()<(M+w+4)*K and np.where(m)[0].mean()<(M+h+3)*K): keep|=m
    fg=keep
    # soft edge: how far a pixel is from the ground, measured against the figure just inside it
    core=~grow(~fg,2); cc=core[...,None]*a; wn=blur(core.astype(float),2.2); inner=blur(cc,2.2)/np.maximum(wn,1e-4)[...,None]
    v=inner-bgc; t=((a-bgc)*v).sum(2)/np.maximum((v*v).sum(2),1); al=np.where(core,1,np.where(fg|grow(fg,1),np.clip(t,0,1),0)); al=np.where(wn<.004,np.where(fg,np.clip(dist/75,0,1),0),al)
    al=np.clip((al-.12)/.8,0,1); col=(a-(1-al[...,None])*bgc)/np.maximum(al,.25)[...,None]
    soft=al<.97; gr=(col[...,1]>col[...,0]*.98)&soft; col=np.where(gr[...,None],inner*.8,col); col=np.clip(col,0,255)
    o=np.dstack([col*al[...,None],al*255]); _c[k,n]=o; return o.copy()
def rs(a,w,h): return np.clip(np.stack([np.asarray(Image.fromarray(a[...,i].astype(np.float32),'F').resize((w,h),Image.LANCZOS)) for i in range(4)],-1),0,255)
def img(a):
    q=a.copy(); k=np.maximum(q[...,3:],1)/255; q[...,:3]=np.clip(q[...,:3]/k,0,255); q[q[...,3]<4]=0; return Image.fromarray(np.round(q).astype(np.uint8),'RGBA')
# ---- heads: top of the solid figure; by hand where a shield stands above the head ----
HW=34                                   # a head with its beard is about 34 x 34 pixels on the sheets
_h={'br':{137:(70,30),138:(63,52),139:(72,22),118:(73,33),150:(61,22),151:(67,22),152:(77,26),153:(77,37),154:(75,30),155:(63,18),156:(67,24),157:(66,42),158:(52,47),159:(60,27)},
    'ro':{17:(62,42),18:(53,36),36:(72,18),37:(60,22),38:(42,24),39:(50,18),56:(75,12),58:(60,20),65:(57,8),117:(74,25),118:(84,28),119:(84,10),137:(73,22),138:(60,40),139:(64,14),150:(64,14),152:(76,12),153:(75,30),157:(65,38),158:(50,33),159:(58,26)}}
HEAD={k:{n:(x+(22-14)*K,y+(22-14)*K) for n,(x,y) in v.items()} for k,v in _h.items()}
def erode(m,n): return ~grow(~m,n)
def headat(k,n):
    """x of the middle and y of the top of the head, sheet pixels inside the cut (None: lying on the ground)"""
    if 163<n<168: return None
    if n in HEAD[k]: return HEAD[k][n]
    m=erode(cut(k,n)[...,3]>150,5); ys=np.where(m.any(1))[0]; t=ys[0]; s=m[t:t+20].sum(0); return (s*np.arange(len(s))).sum()/s.sum(), t-5
# ---- what is what on the brown man: colours learned from patches marked by hand (x0,x1,y0,y1 at twice the sheet's size) ----
PATCH={'cloak':[(0,80,110,120,280),(7,100,125,110,250),(13,90,120,120,260),(33,130,150,130,240),(82,120,180,140,340),(97,140,210,90,320),(122,100,170,160,340),(141,85,110,130,350),(152,90,130,120,300)],
 'skin':[(0,152,165,180,210),(0,95,115,330,380),(0,150,170,310,340),(7,210,230,180,215),(7,155,180,330,370),(13,200,280,138,155),(13,110,135,340,390),(27,140,160,190,220),(27,110,140,325,350),(27,180,195,300,370),(33,230,290,172,190),(33,210,225,300,370),(122,200,215,330,380),(152,182,202,360,420)],
 'tunic':[(0,130,180,245,290),(7,150,180,110,170),(7,135,215,220,290),(13,140,175,140,190),(13,130,185,240,300),(27,110,150,250,290),(33,170,210,145,200),(33,140,210,250,300),(47,130,190,260,300),(122,190,230,150,180),(122,170,220,230,300),(141,130,170,130,210),(141,125,185,250,310),(152,140,210,170,230),(152,145,205,270,320)]}
CL=['cloak','skin','tunic']
def lum(c): return c[...,0]*.3+c[...,1]*.59+c[...,2]*.11
def flat(a,s):
    """colour smoothed inside the figure, not across its edge"""
    b=blur(a,s); return b[...,:3]/np.maximum(b[...,3:],3)*255
def feat(c): r=np.maximum(c[...,0],6); return np.stack([np.log(r),c[...,1]/r,c[...,2]/r],-1)
_g=None
def learn():
    global _g
    if _g is None:
        _g=[]
        for c in CL:
            v=np.concatenate([feat(flat(cut('br',n),1.6))[y0//2:y1//2,x0//2:x1//2].reshape(-1,3) for n,x0,x1,y0,y1 in PATCH[c]]); C=np.cov(v.T)+np.diag([.03,.0006,.0008]); _g.append((v.mean(0),np.linalg.inv(C),np.log(np.linalg.det(C))))
    return _g
_k={}
def classes(n):
    """weights (cloak or shield, skin, tunic, hair, boot, steel) of every pixel of brown figure n"""
    if n in _k: return _k[n]
    a=cut('br',n); H,W=a.shape[:2]; Y,X=np.mgrid[:H,:W]; f=feat(flat(a,1.6)); m=a[...,3]>128; ys=np.where(erode(m,3).any(1))[0]; bot=ys[-1]+3; hd=headat('br',n)
    p=[]
    for mu,iC,ld in learn(): d=f-mu; p.append(-.5*np.einsum('...i,ij,...j',d,iC,d)-.5*ld)
    p=np.stack(p,-1); p=np.maximum(p,p.max(-1,keepdims=True)-12); al=(m*1.)[...,None]; p=blur(p*al,1.8)/np.maximum(blur(al,1.8),.02)
    if hd:
        hx,hy=hd; top=hy+HW; T=bot-top; v=(Y-top)/T                       # 0 = neck, 1 = sole
        p[...,2]-=np.clip((v-.62)/.06,0,1)*9; p[...,1]-=np.where((v<.30)&(abs(X-hx)<24),2.5,0); low=.86 if 80<=n<140 or 70<=n<80 else .76; p[...,0]-=np.clip((v-low)/.05,0,1)*7
        if 40<=n<50 or 60<=n<70: p[...,0]-=(v>.64)*(abs(X-hx-2)<17)*7             # the legs below the hem are bare
    p-=p.max(-1,keepdims=True); p=np.exp(np.clip(p*.8,-30,0)); p/=p.sum(-1,keepdims=True); w=np.dstack([p,np.zeros((H,W,3))])
    c=flat(a,1.0); L=lum(c); mx=c.max(-1); sat=(mx-c.min(-1))/np.maximum(mx,1)
    if hd:
        hh=(abs(X-hx)<HW*.62)&(Y<top+3)&(Y>=hy-3); sk=hh&(c[...,0]>88)&(c[...,1]<c[...,0]*.80)&(Y>hy+HW*.28); w[hh]=0; w[hh&~sk,3]=1; w[sk,1]=1
        bt=((v>.86)&(L<88)|(v>low)&(L<60))&~hh; w[bt]=0; w[bt,4]=1
    st=(sat<.16)&(L>62)&m|((c[...,2]>c[...,0]*.97)&(L>50)&m)
    thin=m&~grow(erode(m,6),8); blade=thin&(sat<.36)&(L>34); st=(st&thin|blade)
    if hd: st&=~hh&(v>-.2)&(v<.72)
    st=blur(st*1.,1.)>.4; lab,cc=labels(st)
    for i in range(1,len(cc)):                                                   # a blade is long and thin; a bright clasp on a shield is not
        ys,xs=np.where(lab==i); e=np.linalg.eigvalsh(np.cov(np.stack([xs,ys]))+np.eye(2)*.2) if cc[i]>3 else (1,1)
        if e[1]<e[0]*5 or cc[i]<14: q=grow(lab==i,3)&m&~hh if hd else lab==i; st&=lab!=i; w[q]=0; w[q,0]=1; w[q,5]=0
    w[st]=0; w[st,5]=1
    ww=w*a[...,3:]/255; b=blur(ww,1.1); w=b/np.maximum(b.sum(-1,keepdims=True),1e-5); _k[n]=w; return w
def neutral(a,k):
    """the ground's green that shone onto a figure, and the blue tints in the steel, taken out"""
    r,g,b=[a[...,i].copy() for i in range(3)]
    if k=='br': st=(b>r*.80)&(r>70); g=np.where(st,np.minimum(g,np.maximum(r,b)),np.minimum(g,r*.88))
    else:
        g=np.minimum(g,np.maximum(r,b)*.98+.02*g); bl=b>r*1.04; m=(r+g+b)/3
        r=np.where(bl,m*.99,r); g=np.where(bl,m,g); b=np.where(bl,m*1.03,b); gr=(g>r*.97)&(b<g*.8); b=np.where(gr,g*.8,b)
    return np.dstack([r,g,b,a[...,3]])
def ell(shape,x,y,rx,ry): Y,X=np.mgrid[:shape[0],:shape[1]]; return ((X-x)/rx)**2+((Y-y)/ry)**2
def dist(m,n):
    d=np.zeros(m.shape); q=m
    for i in range(n): d+=q; q=erode(q,1)
    return d
REF=dict(cloak=80,skin=122,tunic=140,hair=46,boot=44,steel=140)
def tone(T,t,g=.85):
    """a cloth's colour T at brightness t (1 = the cloth's middle)"""
    t=np.clip(t,.04,2.2)**g; c=np.asarray(T,float)*np.minimum(t,1.35)[...,None]; hi=np.clip((t-1.1)*.35,0,.35)[...,None]; return np.clip(c*(1-hi)+245*hi,0,255)
def man(n,pal,back=False,mantle=False,shield=False):
    """brown figure n in other clothes. back: seen from behind, mantle: the cloak covers the back, shield: the cloth is a shield's front"""
    a=neutral(cut('br',n),'br'); w=classes(n).copy(); H,W=a.shape[:2]; Y,X=np.mgrid[:H,:W]; al=a[...,3]>60; col=flat(a,.5); L=lum(col); hd=headat('br',n); Ls={c:L/REF[c] for c in REF}
    ht=np.clip((Y-(hd[1]+HW*.36))/(HW*.12),0,1) if hd else np.ones((H,W))        # 0 = cap of the head, 1 = beard, nape
    if hd and back:
        hx,hy=hd; e=ell((H,W),hx,hy+HW*.5,HW*.60,HW*.60); k=np.clip((1.12-e)/.2,0,1)[...,None]*(al[...,None]); hair=np.zeros(6); hair[3]=1
        w=w*(1-k)+hair*k; sh=np.clip(1.22-.62*((X-hx+2)/(HW*.5))**2,.42,1.25)*(1.10-.50*np.clip((Y-hy)/HW,0,1))*(1+.06*np.sin(X*.9+Y*.35)*np.sin(Y*.5)); lo=np.clip(blur(L*al,2.0)/np.maximum(blur(al*1.,2.0),.05)/REF['hair'],.75,1.15)
        Ls['hair']=Ls['hair']*(1-k[...,0])+sh*lo*k[...,0]
        if n not in HEAD['br']:                                                  # jaw and beard are narrower than a head from behind
            hw=np.interp(Y,[hy+HW*.45,hy+HW*.62,hy+HW*.86,hy+HW*.98],[20,16,9.5,9.5]); own=(_k[n][...,3]+_k[n][...,1])>.5; cutk=np.clip(abs(X-hx)-hw,0,1.5)/1.5*(Y>hy+HW*.45)*(Y<hy+HW*.95)*own; a=a*(1-cutk)[...,None]
        ny=hy+HW*.84; nk=np.clip((HW*.25-abs(X-hx))/2,0,1)*np.clip((Y-ny)/2,0,1)*np.clip((ny+7-Y)/3,0,1)*al; nk=nk[...,None]; e2=np.zeros(6); e2[1]=1; w=w*(1-nk)+e2*nk; Ls['skin']=Ls['skin']*(1-nk[...,0])+.62*nk[...,0]
        # the open collar closes: skin within the trunk becomes cloth
        bx=hx; tr=(Y>ny+4)&(Y<ny+62)&(abs(X-bx)<15); s=w[...,1]*tr; w[...,1]-=s; w[...,2]+=s; Ls['tunic']=np.where(tr&(s>.3),np.clip(Ls['tunic'],.6,1.0),Ls['tunic'])
    if hd and mantle:
        hx,hy=hd; ny=hy+HW*.95; half=np.clip(13+(Y-ny)*.30,0,27); cx=hx-2; k=np.clip((half-abs(X-cx))/3,0,1)*np.clip((Y-ny)/4,0,1)*np.clip((ny+106-Y)/4,0,1)*al; arm=w[...,1]*(abs(X-cx)>14); k=(k*(1-arm*.9))[...,None]
        c=np.zeros(6); c[0]=1; fold=1.0+.16*np.sin((X-cx)/(3.1+(Y-ny)*.022))-.22*((X-cx)/27)**2; l0=np.clip(blur(L*al,9)/np.maximum(blur(al*1.,9),.05)/100,.78,.95)
        Ls['cloak']=Ls['cloak']*(1-k[...,0])+fold*l0*k[...,0]; w=w*(1-k)+c*k
    Ls['cloak']=np.minimum(Ls['cloak'],1.35); cl=tone(pal['cloak'],Ls['cloak'])
    if shield and pal.get('front'):
        m=blur((w[...,0]>.5)*1.,3.0)>.5; m&=al; m&=grow(erode(m,11),12); lab,c=labels(m)
        if len(c)>1:
            m=lab==1+int(np.argmax(c[1:])); m=~(lambda q:(lambda l,cc:np.isin(l,[i for i in range(1,len(cc)) if cc[i]>400]))(*labels(q)))(~m); d=dist(m,26); s=np.clip(.45+.55*Ls['cloak'],.5,1.3); f=pal['front']; b=np.clip((7.5-d)/2,0,1)[...,None]
            q=tone(f['field'],s)*(1-b)+tone(f['rim'],s)*b
            if f.get('core'): c2=np.clip((blur(d,2.5)-12)/2,0,1)[...,None]; q=q*(1-c2)+tone(f['core'],s)*c2
            if f.get('boss') and m.sum()>1500:
                ys,xs=np.where(m); e=ell((H,W),xs.mean(),ys.mean(),8,8); bk=np.clip((1.15-e)/.3,0,1)[...,None]; q=q*(1-bk)+tone(f['boss'],1.15-.35*((X-xs.mean()+2)+(Y-ys.mean()+2))/8*.5)*bk
            mk=np.clip(blur(m*1.,1.2),0,1)[...,None]; cl=cl*(1-mk)+q*mk; w[...,0]=np.maximum(w[...,0],mk[...,0]*(w[...,0]>.2))
            w/=np.maximum(w.sum(-1,keepdims=True),1e-4)
    hair=tone(pal['hair'],Ls['hair']); cap=pal.get('cap')
    if cap is not None: hair=tone(cap,np.clip(Ls['hair'],.3,1.9)*(.72 if back else 1),.7)*(1-ht)[...,None]+(tone(cap,np.clip(Ls['hair'],.3,1.5)*.62,.8) if back else hair)*ht[...,None]
    sk=tone(pal['skin'],Ls['skin'])
    if hd and pal.get('legs') is not None: v=np.clip((Y-(hd[1]+HW+94))/8,0,1)[...,None]; sk=sk*(1-v)+tone(pal['legs'],Ls['skin']*1.1)*v
    o=w[...,0:1]*cl+w[...,1:2]*sk+w[...,2:3]*tone(pal['tunic'],Ls['tunic'])+w[...,3:4]*hair+w[...,4:5]*tone(pal['boot'],Ls['boot'])+w[...,5:6]*tone((168,170,176),Ls['steel'])
    return np.dstack([np.clip(o,0,255)*a[...,3:]/255,a[...,3]])
def over(t,b): return t+b*(1-t[...,3:]/255)
def sword(n):
    """the blade the Roman of the same picture holds, where the brown man's fist is empty"""
    b=cut('br',n); R0=cut('ro',n); R=np.zeros_like(b); hh,ww=min(len(b),len(R0)),min(b.shape[1],R0.shape[1]); R[:hh,:ww]=R0[:hh,:ww]; fb=b[...,3]>120; wb=classes(n)[...,5]; out=np.zeros_like(b)
    lab,c=labels((wb>.5)&fb&~erode(fb,9));
    if len(c)>1 and c[1:].max()>110: return None
    c0=flat(R,.5); L=lum(c0); mx=c0.max(-1); s=(R[...,3]>90)&(L>78)&((mx-c0.min(-1))<mx*.30); far=~grow(fb,1); q=s&far; lab,c=labels(grow(q,1)); ok=np.zeros_like(q)
    for i in range(1,len(c)):
        ys,xs=np.where(lab==i)
        if c[i]<70: continue
        v=np.linalg.eigvalsh(np.cov(np.stack([xs,ys]))); 
        if v[1]>v[0]*9 and v[1]>28 and v[0]<8 and L[lab==i].mean()>95: ok|=lab==i
    if not ok.any(): return None
    k=blur(ok*1.,.6); out[...,3]=R[...,3]*np.clip(k*1.4,0,1); g=np.clip(L*1.05,60,235); out[...,:3]=np.stack([g*.97,g*.985,g*1.02],-1).clip(0,255)*out[...,3:]/255; return out
def roman(n,back=False):
    a=neutral(cut('ro',n),'ro'); H,W=a.shape[:2]; hd=headat('ro',n)
    if back and hd:
        Y,X=np.mgrid[:H,:W]; c=flat(a,.5); r,g,b=c[...,0],c[...,1],c[...,2]; hx,hy=hd; cy=hy+(34 if n%20<10 or n%20>13 else 30); e=ell((H,W),hx,cy-6,17,19); red=(r>g*1.75)&(r>60); red=blur(red*1.,1.0)>.45
        k=np.clip((1.1-e)/.2,0,1)*(a[...,3]>60)*~red; k=blur(k,.7)*(a[...,3]>60); s=np.clip(1.12-.5*((X-hx+2)/17)**2,.4,1.15)*np.where(Y>cy+4,.72,1.)*np.where(abs(Y-cy-4)<1.2,.6,1.)
        q=np.stack([112*s**1.5,114*s**1.5,121*s**1.5],-1); c=c*(1-k[...,None])+q*k[...,None]; a[...,:3]=np.clip(c,0,255)*a[...,3:]/255
    return a

# ---- which picture to use: the blurred ones (places 4, 9 and 14 of a row) borrow the neighbour whose old picture is most like theirs ----
def mask(sheet,n):
    """the old picture's figure, without the grass fringe, stray dots and the thin sword"""
    a=orig(sheet,n); r,g,b=a[...,0],a[...,1],a[...,2]; m=(a[...,3]>0)&~((g>r)&(g>b)&(g<=125)); lab,c=labels(m)
    if len(c)>1: m=np.isin(lab,[i for i in range(1,len(c)) if c[i]>3])
    return m
def use(n,sheet='RO2SWDA',bad=()):
    r=n//20; i=n%20
    if n>159 or (i not in (4,9,14) and n not in bad): return n
    cand=[c for c in (range(1,10) if i<10 else range(10,16) if i<16 else range(16,20)) if c not in (4,9,14) and 20*r+c not in bad]; A=mask(sheet,n); best=None
    for c in cand:
        B=mask(sheet,20*r+c); v=-9
        for oy in range(-2,3):
            for ox in range(-5,6):
                P=np.zeros((60,70)); Q=P.copy(); P[10:10+A.shape[0],15:15+A.shape[1]]=A; Q[10+oy:10+oy+B.shape[0],15+ox:15+ox+B.shape[1]]=B; W=np.where(np.arange(60)>10+A.shape[0]*.6,2.,1.)[:,None]; v=max(v,(P*Q*W).sum()/(np.maximum(P,Q)*W).sum())
        v-=.03*abs(c-i)/3
        if best is None or v>best[0]: best=(v,c)
    return 20*r+best[1]
def foot(sheet,n):
    """the row under the old figure's lowest foot (GM2's boots are as dark as the grass fringe: there the box less its fringe)"""
    if sheet=='GM2SWDA':
        a=orig(sheet,n); m=a[...,3]>0; lab,c=labels(m); return int(np.where((lab==1+int(np.argmax(c[1:]))).any(1))[0][-1])
    return int(np.where(mask(sheet,n).any(1))[0][-1])+1
def fit(f,sheet,n,s):
    """figure f (sheet pixels) at s HD pixels a pixel into the box of the old picture, standing where the old figure stands"""
    o=orig(sheet,n); oh,ow=o.shape[0]*4,o.shape[1]*4; g=rs(f,max(1,round(f.shape[1]*s)),max(1,round(f.shape[0]*s))); P=60; h,w=g.shape[:2]
    T=np.zeros((oh+2*P,ow+2*P)); T[P:-P,P:-P]=np.kron(mask(sheet,n),np.ones((4,4))); ys=np.where(T.any(1))[0]; y1=P+foot(sheet,n)*4 if n<164 else ys[-1]+1; up=n<164
    wt=np.full(T.shape[0],1.2 if up else 1.)
    if up: wt[int(y1-.42*min(y1-ys[0],124)):]=2.5
    G=g[...,3]/255; b=G>.5; bb=np.where(erode(b,2).any(1))[0][-1]+3; xs=np.where(b.any(0))[0]; cx=(P+ow/2)-(xs[0]+xs[-1])/2; best=None
    inside=np.zeros_like(T); inside[P:-P,P:-P]=1; st=2; Td=T*wt[:,None]
    def score(ox,oy):
        y0,x0=max(0,oy),max(0,ox); ye,xe=min(T.shape[0],oy+h),min(T.shape[1],ox+w); q=G[y0-oy:ye-oy,x0-ox:xe-ox]; q=q[::st,::st]
        return (q*Td[y0:ye,x0:xe][::st,::st]).sum()-.55*(q*wt[y0:ye,None][::st]).sum()-.9*(q*(1-inside[y0:ye,x0:xe][::st,::st])).sum()
    by=y1-bb; rng=range(by,by+1) if up else range(by-16,by+17,4)
    v,ox,oy=max((score(int(cx)+dx,y),int(cx)+dx,y) for y in rng for dx in range(-26,27,3)); v,ox,oy=max((score(ox+dx,oy+dy)-(.0 if up else 0),ox+dx,oy+dy) for dy in ((0,) if up else (-1,0,1)) for dx in (-2,-1,0,1,2))
    C=np.zeros((T.shape[0],T.shape[1],4)); y0,x0=max(0,oy),max(0,ox); ye,xe=min(T.shape[0],oy+h),min(T.shape[1],ox+w); C[y0:ye,x0:xe]=g[y0-oy:ye-oy,x0-ox:xe-ox]
    r=C[P:-P,P:-P]; return r,1-r[...,3].sum()/max(1,g[...,3].sum())
def save(a,folder,n):
    d=os.path.join(D,'out',folder); os.makedirs(d,exist_ok=True); img(a).save(os.path.join(d,'%03d.png'%n))
def empty(sheet,n): return not mask(sheet,n).any() or n>167

def crest(n,f,colour=None):
    """the Roman's crest put on the brown man's cap"""
    hb=headat('br',n); q=n
    if not hb: return f
    if n in HEAD['ro'] or n in (45,60,61,62,64):                                  # crest hidden or smeared there: take a neighbour's
        r,i=n-n%20,n%20; q=min((c for c in (range(1,9) if i<10 else range(10,17)) if r+c not in HEAD['ro'] and c not in (4,14) and r+c not in (45,60,61,62,64)),key=lambda c:abs(c-i))+r if n<160 else n
    hr=headat('ro',q); a=cut('ro',q); H,W=a.shape[:2]; c=flat(a,.5); r=c[...,0]; e=ell((H,W),hr[0],hr[1]+9,25,17); m=(r>c[...,1]*1.9)&(r>55)&(e<1)&(a[...,3]>60)&(np.arange(H)[:,None]<hr[1]+21); m=blur(m*1.,.8); out=np.zeros_like(f)
    if colour is not None: c=tone(colour,lum(c)/52)
    dx=int(round(hb[0]-hr[0])); dy=int(round(hb[1]-hr[1]-7)); q=np.dstack([c*(a[...,3]*m)[...,None]/255,a[...,3]*m]); h,w=f.shape[:2]
    for y in range(max(0,dy),min(h,H+dy)):
        x0,x1=max(0,dx),min(w,W+dx); out[y,x0:x1]=q[y-dy,x0-dx:x1-dx]
    return over(out,f)
# ---- the peoples' colours, read off the old sheets (cloak = the back of the shield, front = its face) ----
PEOPLE={
 'AF2KNFB':(.92,dict(cloak=(112,60,30),tunic=(72,80,178),skin=(150,104,78),hair=(44,32,26),cap=(150,138,62),boot=(138,94,68),front=dict(field=(122,62,30),rim=(84,44,22),boss=(190,184,170))),None,('EG2SWDB',)),
 'AR2SWDB':(.94,dict(cloak=(136,84,50),tunic=(58,64,184),skin=(156,110,82),hair=(40,36,36),cap=(72,74,82),boot=(140,94,66),front=dict(field=(148,92,50),rim=(104,60,32),boss=(204,160,62))),'red',()),
 'GM2SWDA':(.89,dict(cloak=(48,44,42),tunic=(128,64,30),skin=(160,112,84),legs=(74,52,34),hair=(112,58,28),boot=(44,32,22),front=dict(field=(82,54,38),rim=(44,36,30),boss=(176,172,164))),None,()),
 'GL2SWDA':(.92,dict(cloak=(116,62,32),tunic=(126,68,38),skin=(158,100,68),legs=(118,64,36),hair=(90,52,26),cap=(160,142,62),boot=(52,34,22),front=dict(field=(66,70,158),rim=(176,142,54),boss=(196,168,72))),(150,56,24),('BR2SWDA',)),
 'HN2SWDB':(.91,dict(cloak=(116,62,30),tunic=(176,176,172),skin=(172,122,90),legs=(64,64,58),hair=(60,44,32),cap=(150,154,160),boot=(48,36,24),front=dict(field=(168,120,20),rim=(190,140,24),core=(62,62,64))),None,('PA2SWDB',))}
FRONT=lambda n:70<=n<130 or n>159
def soldiers(sheet):
    s,pal,cr,twins=PEOPLE[sheet]; lost=[]
    for n in range(178):
        h,w=orig(sheet,n).shape[:2]; o=np.zeros((h*4,w*4,4))
        if not empty(sheet,n):
            m=use(n,sheet); f=man(m,pal,back=n<20 or 120<=n<160,shield=FRONT(n))
            if cr is not None: f=crest(m,f,None if cr=='red' else cr)
            k=sword(m) if m<160 else None
            if k is not None: f=over(f,k)
            o,l=fit(f,sheet,n,s/K); lost.append((round(l*100,1),n))
        for d in (sheet,)+twins: save(o,d,n)
    print(sheet,'cut off most (%, picture):',sorted(lost)[-5:]); return lost
def romans():
    lost=[]
    for n in range(178):
        h,w=orig('RO2SWDA',n).shape[:2]; o=np.zeros((h*4,w*4,4))
        if not empty('RO2SWDA',n): o,l=fit(roman(use(n,bad=(117,118,119,65,60)),n<20 or 120<=n<160),'RO2SWDA',n,.92/K); lost.append((round(l*100,1),n))
        save(o,'RO2SWDA',n)
    print('RO2SWDA cut off most (%, picture):',sorted(lost)[-5:])
# ---- the city's people: stride, passing, other stride for the eight headings; a minus = mirrored ----
PLAIN=[(2,5,7),(23,25,27),(41,45,47),(63,65,67),(-41,-45,-47),(-23,-25,-27),(-2,-5,-7),(-63,-65,-67)]
ARMED=[(2,5,7),(23,25,27),(41,45,47),(62,65,67),(87,85,83),(102,105,107),(122,125,127),(142,145,147)]
LEGION=[(2,5,6),(28,25,27),(47,45,48),(63,66,67),(87,85,88),(106,105,108),(126,125,127),(143,145,147)]
CITY={0:(PLAIN,dict(cloak=(178,180,186),tunic=(228,224,212),skin=(196,140,102),hair=(74,46,28),boot=(96,62,38))),
 27:(PLAIN,dict(cloak=(146,92,36),tunic=(224,182,96),skin=(190,134,96),hair=(70,44,28),boot=(96,62,38))),
 54:(PLAIN,dict(cloak=(56,52,60),tunic=(104,94,92),skin=(186,130,94),hair=(84,46,26),boot=(60,42,32))),
 81:(PLAIN,dict(cloak=(44,66,132),tunic=(98,116,156),skin=(188,132,96),hair=(62,48,40),cap=(150,154,162),boot=(74,50,34))),
 110:(LEGION,None),
 137:(PLAIN,dict(cloak=(168,42,34),tunic=(226,220,204),skin=(196,140,102),hair=(78,52,32),boot=(96,62,38))),
 166:(ARMED,dict(cloak=(118,54,28),tunic=(36,112,112),skin=(186,128,92),legs=(112,84,60),hair=(96,56,28),boot=(70,46,30),front=dict(field=(126,56,28),rim=(176,130,50),boss=(190,180,150))))}
def city():
    for base,(tab,pal) in CITY.items():
        figs={}
        for h,tr in enumerate(tab):
            for st,q in enumerate(tr):
                n=abs(q); bk=h in (0,6,7)
                if pal is None: f=roman(n,bk); k='ro'
                else: f=man(n,pal,back=bk,mantle=bk and tab is PLAIN and n>59,shield=FRONT(n)); k='br'
                x=headat(k,n)[0]
                if q<0: f=f[:,::-1]; x=f.shape[1]-1-x
                figs[h,st]=(f,x)
        ht=[(lambda y:y[-1]+1-y[0])(np.where((f[...,3]>110).sum(1)>2)[0]) for f,_ in figs.values()]; s=62.4/np.percentile(ht,80)
        for (h,st),(f,x) in figs.items():
            mn=np.where((f[...,3]>110).sum(1)>2)[0]; s1=min(s,62.9/(mn[-1]+1-mn[0])); g=rs(f,round(f.shape[1]*s1),round(f.shape[0]*s1)); ys=np.where((g[...,3]>90).sum(1)>1)[0]; b=ys[-1]+1; c=np.zeros((64,64,4)); ox=int(round(33-x*s1)); oy=63-b
            y0,x0=max(0,oy),max(0,ox); ye,xe=min(64,oy+g.shape[0]),min(64,ox+g.shape[1]); c[y0:ye,x0:xe]=g[y0-oy:ye-oy,x0-ox:xe-ox]; save(c,'LTLMEN1B',base+3*h+st)
if __name__=='__main__':
    w=sys.argv[1:] or ['city','RO2SWDA']+list(PEOPLE)
    for q in w: city() if q=='city' else romans() if q=='RO2SWDA' else soldiers(q)
