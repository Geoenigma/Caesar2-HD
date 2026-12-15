# Runs inside Blender (make_citizens.py starts it, without a window):
#   blender -b --factory-startup -P model_citizens.py -- <folder> <size> [look look ...] [h=0,1] [s=0,1]
# Builds each citizen from lofted cloth and simple shapes, poses the walk, renders heading x step to <folder>/<look>_<h>_<s>.png
import bpy, sys, os, math, numpy as np
from math import sin, cos, pi, radians
A=sys.argv[sys.argv.index('--')+1:]; OUT=A[0]; SIZE=int(A[1]); LOOKS=[int(a) for a in A[2:] if a.isdigit()] or list(range(6))
HS=[int(v) for a in A if a.startswith('h=') for v in a[2:].split(',')] or list(range(8)); SS=[int(v) for a in A if a.startswith('s=') for v in a[2:].split(',')] or [0,1,2]
os.makedirs(OUT,exist_ok=True)
# a figure faces -Y; x = its left, f = forward (y = -f), z = up; metres
def lin(c): c=np.asarray(c,float)/255; return np.where(c<=.04045,c/12.92,((c+.055)/1.055)**2.4)
MATS={}
def mat(c,rough=.85,cloth=True):
    k=(tuple(c),rough,cloth)
    if k in MATS: return MATS[k]
    m=bpy.data.materials.new('m%d'%len(MATS)); m.use_nodes=True; nt=m.node_tree; b=nt.nodes['Principled BSDF']; b.inputs['Roughness'].default_value=rough
    if 'Specular IOR Level' in b.inputs: b.inputs['Specular IOR Level'].default_value=.18
    l=lin(c); base=(*l,1)
    if cloth:                                                                       # a little unevenness, as painted
        n=nt.nodes.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value=16; n.inputs['Detail'].default_value=5; r=nt.nodes.new('ShaderNodeMapRange'); r.inputs['From Min'].default_value=.3; r.inputs['From Max'].default_value=.7; r.inputs['To Min'].default_value=.89; r.inputs['To Max'].default_value=1.07
        x=nt.nodes.new('ShaderNodeMix'); x.data_type='RGBA'; x.blend_type='MULTIPLY'; x.inputs[0].default_value=1; x.inputs[6].default_value=base
        tc=nt.nodes.new('ShaderNodeTexCoord'); nt.links.new(tc.outputs['Object'],n.inputs['Vector']); nt.links.new(n.outputs[0],r.inputs['Value']); nt.links.new(r.outputs[0],x.inputs[7]); nt.links.new(x.outputs[2],b.inputs['Base Color'])
    else: b.inputs['Base Color'].default_value=base
    MATS[k]=m; return m
ROOT=None
def mesh(P,faces,m,thick=0,sub=0,smooth=True):
    P=np.asarray(P,float); V=np.stack([P[:,0],-P[:,1],P[:,2]],-1); me=bpy.data.meshes.new('o'); me.from_pydata(V.tolist(),[],[tuple(int(i) for i in f) for f in faces]); me.update()
    o=bpy.data.objects.new('o',me); bpy.context.scene.collection.objects.link(o); o.parent=ROOT; me.materials.append(m)
    if smooth: me.polygons.foreach_set('use_smooth',[True]*len(me.polygons))
    if thick: q=o.modifiers.new('t','SOLIDIFY'); q.thickness=thick; q.offset=0
    if sub: q=o.modifiers.new('s','SUBSURF'); q.levels=q.render_levels=sub
    return o
def grid(G,m,closed=True,cap0=False,cap1=False,thick=0):
    n,k=G.shape[:2]; F=[]
    for i in range(n-1):
        for j in range(k if closed else k-1): a=i*k+j; b=i*k+(j+1)%k; F.append((a,b,b+k,a+k))
    if cap0: F.append(tuple(range(k)))
    if cap1: F.append(tuple((n-1)*k+j for j in range(k)))
    return mesh(G.reshape(-1,3),F,m,thick)
def ball(c,r,m,rot=(0,0,0),shape=None,nu=40,nv=26):
    """ellipsoid c, half axes r (left, forward, up), turned by rot (pitch forward, roll, yaw); shape(p) may bend the unit ball"""
    u=np.linspace(0,2*pi,nu,endpoint=False); v=np.linspace(.02,pi-.02,nv); P=np.stack([np.outer(np.sin(v),np.cos(u)),np.outer(np.sin(v),np.sin(u)),np.outer(np.cos(v),np.ones(nu))],-1)
    if shape: P=shape(P)
    P=P*np.asarray(r); P=P@rotm(rot).T+np.asarray(c); return grid(P,m,True,True,True)
