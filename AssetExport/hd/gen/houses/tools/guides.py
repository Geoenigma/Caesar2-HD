"""Guide sheets for the house repaint: every stage enlarged on flat magenta at a known place.
python guides.py  ->  ..\\inputs\\<sheet>.png + layout.json ({sheet: {W,H,items:[{id,name,x,y,w,h,scale}]}})"""
import glob, json, os
from PIL import Image
here=os.path.dirname(os.path.abspath(__file__)); inp=os.path.join(here,'..','inputs')
src='E:/Caesar2Updated/Caesar2Win/BuildingExport/zoom0/01_house'
W,H=3168,1344; MAG=(255,0,255)
sheets={'houses':(range(0,12),6,2,8),'insulae':(range(12,20),4,2,10),'domus':(range(20,26),3,2,13),
        'villas':(range(26,30),2,2,8),'palaces':(range(30,32),2,1,8)}
layout={}
for n,(ids,cols,rows,s) in sheets.items():
    im=Image.new('RGB',(W,H),MAG); items=[]; cw,ch=W//cols,H//rows
    for k,i in enumerate(ids):
        f=glob.glob(f'{src}/{i:02d}_*.png')[0]; p=Image.open(f).convert('RGBA'); w,h=p.width*s,p.height*s
        big=p.convert('RGBa').resize((w,h),Image.BICUBIC).convert('RGBA')
        a=p.getchannel('A').resize((w,h),Image.BICUBIC).point(lambda v:255 if v>=128 else 0)   # hard edge: no magenta mixed in
        x=(k%cols)*cw+(cw-w)//2; y=(k//cols)*ch+ch-h-(ch-max(h,0))//2 if rows==1 else (k//cols)*ch+ch-h-40
        big.putalpha(255); im.paste(big.convert('RGB'),(x,y),a)
        items.append(dict(id=i,name=os.path.basename(f)[:-4],x=x,y=y,w=w,h=h,scale=s))
    im.save(f'{inp}/{n}.png'); layout[n]=dict(W=W,H=H,items=items); print(n,len(items))
json.dump(layout,open(f'{inp}/layout.json','w'),indent=1)
