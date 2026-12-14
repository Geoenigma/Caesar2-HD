from PIL import Image
import numpy as np, os, shutil
G='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen/CITYFIXT'; S='E:/Caesar2Updated/Caesar2Win/AssetExport/sprites/CITYFIXT'
B='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen/backup_before_roadfix'; os.makedirs(B,exist_ok=True)
def green(p): r,g,b=[int(v) for v in p[:3]]; return g>r+8 and g>b+8
def pave(p): r,g,b=[int(v) for v in p[:3]]; return r+g+b>420 and not (g>r+8 and g>b+8)
INW={'NW':(1,2),'NE':(-1,2),'SW':(1,-2),'SE':(-1,-2)}   # step towards the tile centre, square to the edge
for i in range(94,109):
    f=f'{G}/{i:03d}.png'
    if not os.path.exists(f'{B}/{i:03d}.png'): shutil.copy(f,f'{B}/{i:03d}.png')
    h=np.array(Image.open(f'{B}/{i:03d}.png')); o=np.array(Image.open(f'{S}/{i:03d}.png').convert('RGBA'))
    m=h[:,:,3]>0; fix=np.zeros(m.shape,bool); dirmap={}
    for e in ['NW','NE','SW','SE']:
        rows=range(0,60) if e in('NW','NE') else range(60,120); left=e in('NW','SW')
        for y in rows:
            oy=y//4; xo=np.where(o[oy,:,3]>0)[0]; ox=xo[0]+1 if left else xo[-1]-1
            if green(o[oy,ox]): continue                       # closed (grass) in the original
            xs=np.where(m[y])[0]; seq=[(xs[0]+d) if left else (xs[-1]-d) for d in range(min(44,len(xs)))]
            start=None
            for k in range(len(seq)-4):
                if all(pave(h[y,seq[k+j]]) for j in range(4)): start=k; break
            if not start: continue                              # already paving at the border, or no paving found
            if not any(green(h[y,x]) for x in seq[:start]): continue   # only rows that show grass
            for x in seq[:start]: fix[y,x]=True; dirmap[(y,x)]=INW[e]
    out=h.copy(); todo=fix.copy()
    for e,(ux,uy) in INW.items():
        pts=[p for p,u in dirmap.items() if u==(ux,uy)]
        if not pts: continue
        for K in range(2,60):
            ok=sum(0<=x+ux*K<232 and 0<=y+uy*K<120 and m[y+uy*K,x+ux*K] and not fix[y+uy*K,x+ux*K] for y,x in pts)>=0.98*len(pts)
            if ok: break
        for y,x in pts:
            sx,sy=x+ux*K,y+uy*K
            if 0<=sx<232 and 0<=sy<120 and m[sy,sx] and not fix[sy,sx]: out[y,x,:3]=h[sy,sx,:3]; todo[y,x]=False
        print('  ',e,'shift',K,'px-steps', end='')
    for (y,x),(ux,uy) in dirmap.items():   # fallback for any pixel the block shift could not reach
        if not todo[y,x]: continue
        for k in range(1,60):
            sx,sy=x+ux*k,y+uy*k
            if 0<=sx<232 and 0<=sy<120 and m[sy,sx] and not fix[sy,sx]: out[y,x,:3]=h[sy,sx,:3]; todo[y,x]=False; break
    Image.fromarray(out).save(f)
    print(i,'fixed px',int(fix.sum()),'unfilled',int(todo.sum()))