def rotm(r):
    a,b,c=r; X=np.array([[1,0,0],[0,cos(a),-sin(a)],[0,sin(a),cos(a)]]); Y=np.array([[cos(b),0,sin(b)],[0,1,0],[-sin(b),0,cos(b)]]); Z=np.array([[cos(c),-sin(c),0],[sin(c),cos(c),0],[0,0,1]]); return Z@Y@X
def tube(pts,rad,m,k=20,flat=1.0,n=None):
    """smooth tube through points with radii"""
    pts=np.asarray(pts,float); rad=np.asarray(rad,float); t=np.r_[0,np.cumsum(np.linalg.norm(np.diff(pts,axis=0),axis=1))]; n=n or 8*len(pts); s=np.linspace(0,t[-1],n)
    C=np.stack([smooth(t,pts[:,i],s) for i in range(3)],-1); R=smooth(t,rad,s); T=np.gradient(C,axis=0); T/=np.linalg.norm(T,axis=1)[:,None]; up=np.array([1.,0.1,0.0]); G=np.zeros((n,k,3)); a=np.linspace(0,2*pi,k,endpoint=False)
    for i in range(n):
        u=up-T[i]*np.dot(up,T[i]); u/=np.linalg.norm(u); w=np.cross(T[i],u); G[i]=C[i]+R[i]*(np.outer(np.cos(a),u)+flat*np.outer(np.sin(a),w))
    grid(G,m,True,True,True); ball(C[0],[R[0]]*3,m); ball(C[-1],[R[-1]]*3,m)
def smooth(x,y,s):
    """monotone cubic through (x,y)"""
    x=np.asarray(x,float); y=np.asarray(y,float); d=np.diff(y)/np.diff(x); m=np.r_[d[0],(d[1:]+d[:-1])/2,d[-1]]
    for i in range(len(d)):
        if d[i]==0: m[i]=m[i+1]=0
    i=np.clip(np.searchsorted(x,s)-1,0,len(d)-1); h=x[i+1]-x[i]; t=(s-x[i])/h
    return (2*t**3-3*t**2+1)*y[i]+(t**3-2*t**2+t)*h*m[i]+(-2*t**3+3*t**2)*y[i+1]+(t**3-t**2)*h*m[i+1]
K=180; TH=np.linspace(0,2*pi,K,endpoint=False)       # angle: 0 = left, 90 = forward, 180 = right, 270 = back
DIR=np.stack([np.cos(TH),np.sin(TH)],-1)
def folds(seed,n,sharp=1.5):
    """a ring of cloth folds around the body: -1 (valley) .. 1"""
    r=np.random.RandomState(seed); ph=np.cumsum(r.uniform(.55,1.45,n)); ph=ph/ph[-1]*2*pi+r.uniform(0,6); x=np.interp((TH-ph[0])%(2*pi),np.r_[0,ph-ph[0]+ (ph[0]-ph[0])][0:n+1] if 0 else np.r_[0,np.sort((ph-ph[0])%(2*pi))[1:],2*pi],np.arange(n+1)); h=.5-.5*np.cos(2*pi*(x%1)); a=r.uniform(.55,1,n+1); a[-1]=a[0]; return (h**(1/sharp)*2-1)*np.interp(x,np.arange(n+1),a)
class Walk:
    """step 0: left leg forward, 1: passing (left leg carries, right swings), 2: right leg forward"""
    def __init__(s,step,stride,H,bend=1.):
        s.step=step; hip=.505*H; s.H=H
        if step==1: L=dict(f=.0,lift=0,toe=0,knee=.02); R=dict(f=-.11*bend,lift=.075*bend,toe=-.55*bend,knee=.16*bend)
        else:
            a=dict(f=stride,lift=.0,toe=.30,knee=.05); b=dict(f=-stride,lift=.045,toe=-.62,knee=.07); L,R=(a,b) if step==0 else (b,a)
        s.leg=[]; s.drop=0 if step==1 else .022*H*stride/.25
        for sd,q in ((1,L),(-1,R)):
            x=sd*.052*H; an=np.array([x*.82,q['f'],.052*H+q['lift']]); hp=np.array([x,0,hip-s.drop]); kn=(an+hp)/2+np.array([0,q['knee']+.01,.01]); s.leg.append((hp,kn,an,q['toe']))
        s.arm=0 if step==1 else (1 if step==0 else -1)      # +: the right arm is forward
    def at(s,z):
        """(x, f) of both legs at height z"""
        o=[]
        for hp,kn,an,t in s.leg:
            if z>=kn[2]: w=np.clip((z-kn[2])/(hp[2]-kn[2]),0,1); p=kn+(hp-kn)*w
            else: w=np.clip((z-an[2])/(kn[2]-an[2]),0,1); p=an+(kn-an)*w
            o.append(p[:2])
        return o
