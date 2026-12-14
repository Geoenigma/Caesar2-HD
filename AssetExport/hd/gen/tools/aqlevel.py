from PIL import Image
import numpy as np, shutil
exec(open('grassnorm.py').read().split('plain=[')[0])   # load, band, greenw, lum
G='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen'
def sunlit(a):
    w=(greenw(a)>0.5)&(a[:,:,3]>0); L=lum(a)[w]; px=a[w][:,:3]
    if len(L)<50: return None
    lo,hi=np.percentile(L,70),np.percentile(L,95); s=(L>=lo)&(L<=hi); return px[s].mean(0)
ref=np.mean([sunlit(load(f'{G}/CITYFIXT/{i:03d}.png')) for i in [14,15,32,33,34,35,36,37,38,39,40,41,42,44,45]],0)
print('sunlit plain grass rgb',ref.round(1))
for i in range(112,136):
    a=load(f'{G}/backup_before_grassnorm/aqueducts_{i:03d}.png')
    s=sunlit(a)
    if s is None: print(i,'no grass'); continue
    gain=np.clip(ref/s,0.8,1.2)
    w=greenw(a)*(a[:,:,3]>0)
    a[:,:,:3]=a[:,:,:3]*(1+w[:,:,None]*(gain[None,None,:]-1))
    img=Image.fromarray(a.clip(0,255).astype('uint8'))
    img.save(f'{G}/CITYFIXT/{i:03d}.png'); img.save(f'{G}/aqueducts/cut/{i:03d}.png')
    print(i,'gain',gain.round(2))
