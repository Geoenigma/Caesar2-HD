"""Guide sheets for the public buildings: each enlarged on flat magenta at a known place.
python guides.py -> ..\\inputs\\<sheet>.png + layout.json {sheet:{W,H,items:[{key,x,y,w,h,scale}]}}; key = folder/state"""
import glob, json, os
from PIL import Image
here=os.path.dirname(os.path.abspath(__file__)); inp=os.path.join(here,'..','inputs')
src='E:/Caesar2Updated/Caesar2Win/BuildingExport/zoom0'
MAG=(255,0,255)
def d(n,*pat):
    f=[os.path.basename(p)[:-4] for p in sorted(glob.glob(f'{src}/{n:02d}_*/*.png'))]; dd=os.path.basename(glob.glob(f'{src}/{n:02d}_*')[0])
    return [f'{dd}/{x}' for x in f if not pat or any(q in x for q in pat)]
def clean(key,p):
    '''stray pixels floating over two of the originals'''
    if key.split('/')[1] not in ('tier3_dry','tier0') or key[:2] not in ('12','04'): return p
    px=p.load(); seen=set(); best=set()
    for y in range(p.height):
        for x in range(p.width):
            if (x,y) in seen or px[x,y][3]==0: continue
            st=[(x,y)]; seen.add((x,y)); c=set()
            while st:
                a,b=st.pop(); c.add((a,b))
                for i in (-1,0,1):
                    for j in (-1,0,1):
                        q=(a+i,b+j)
                        if 0<=q[0]<p.width and 0<=q[1]<p.height and q not in seen and px[q][3]: seen.add(q); st.append(q)
            if len(c)>len(best): best=c
    n=0
    for y in range(p.height):
        for x in range(p.width):
            if px[x,y][3] and (x,y) not in best: px[x,y]=(0,0,0,0); n+=1
    print(key,'stray pixels removed',n); return p
# sheet: pictures, columns, rows, scale
A={'21:9':(3168,1344),'16:9':(2752,1536),'4:3':(2400,1792),'1:1':(2048,2048)}
S={'temples':(d(3),2,2,7,'21:9'),'culture':(d(14)+d(18)+d(19)+d(8,'base'),2,2,7,'21:9'),
   'shrines':(d(2)+d(10),4,2,11,'21:9'),'fountains':(d(11),4,2,11,'21:9'),'basilicas':(d(4),2,2,6,'4:3'),
   'forum_small':(d(5),2,2,9,'16:9'),'forum_medium':(d(6),2,2,6,'16:9'),'forum_large':(d(7),2,2,5,'16:9'),
   'baths':(d(12,'water'),2,2,10,'16:9'),'baths_dry':(d(12,'dry'),2,2,10,'16:9'),'markets':(d(13),2,2,9,'4:3'),
   'learning':(d(15)+d(16)+d(17)+d(14),2,2,6,'4:3'),'arenas':(d(20)+d(21)+d(9)+d(24),2,2,6,'4:3'),
   'circus':(d(22),2,2,4,'16:9'),'maximus_ns':(d(23,'NS'),1,2,5,'1:1'),'maximus_ew':(d(23,'EW'),1,2,5,'1:1'),
   'reservoirs':(d(25),4,4,9,'4:3'),'walls':(d(28)+d(29),4,3,12,'21:9'),
   'gates':(d(30)+d(31)+d(8,'base'),3,3,10,'4:3'),'gardens':(d(33),2,2,18,'21:9'),'plazas':(d(32)+d(33)+d(33,'variant3'),4,2,12,'21:9')}
L={}
for n,(ks,cols,rows,s,ar) in S.items():
    W,H=A[ar]
    im=Image.new('RGB',(W,H),MAG); it=[]; cw,ch=W//cols,H//rows
    for k,key in enumerate(ks):
        p=clean(key,Image.open(f'{src}/{key}.png').convert('RGBA')); w,h=p.width*s,p.height*s; assert w<cw-14 and h<ch-12,(n,key,w,h,cw,ch)
        big=p.convert('RGBa').resize((w,h),Image.BICUBIC).convert('RGBA')
        a=p.getchannel('A').resize((w,h),Image.BICUBIC).point(lambda v:255 if v>=128 else 0)
        x=(k%cols)*cw+(cw-w)//2; y=(k//cols)*ch+(ch-h)//2
        big.putalpha(255); im.paste(big.convert('RGB'),(x,y),a); it.append(dict(key=key,x=x,y=y,w=w,h=h,scale=s))
    im.save(f'{inp}/{n}.png'); L[n]=dict(W=W,H=H,ar=ar,items=it); print(n,len(it))
json.dump(L,open(f'{inp}/layout.json','w'),indent=1); print(len(L),'sheets',15*len(L),'credits')