def hullr(P,r):
    """radius in every direction of the rounded hull of points P (list of (x,f,r)) seen from the axis"""
    c=np.array([p[:2] for p in P]); rr=np.array([p[2] for p in P]); h=(DIR@c.T+rr).max(1)      # support function
    R=np.full(K,9.)
    for d in range(-44,45,2): q=np.roll(h,-d)/cos(d*2*pi/K); R=np.minimum(R,q)
    return R
def sm(a,n):
    k=np.hanning(2*n+3)[1:-1]; k/=k.sum(); return sum(np.roll(a,i-n)*k[i] for i in range(2*n+1))
def skirt(W,prof,top,hem,leg,f1,f2,amp,ease=.03,twist=0.,rows=70,sway=0.):
    """rings from z=top down to hem. prof(z) -> (rx, rf) of the cloth when standing; the legs push it out"""
    G=np.zeros((rows,K,3)); zs=np.linspace(top,hem,rows)
    for i,z in enumerate(zs):
        rx,rf=prof(z); e=1/np.sqrt((DIR[:,0]/rx)**2+(DIR[:,1]/rf)**2); t=(top-z)/(top-hem); w=np.clip((W.H*.50-z)/(W.H*.12),0,1)
        R=e
        if w>0: l=hullr([(x,f,leg) for x,f in W.at(z)],0); R=np.maximum(e,e*(1-w)+np.maximum(l+ease,e*.72)*w); R=sm(R,7)
        j=np.roll(f1,int(round(twist*t*K))); q=np.roll(f2,int(round(twist*t*K)));a=amp(z); R=R*(1+a*(j*(1-t*.5)+q*t*.5))
        G[i,:,0]=R*DIR[:,0]; G[i,:,1]=R*DIR[:,1]+sway*t*t; G[i,:,2]=z
    up=np.clip(G[-1,:,1]/.3,-.2,1)*.03; tt=np.linspace(0,1,rows)[:,None]**4; G[...,2]+=up*tt       # the hem lifts a little over the front foot
    return G
def radius(G,z):
    """(radius in every direction) of a cloth grid at height z"""
    zs=G[:,:,2]; i=np.abs(zs.mean(1)-z).argmin(); return np.hypot(G[i,:,0],G[i,:,1])
def drape(rows,R,a0,a1,z,thick,m,amp=0,fold=None,n=60,off=None):
    """an open sheet round the body: for every row the height z[i], radius function R[i](angles), from angle a0[i] to a1[i] (degrees)"""
    G=np.zeros((rows,n,3))
    for i in range(rows):
        a=np.radians(np.linspace(a0[i],a1[i],n)); r=np.interp(a%(2*pi),np.r_[TH,2*pi],np.r_[R[i],R[i][0]])
        if fold is not None: r=r*(1+amp[i]*np.interp(a%(2*pi),np.r_[TH,2*pi],np.r_[fold,fold[0]]))
        zz=z[i] if np.ndim(z[i])==0 else np.interp(np.linspace(0,1,n),np.linspace(0,1,len(z[i])),z[i])
        G[i,:,0]=r*np.cos(a); G[i,:,1]=r*np.sin(a); G[i,:,2]=zz
    return grid(G,m,False,thick=thick)
def band(pts,w,t,m,n=100,lobes=4,k=48):
    """a gathered strip of cloth along a path round the body: w wide, t thick, with folds along it"""
    pts=np.asarray(pts,float); L=np.r_[0,np.cumsum(np.linalg.norm(np.diff(pts,axis=0),axis=1))]; s=np.linspace(0,L[-1],n); C=np.stack([smooth(L,pts[:,i],s) for i in range(3)],-1); w=smooth(L,np.asarray(w,float),s); T=np.gradient(C,axis=0); T/=np.linalg.norm(T,axis=1)[:,None]; a=np.linspace(0,2*pi,k,endpoint=False); G=np.zeros((n,k,3))
    for i in range(n):
        o=np.array([C[i,0],C[i,1],.35*max(0,C[i,2]-1.25)]); o-=T[i]*np.dot(o,T[i]); o/=max(1e-6,np.linalg.norm(o)); q=np.cross(T[i],o); x=np.cos(a); y=np.sin(a); fr=(1+.55*np.cos(x*pi*lobes+.6*sin(i*.07)))/1.55
        G[i]=C[i]+np.outer(w[i]*x,q)+np.outer(t*np.sign(y)*abs(y)**.6*np.where(y>0,.35+.65*fr,.5),o)
    grid(G,m,True,True,True)
def mantle(G,z,d,wide=1.,out=0.):
    """radius of a cloak over sloping shoulders at height z (women; men: z-.095, wide 1.16)"""
    Z=[.40,.80,1.0,1.15,1.24,1.29,1.325,1.35,1.37,1.385]; rx=np.interp(z,Z,[.262,.250,.243,.236,.224,.206,.178,.142,.105,.072])*wide; rf=np.interp(z,Z,[.200,.172,.155,.148,.140,.126,.108,.092,.078,.066])*wide
    e=1/np.sqrt((DIR[:,0]/rx)**2+(DIR[:,1]/rf)**2)
    if z<1.25: e=np.maximum(e,sm(radius(G,z-d),8)+.014)
    return sm(e,5)+out
