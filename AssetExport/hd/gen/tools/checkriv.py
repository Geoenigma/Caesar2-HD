import sys
from PIL import Image
import numpy as np
d=sys.argv[1]
types={'NW+SE':range(46,54),'NE+SW':range(54,62),'NE+SE':[62,63,64,65,70,71,72,73],'NW+SW':[66,67,68,69,74,75,76,77],'NW+NE':[78,79,80,81,90,91,92,93],'SE+SW':range(82,90)}
def edges(i):
    a=np.array(Image.open(f'{d}/{i:03d}.png')).astype(int); al=a[:,:,3]>0
    E={'NW':[0]*15,'NE':[0]*15,'SE':[0]*15,'SW':[0]*15}
    for y in range(120):
        xs=np.where(al[y])[0]
        for side,x in (('L',xs[0]+3),('R',xs[-1]-3)):
            r,g,b=a[y,x,:3]; w=b>r+25 and b>g
            e=('NW' if side=='L' else 'NE') if y<60 else ('SW' if side=='L' else 'SE')
            if w: E[e][(y if y<60 else y-60)//4]=1
    return E
ok=0;tot=0
for t,ids in types.items():
    want=t.split('+')
    for i in ids:
        E=edges(i); tot+=1
        wet=[e for e in E if sum(E[e])>=2]
        rows={e:''.join('#' if v else '.' for v in E[e]) for e in ['NW','NE','SE','SW']}
        good = sorted(wet)==sorted(want) and all(all(E[e][r] for r in ((7,8,9,10) if e in('NW','NE') else (6,7,8,9))) for e in want)
        ok+=good
        print(i,t,'OK ' if good else 'BAD', ' '.join(f'{e}:{rows[e]}' for e in rows))
print(f'{ok}/{tot} river tiles have water at exactly the spec openings')
