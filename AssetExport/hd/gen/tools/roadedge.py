from PIL import Image
import numpy as np, sys
G='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen/CITYFIXT'; S='E:/Caesar2Updated/Caesar2Win/AssetExport/sprites/CITYFIXT'
def green(p): r,g,b=[int(v) for v in p[:3]]; return g>r+8 and g>b+8
def scan(i, report=True):
    o=np.array(Image.open(f'{S}/{i:03d}.png').convert('RGBA'))
    h=np.array(Image.open(f'{G}/{i:03d}.png'))
    res={}
    for e in ['NW','NE','SW','SE']:
        rows=range(0,60) if e in('NW','NE') else range(60,120); left=e in('NW','SW'); bad=[]
        for y in rows:
            oy=y//4; xs=np.where(o[oy,:,3]>0)[0]; ox=xs[0]+1 if left else xs[-1]-1
            if green(o[oy,ox]): continue          # original has grass at this border row: leave
            xs=np.where(h[y,:,3]>0)[0]; d=0
            while d<30 and green(h[y,(xs[0]+d) if left else (xs[-1]-d)]): d+=1
            if d>0: bad.append((y,d))
        res[e]=bad
        if report and bad: print(i,e,'rows with grass at the border where the original is paved:',len(bad),' max depth',max(d for _,d in bad))
    return res
if __name__=='__main__':
    for i in range(94,109): scan(i)