# ---- parts ----
def shoes(W,c,skin,size=1.):
    for hp,kn,an,toe in W.leg:
        s=.95*size; p=np.array([an[0],an[1]+.045*s*cos(toe)+(0),an[2]-.030+.045*s*sin(toe)]); ball(p,(.046*s,.115*s,.036*s),mat(c),rot=(toe,0,0)); ball(an,(.038,.044,.05),mat(skin,.6,False))
def lowest(W): return 0
def legs(W,skin,r=1.):
    for hp,kn,an,toe in W.leg: tube([hp,(hp+kn)/2,kn,(kn*.62+an*.38)+[0,-.012,0],an],[.085*r,.076*r,.055*r,.056*r,.034*r],mat(skin,.6,False))
def arm(side,sh,up,fo,skin,sleeve=None,rs=.050,ra=.037,long=.0,lu=.27,lf=.235):
    """upper arm swung forward by up (and out), elbow bent by fo; sleeve colour covers the upper arm"""
    a,o=up; d=np.array([side*sin(o),sin(a)*cos(o),-cos(a)*cos(o)]); el=sh+d*lu; b,i=fo; d2=np.array([-side*sin(i),sin(a+b)*cos(i),-cos(a+b)*cos(i)]); wr=el+d2*lf
    tube([sh,el,wr],[ra*1.08,ra*.98,ra*.74],mat(skin,.6,False)); ball(wr+d2*.045,(.032,.036,.056),mat(skin,.6,False))
    if sleeve: e=sh+d*lu*(.82+long); tube([sh-d*.01,(sh+e)/2,e],[rs*.86,rs*1.0,rs*1.22],mat(sleeve))
    return wr+d2*.05,el
def face(c,s,skin,hair,fem,old=False,beard=None):
    """head with its centre at c, size s"""
    sk=mat(skin,.55,False)
    def jaw(P): q=P.copy(); t=np.clip(-P[...,2],0,1); q[...,0]*=1-(.36 if fem else .24)*t**1.5; q[...,1]=q[...,1]*(1-.16*t)+.10*t; return q
    ball(c,(.074*s,.092*s,.112*s),sk,shape=jaw); dk=mat((46,30,24),.6,False)
    ball(c+np.array([0,.096,-.012])*s,(.013*s,.022*s,.028*s),sk)                              # nose
    for x in (-1,1):
        ball(c+np.array([x*.030,.080,.012])*s,(.0125*s,.010*s,.0070*s),mat((74,50,40),.6,False)); ball(c+np.array([x*.031,.082,.034])*s,(.018*s,.009*s,.0042*s),mat(hair if not old else (120,112,106),.8,False),rot=(0,x*.12,0)); ball(c+np.array([x*.073,-.004,-.004])*s,(.012*s,.020*s,.026*s),sk)
    ball(c+np.array([0,.089,-.055])*s,(.023*s,.010*s,.0085*s),mat((168,70,62) if fem else (138,78,62),.6,False))
    if fem:
        for x in (-1,1): ball(c+np.array([x*.040,.066,-.026])*s,(.020*s,.018*s,.018*s),mat(tuple(np.asarray(skin)*[1.02,.93,.90]),.6,False))
def strands(n,a):
    def f(P): u=np.arctan2(P[...,1],P[...,0]); return P*(1+a*np.sin(u*n+3*P[...,2]))[...,None]
    return f
def haircap(c,s,col,n=13,back=.030,up=.028,w=1.12,front=.0):
    ball(c+np.array([0,-back+front,up])*s,(.076*w*s,.088*w*s,.100*w*s),mat(col,.7),shape=strands(n,.022),nu=90)
def neck(c,s,skin,z): tube([(0,-.004,z),(0,.004,c[2]-.07*s)],[.052*s,.046*s],mat(skin,.6,False))
# ---- the six ----
def prof(tab):
    z,x,f=np.array(tab,float).T; o=np.argsort(z); z,x,f=z[o],x[o],f[o]; return lambda q:(float(smooth(z,x,np.clip(q,z[0],z[-1]))),float(smooth(z,f,np.clip(q,z[0],z[-1]))))
