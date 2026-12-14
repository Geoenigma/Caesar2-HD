from PIL import Image
import random, os
O='E:/Caesar2Updated/Caesar2Win/AssetExport/sprites/CITYFIXT'; G='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen'
where={**{i:'rivers' for i in range(46,94)},**{i:'roads' for i in range(94,109)},**{i:'aqueducts' for i in range(112,136)},**{i:'ground' for i in list(range(14,46))}}
def orig(i):
    t=Image.open(f'{O}/{i:03d}.png').convert('RGBA'); b=t.resize((232,120),Image.LANCZOS); b.putalpha(t.split()[3].resize((232,120),Image.NEAREST)); return b
def hd(i): return Image.open(f'{G}/CITYFIXT/{i:03d}.png')
N=12; random.seed(3)
grass=[14,15,32,33,34,35,36,37,38,39,40,41,42,44,45]
M={(c,r):random.choice(grass) for c in range(N) for r in range(N)}
river=[(0,2,46),(1,2,48),(2,2,50),(3,2,66),(3,3,55),(3,4,62),(4,4,52),(5,4,78),(5,3,57),(5,2,82),(6,2,47),(7,2,74),(7,3,59),(7,4,70),(8,4,49),(9,4,90),(9,3,60),(9,2,86),(10,2,53),(11,2,51)]
for c,r,t in river: M[(c,r)]=t
# road loop: c 2..6, r 7..10
c0,c1,r0,r1=2,6,7,10
for c in range(c0+1,c1): M[(c,r0)]=99; M[(c,r1)]=99
for r in range(r0+1,r1): M[(c0,r)]=98; M[(c1,r)]=98
M[(c0,r0)]=101; M[(c1,r0)]=102; M[(c1,r1)]=103; M[(c0,r1)]=100
M[(4,r0)]=104; M[(4,r0-1)]=98; M[(4,r0-2)]=98   # T going NW? 104 opens NE,SE,SW
for (c,r),t in zip([(8,7),(9,7),(8,8),(9,8),(10,9),(9,10)],[24,26,27,29,31,16]): M[(c,r)]=t
M[(8,10)]=17; M[(10,7)]=20; M[(1,9)]=23; M[(0,6)]=43
def render(f):
    im=Image.new('RGBA',(N*2*116+232,N*2*60+120),(20,20,20,255))
    for (c,r),t in sorted(M.items(),key=lambda p:p[0][0]+p[0][1]):
        im.alpha_composite(f(t),((c-r)*116+(N-1)*116,(c+r)*60))
    return im.resize((im.width//2,im.height//2),Image.LANCZOS)
a=render(orig); b=render(hd)
out=Image.new('RGB',(a.width*2+10,a.height),(255,0,255)); out.paste(a,(0,0)); out.paste(b,(a.width+10,0)); out.save('sheet2/testmap.png'); print(out.size)
