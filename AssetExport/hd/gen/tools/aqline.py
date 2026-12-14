from PIL import Image, ImageDraw
import sys, json
O='E:/Caesar2Updated/Caesar2Win/AssetExport/sprites/CITYFIXT'; G='E:/Caesar2Updated/Caesar2Win/AssetExport/hd/gen/CITYFIXT'
def orig(i):
    t=Image.open(f'{O}/{i:03d}.png').convert('RGBA'); b=t.resize((232,120),Image.LANCZOS); b.putalpha(t.split()[3].resize((232,120),Image.NEAREST)); return b
def hd(i): return Image.open(f'{G}/{i:03d}.png')
def render(cells, f, N=6):
    im=Image.new('RGBA',(N*2*116+232,N*2*60+120),(20,20,20,255))
    full={(c,r):34 for c in range(N) for r in range(N)}; full.update(cells)
    for (c,r),t in sorted(full.items(),key=lambda p:p[0][0]+p[0][1]): im.alpha_composite(f(t),((c-r)*116+(N-1)*116,(c+r)*60))
    return im
if __name__=='__main__':
    tests=json.loads(sys.argv[1]); out=sys.argv[2]; f=hd if len(sys.argv)>3 and sys.argv[3]=='hd' else orig
    ims=[render({tuple(map(int,k.split(','))):v for k,v in t.items()},f) for t in tests]
    W=ims[0].width//2; H=ims[0].height//2
    sheet=Image.new('RGB',(W*len(ims),H),(255,0,255)); d=ImageDraw.Draw(sheet)
    for k,im in enumerate(ims): sheet.paste(im.resize((W,H),Image.LANCZOS),(k*W,0)); d.text((k*W+10,10),str(k),fill=(255,255,0))
    sheet.save(out)