FEM=[(1.385,.055,.052),(1.365,.105,.070),(1.335,.158,.086),(1.27,.176,.104),(1.20,.168,.134),(1.15,.156,.128),(1.09,.134,.104),(1.02,.138,.106),(.93,.168,.126),(.84,.188,.142),(.60,.190,.152),(.30,.205,.172),(.0,.235,.205)]
MAN=[(1.47,.060,.056),(1.45,.130,.078),(1.41,.190,.094),(1.33,.208,.116),(1.22,.196,.128),(1.10,.176,.120),(1.02,.172,.118),(.94,.190,.130),(.82,.205,.150),(.55,.220,.172),(.0,.24,.20)]
def woman(W,dress,skin,belt=None,hem=.055,seed=1,nf=13,amp=.115,wide=1.0,sway=0,stride_ease=.03):
    p0=prof(FEM); p=lambda z:tuple(np.array(p0(z))*wide); f1,f2=folds(seed,nf),folds(seed+7,nf+5)
    am=lambda z:amp*np.interp(z,[0,.5,.95,1.05,1.12,1.22,1.36],[1.25,1.0,.60,.45,.45,.35,0]); G=skirt(W,p,1.385,hem,.074,f1,f2,am,ease=stride_ease,rows=90,sway=sway); G[...,2]-=W.drop*np.clip((G[...,2]-.1)/.8,0,1); grid(G,mat(dress))
    if belt:
        a=1.085-W.drop; R=radius(G,a); g=np.zeros((8,K,3))
        for i in range(8): t=i/7*2-1; r=sm(R,4)+.004+.012*math.sqrt(max(0,1-t*t)); g[i]=np.stack([r*DIR[:,0],r*DIR[:,1],np.full(K,a+t*.020)],-1)
        grid(g,mat(belt))
    return G
def bodyR(G,z,out):
    return np.maximum(sm(radius(G,z),6),0)+out
def arms_hull(G,z,sx,out,ar=.05,af=0.,keep=.85):
    """radius round body and hanging arms at height z"""
    r=sm(radius(G,z),6); q=hullr([(0,0,.10),(sx,af,ar),(-sx,-af,ar)],0); return sm(np.maximum(r,q),5)+out
def look0(W):
    """matron: dusty rose stola, olive palla over the left shoulder and round the back, hair up"""
    sk=(214,160,124); d=W.drop; G=woman(W,(172,104,86),sk,belt=(160,120,60),seed=3); c=np.array([0,.012,1.515-d]); s=1.13; neck(c,s,sk,1.34-d); face(c,s,sk,(70,42,28),True); hr=(84,50,32); haircap(c,s,hr,up=.030,w=1.20); ball(c+np.array([0,-.125,.030])*s,(.056,.056,.054),mat(hr,.7),shape=strands(7,.06)); ball(c+np.array([0,.018,.100])*s,(.074,.046,.034),mat(hr,.7),shape=strands(9,.06)); tube([c+np.array([x,-.095-.04*(1-(x/.05)**2),.030])*s for x in (-.05,-.02,.02,.05)],[.010]*4,mat((190,150,70)),k=8)
    shoes(W,(112,72,48),sk,.9); a=W.arm; P=(124,112,80)
    arm(-1,np.array([-.165,0,1.315-d]),(.10+.28*a,.14),(.35,.10),sk,(178,110,92)); arm(1,np.array([.165,.0,1.315-d]),(.22,.10),(1.25,.35),sk,P)
    n=56; z=np.linspace(1.385,.46,n); t=np.linspace(0,1,n); f=folds(11,17)
    drape(n,[mantle(G,q,d) for q in z],np.interp(t,[0,.12,.5,1],[-176,-170,-160,-152]),np.interp(t,[0,.12,.5,1],[112,104,84,62]),z-d,.014,mat(P),np.interp(t,[0,.10,.3,1],[.0,.03,.07,.13]),f,n=160)
    band([(.085,.075,1.375-d),(.150,-.015,1.385-d),(.10,-.115,1.315-d),(-.06,-.168,1.14-d),(-.205,-.085,1.0-d),(-.195,.095,.95-d),(-.03,.195,.965-d),(.12,.205,1.02-d),(.215,.145,1.05-d)],[.034,.050,.052,.052,.058,.062,.060,.052,.030],.026,mat(tuple(np.array(P)*1.08)))
