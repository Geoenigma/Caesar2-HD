from PIL import Image
import numpy as np, glob, os
G='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen'
def load(f): return np.array(Image.open(f)).astype(float)
def band(m,k):
    inner=np.pad(m,k)
    for _ in range(k): inner=inner&np.roll(inner,1,0)&np.roll(inner,-1,0)&np.roll(inner,1,1)&np.roll(inner,-1,1)
    return m&~inner[k:-k,k:-k]
def greenw(a):
    r,g,b=a[:,:,0],a[:,:,1],a[:,:,2]; return np.clip((g-np.maximum(r,b)-4)/14,0,1)
def lum(a): return 0.3*a[:,:,0]+0.59*a[:,:,1]+0.11*a[:,:,2]
plain=[14,15,32,33,34,35,36,37,38,39,40,41,42,44,45]
# target from plain grass (all grass pixels)
acc=[]
for i in plain:
    a=load(f'{G}/ground/cut/{i:03d}.png'); w=(greenw(a)>0.5)&(a[:,:,3]>0); acc.append(a[w][:,:3].mean(0))
T=np.mean(acc,0); TL=0.3*T[0]+0.59*T[1]+0.11*T[2]; print('target grass rgb',T.round(1),'lum',round(TL,1))
os.makedirs(f'{G}/backup_before_grassnorm',exist_ok=True)
for grp,flat in [('ground',True),('rivers',True),('roads',False),('aqueducts',False)]:
    for f in sorted(glob.glob(f'{G}/{grp}/cut/*.png')):
        a=load(f); m=a[:,:,3]>0; w=greenw(a)*m
        Image.fromarray(a.astype('uint8')).save(f'{G}/backup_before_grassnorm/{grp}_{os.path.basename(f)}')
        B=band(m,10)&(w>0.5); L=lum(a)
        if B.sum()<200: B=(w>0.5)
        if B.sum()<50: continue
        if not flat: B=B&(L>np.percentile(L[B],25))   # ignore shadowed grass when measuring
        ys,xs=np.where(B)
        if flat:
            A=np.c_[xs-116,ys-60,np.ones(len(xs))]; c=np.linalg.lstsq(A,L[B],rcond=None)[0]
            Y,X=np.mgrid[0:120,0:232]; plane=c[0]*(X-116)+c[1]*(Y-60)+c[2]
        else:
            plane=np.full(L.shape,np.median(L[B]))
        hue=(T/TL)/(a[B][:,:3].mean(0)/L[B].mean())
        f_l=TL/np.clip(plane,20,None)
        gain=f_l[:,:,None]*hue[None,None,:]
        a[:,:,:3]=a[:,:,:3]*(1+w[:,:,None]*(gain-1))
        Image.fromarray(a.clip(0,255).astype('uint8')).save(f)
print('done')
