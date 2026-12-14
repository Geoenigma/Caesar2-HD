import sys, os, json
from PIL import Image
import numpy as np
O='E:/Caesar2Updated/Caesar2Win/AssetExport/sprites/CITYFIXT'
gen, pad, layout, out = sys.argv[1], sys.argv[2], json.loads(sys.argv[3]), sys.argv[4]
os.makedirs(out, exist_ok=True)
G=Image.open(gen).convert('RGB'); PW,PH=json.loads(pad)
sx,sy=G.width/PW, G.height/PH
W,H,GX,GY=232,120,48,56
def mag(a): a=a.astype(int); return (a[:,:,0]>150)&(a[:,:,2]>150)&(a[:,:,1]<110)&(np.abs(a[:,:,0]-a[:,:,2])<90)
log=[]
for ry,ids in enumerate(layout):
    for k,i in enumerate(ids):
        x=GX+k*(W+GX); y=80+ry*(H+GY)
        m=np.array(Image.open(f'{O}/{i:03d}.png').split()[3].resize((W,H),Image.NEAREST))>0
        best=None
        for dy in range(-8,9):
            for dx in range(-8,9):
                X,Y=x*sx+dx,y*sy+dy
                t=np.array(G.crop((round(X),round(Y),round(X+W*sx),round(Y+H*sy))).resize((W,H),Image.LANCZOS))
                c=(mag(t)&m).sum(); key=(c,abs(dx)+abs(dy))
                if best is None or key<best[0]: best=(key,dx,dy,t)
        (c,_),dx,dy,t=best
        # defringe: replace remaining magenta-ish pixels by the mean of good neighbours
        t=t.astype(float); bad=mag(t.astype(int))&m; n_bad=int(bad.sum())
        for _ in range(6):
            if not bad.any(): break
            good=(~bad)&m; acc=np.zeros_like(t); cnt=np.zeros(bad.shape)
            for oy in (-1,0,1):
                for ox in (-1,0,1):
                    g=np.roll(np.roll(good,oy,0),ox,1); v=np.roll(np.roll(t,oy,0),ox,1)
                    acc+=v*g[:,:,None]; cnt+=g
            fix=bad&(cnt>0); t[fix]=acc[fix]/cnt[fix][:,None]; bad=bad&~fix
        img=Image.fromarray(t.clip(0,255).astype('uint8')).convert('RGBA'); img.putalpha(Image.fromarray((m*255).astype('uint8')))
        img.save(f'{out}/{i:03d}.png'); log.append((i,dx,dy,n_bad))
print('scale',round(sx,4),round(sy,4),' offsets/defringed px:',' '.join(f'{i}:{dx},{dy}/{n}' for i,dx,dy,n in log))