def look1(W):
    """young woman: long light green-blue dress, dark hair tied, hanging down the back"""
    sk=(222,170,132); d=W.drop; G=woman(W,(138,152,142),sk,belt=(196,160,92),seed=21,nf=12,wide=.95); c=np.array([0,.014,1.505-d]); s=1.12; neck(c,s,sk,1.34-d); hr=(52,34,28); face(c,s,sk,hr,True); haircap(c,s,hr,up=.026)
    sw=.02*W.arm; n=26; g=np.zeros((n,40,3)); u=np.linspace(0,2*pi,40,endpoint=False)
    for i in range(n):
        t=i/(n-1); w=np.interp(t,[0,.22,.30,.6,1],[.078,.056,.046,.062,.018]); h=np.interp(t,[0,.3,.6,1],[.050,.036,.042,.016]); z=1.50-d-.44*t; y=np.interp(t,[0,.25,.5,1],[-.062,-.112,-.142,-.152]); r=1+.07*np.sin(u*6+4*t); g[i]=np.stack([w*r*np.cos(u)+sw*t,y+h*r*np.sin(u),np.full(40,z)],-1)
    for x in (-1,1): tube([c+np.array([x*.070,.030,.050])*s,c+np.array([x*.084,.030,-.045])*s,(x*.088,.060,1.365-d),(x*.092,.118,1.27-d),(x*.088+.5*sw,.146,1.175-d)],[.022,.026,.027,.026,.010],mat(hr,.65))
    grid(g,mat(hr,.65),True,True,True); ball((0,-.112,1.375-d),(.054,.044,.018),mat((178,62,50))); 
    tube([(math.cos(a)*.083*s,math.sin(a)*.094*s-.018,c[2]+.062*s-.016*math.sin(a)) for a in np.linspace(-.2,pi+.2,12)],[.0085]*12,mat((178,62,50)),k=8)
    shoes(W,(140,96,62),sk,.88); a=W.arm
    arm(-1,np.array([-.155,0,1.315-d]),(.04+.38*a,.16),(.30,.06),sk,(146,160,150)); arm(1,np.array([.155,.0,1.315-d]),(.04-.38*a,.16),(.30,.06),sk,(146,160,150))
def look2(W):
    """working woman: ochre-brown dress, undyed apron cloth, headscarf, basket on the arm"""
    sk=(198,142,104); d=W.drop; D=(128,92,58); G=woman(W,D,sk,belt=(86,62,42),seed=35,nf=11,wide=1.04,hem=.085); c=np.array([0,.014,1.505-d]); s=1.13; neck(c,s,sk,1.34-d); face(c,s,sk,(72,46,30),True); S=(206,192,160)
    haircap(c,s,(72,46,30),up=.022,back=.020,w=1.08); ball(c+np.array([0,-.034,.036])*s,(.087*s,.094*s,.104*s),mat(S),shape=strands(5,.02)); ball(c+np.array([0,-.112,-.030])*s,(.040,.036,.040),mat(S)); tube([c+np.array([.012,-.118,-.05])*s,(.026,-.135,1.385-d),(.030,-.140,1.29-d)],[.022,.030,.016],mat(S))
    n=26; z=np.linspace(1.06,.36,n); R=[bodyR(G,q-d,.012) for q in z]; am=np.interp(np.linspace(0,1,n),[0,1],[.01,.05]); drape(n,R,np.interp(z,[.36,1.06],[38,50]),np.interp(z,[.36,1.06],[142,130]),z-d,.010,mat((186,170,136)),am,folds(5,9),n=60)
    shoes(W,(92,62,42),sk,.95); a=W.arm; arm(-1,np.array([-.168,0,1.315-d]),(.06+.34*a,.16),(.30,.06),sk,D); h,el=arm(1,np.array([.168,.0,1.315-d]),(.30,.24),(1.20,-.10),sk,D)
    b=np.array([.262,.115,.985-d]); w=(160,118,66); g=np.zeros((18,48,3)); u=np.linspace(0,2*pi,48,endpoint=False)
    for i in range(18): t=i/17; r=np.interp(t,[0,.12,1],[.070,.088,.122])*(1+.035*np.sin(u*12+(i%2)*pi)); g[i]=np.stack([r*np.cos(u)*.92+b[0],r*np.sin(u)*1.15+b[1],np.full(48,b[2]-.055+.125*t)],-1)
    grid(g,mat(w),True,True,False,thick=.012); tube([b+np.array([0,math.cos(a)*.135,.07+math.sin(a)*.125]) for a in np.linspace(0,pi,14)],[.010]*14,mat((128,92,50)),k=8)
    r=np.random.RandomState(4)
    for i in range(11): q=r.uniform(0,6.28); e=r.uniform(.0,.075); ball(b+np.array([cos(q)*e*.9,sin(q)*e*1.15,.070+r.uniform(0,.016)]),[.034]*3,mat([(170,60,40),(196,132,52),(104,124,58)][i%3],.5,False),nu=14,nv=10)
def look3(W):
    """noble lady: deep wine-red and violet palla drawn over the head, pale stola"""
    sk=(224,174,140); d=W.drop; G=woman(W,(206,178,150),sk,belt=(176,142,66),seed=52,nf=14); c=np.array([0,.014,1.50-d]); s=1.11; neck(c,s,sk,1.34-d); hr=(92,62,42); face(c,s,sk,hr,True); haircap(c,s,hr,up=.030,front=.008); P=(96,50,76)
    shoes(W,(150,112,66),sk,.88); a=W.arm; arm(-1,np.array([-.160,0,1.315-d]),(.16,.10),(1.30,.45),sk,P); arm(1,np.array([.160,.0,1.315-d]),(.06-.14*a,.10),(.40,.05),sk,P)
    n=70; tt=np.linspace(0,1,n); z=np.interp(tt,[0,.05,.12,.22,.32,.40,1],[1.640,1.625,1.58,1.49,1.395,1.335,.40]); fo=folds(61,15); G2=np.zeros((n,120,3)); am=np.interp(tt,[0,.15,.3,.42,.6,1],[.0,.03,.05,.05,.08,.14])
    hx=np.interp(tt,[0,.05,.12,.22,.32],[.018,.062,.092,.104,.112]); hf=np.interp(tt,[0,.05,.12,.22,.32],[.030,.075,.112,.120,.112])
    for i in range(n):
        a0=np.interp(tt[i],[0,.06,.14,.30,.40,.6,1],[-90,-200,-212,-214,-232,-236,-226]); a1=np.interp(tt[i],[0,.06,.14,.30,.40,.6,1],[90,20,32,34,58,66,50])
        if tt[i]<.06: a0,a1=-232,52
        an=np.radians(np.linspace(a0,a1,120)); q=z[i]
        if tt[i]<=.32: R=1/np.sqrt((DIR[:,0]/hx[i])**2+(DIR[:,1]/hf[i])**2); oy=-.030
        else:
            w=np.clip((tt[i]-.32)/.07,0,1); r2=np.maximum(mantle(G,q,d),.10); e=1/np.sqrt((DIR[:,0]/.112)**2+(DIR[:,1]/.112)**2); R=e*(1-w)+np.maximum(r2,e*(1-w))*w; oy=-.030*(1-w)
        r=np.interp(an%(2*pi),np.r_[TH,2*pi],np.r_[R,R[0]])*(1+am[i]*np.interp(an%(2*pi),np.r_[TH,2*pi],np.r_[fo,fo[0]])); G2[i]=np.stack([r*np.cos(an),r*np.sin(an)+oy+.012*(tt[i]<.32),np.full(120,q-d)],-1)
    grid(G2,mat(P),False,thick=.014); B=(184,146,74)
    for j in (0,-1): tube(G2[6:,j][::4],[.0105]*len(G2[6:,j][::4]),mat(B),k=8,n=120)
def look4(W):
    """workman: short plain grey-brown tunic, rope belt, bare legs, sack on the shoulder"""
    sk=(184,126,88); d=W.drop; T=(150,138,112); p=prof(MAN); f1,f2=folds(71,11),folds(78,15); am=lambda z:np.interp(z,[.55,.9,1.0,1.08,1.2,1.45],[.10,.06,.05,.05,.03,0]); G=skirt(W,p,1.47,.60,.092,f1,f2,am,ease=.025,rows=70); G[...,2]-=d*np.clip((G[...,2]-.1)/.8,0,1); grid(G,mat(T))
    R=radius(G,1.03-d); tube([(R[i]*DIR[i,0]*1.02,R[i]*DIR[i,1]*1.02,1.03-d) for i in list(range(0,K,10))+[0]],[.016]*19,mat((92,64,40)),k=8,n=80)
    legs(W,sk); shoes(W,(84,56,38),sk,1.05); c=np.array([0,.014,1.62-d]); s=1.12; neck(c,s,sk,1.42-d); hr=(48,34,26); face(c,s,sk,hr,False); haircap(c,s,hr,n=17,up=.024,w=1.07); a=W.arm
    arm(-1,np.array([-.205,0,1.385-d]),(.04+.42*a,.14),(.32,.05),sk,T,rs=.062,ra=.047); arm(1,np.array([.205,.0,1.385-d]),(.55,.16),(2.35,.06),sk,T,rs=.062,ra=.047)
    def sack(P): q=P.copy(); q[...,0]*=1+.10*np.sin(P[...,1]*5+1); q[...,2]=q[...,2]*(1-.18*P[...,1])+.06*np.sin(P[...,0]*4+P[...,1]*6)-.18*P[...,1]**2; return q
    ball((.172,-.055,1.535-d),(.105,.220,.098),mat((186,160,112)),rot=(.22,-.28,.10),shape=sack)
def look5(W):
    """elderly man: long off-white toga with a thin purple edge, grey hair, short beard"""
    sk=(206,152,118); d=W.drop; T=(196,187,168); p=prof(MAN); f1,f2=folds(91,14),folds(97,19); am=lambda z:np.interp(z,[0,.5,1.0,1.2,1.45],[.10,.085,.07,.05,0]); G=skirt(W,p,1.47,.13,.085,f1,f2,am,ease=.03,twist=.16,rows=90); G[...,2]-=d*np.clip((G[...,2]-.1)/.8,0,1); grid(G,mat(T)); E=(122,48,72)
    i=-3; g=G[i:]*1.0; g[...,:2]*=1.012; grid(g,mat(E),thick=.004)
    shoes(W,(96,58,40),sk,1.0); legs(W,sk,.8); c=np.array([0,.020,1.60-d]); s=1.12; neck(c,s,sk,1.42-d); hr=(176,172,166); face(c,s,sk,hr,False,True); haircap(c,s,hr,n=15,up=.020,back=.040,w=1.06)
    ball(c+np.array([0,.040,-.078])*s,(.064*s,.062*s,.050*s),mat((186,182,176),.8),shape=strands(11,.04)); ball(c+np.array([0,.098,-.040])*s,(.030*s,.010*s,.009*s),mat((186,182,176),.8)); a=W.arm
    arm(-1,np.array([-.200,0,1.385-d]),(.04+.26*a,.14),(.45,.10),sk,(186,178,160),rs=.060,ra=.044); arm(1,np.array([.200,.0,1.385-d]),(.18,.10),(1.35,.30),sk,T,rs=.075,ra=.044,long=.15)
    n=56; t=np.linspace(0,1,n); z=np.linspace(1.478,.50,n)                                                       # cloth over the left shoulder and arm
    drape(n,[mantle(G,q-.093,d-.093,1.13) for q in z],np.interp(t,[0,.1,1],[-125,-116,-72]),np.interp(t,[0,.1,1],[108,98,74]),z-d,.014,mat(T),np.interp(t,[0,.10,.3,1],[0,.03,.07,.13]),folds(99,17),n=140)
    P=[(.10,.085,1.465-d),(.165,-.015,1.475-d),(.11,-.125,1.40-d),(-.05,-.180,1.20-d),(-.220,-.095,1.03-d),(-.215,.095,.95-d),(-.05,.215,.975-d),(.12,.205,1.17-d),(.185,.12,1.34-d),(.15,.03,1.47-d)]
    band(P,[.040,.056,.066,.070,.078,.084,.084,.072,.060,.044],.030,mat((200,191,172)),n=130,lobes=5); tube([np.array(q)+np.array([q[0],q[1],0])*.13-np.array([0,0,r]) for q,r in zip(P,(.030,.045,.060,.066,.074,.080,.080,.066,.05,.03))],[.0085]*len(P),mat(E),k=8,n=110)
LOOK=[look0,look1,look2,look3,look4,look5]; H=[1.62,1.62,1.62,1.62,1.75,1.75]; STR=[.20,.215,.20,.17,.27,.185]
def scene():
    global ROOT
    for o in list(bpy.data.objects): bpy.data.objects.remove(o,do_unlink=True)
    for m in list(bpy.data.meshes): bpy.data.meshes.remove(m)
    S=bpy.context.scene; ROOT=bpy.data.objects.new('root',None); S.collection.objects.link(ROOT); el=radians(20)
    cd=bpy.data.cameras.new('c'); cd.type='ORTHO'; cd.ortho_scale=2.2; c=bpy.data.objects.new('c',cd); S.collection.objects.link(c); D=10; c.location=(0,-D*cos(el),.82+D*sin(el)); c.rotation_euler=(pi/2-el,0,0); S.camera=c
    def sun(e,dr,col,ang):
        l=bpy.data.lights.new('l','SUN'); l.energy=e; l.color=col; l.angle=ang; o=bpy.data.objects.new('l',l); S.collection.objects.link(o); v=np.array(dr,float); from mathutils import Vector; o.rotation_euler=Vector(v).to_track_quat('-Z','Y').to_euler()
    sun(2.9,(.62,.80,-.95),(1,.95,.86),.15); sun(.75,(-.9,.35,-.25),(.80,.88,1),.6)
    S.world=S.world or bpy.data.worlds.new('w'); w=S.world; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.62,.70,.82,1); w.node_tree.nodes['Background'].inputs[1].default_value=.30
    r=S.render; r.engine='CYCLES'; S.cycles.device='CPU'; S.cycles.samples=40; S.cycles.seed=7; S.cycles.use_denoising=False; S.cycles.max_bounces=3; r.film_transparent=True; r.resolution_x=r.resolution_y=SIZE; r.resolution_percentage=100; r.image_settings.file_format='PNG'; r.image_settings.color_mode='RGBA'; S.view_settings.view_transform='Standard'; r.threads_mode='FIXED'; r.threads=max(2,(os.cpu_count() or 8)//2); r.use_persistent_data=True
    return S
for k in LOOKS:
    for st in SS:
        MATS.clear(); S=scene(); W=Walk(st,STR[k],H[k],.75 if k!=4 else 1.); LOOK[k](W)
        for h in HS: ROOT.rotation_euler=(0,0,radians((3-h)*45)); S.render.filepath=os.path.join(OUT,'%d_%d_%d.png'%(k,h,st)); bpy.ops.render.render(write_still=True)
print('DONE')
