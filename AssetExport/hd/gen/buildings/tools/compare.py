"""compare.py out.png key-prefix... : original (x4) above, rebuilt HD below"""
import glob,os,sys
from PIL import Image,ImageDraw
R=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'); fs=[f for p in sys.argv[2:] for f in sorted(glob.glob(f'{R}/built/{p}*.png'))]
ims=[(os.path.basename(f)[:-4],Image.open(f)) for f in fs]; cw=max(i.width for _,i in ims)+12; ch=max(i.height for _,i in ims)+12; cols=max(1,min(len(ims),2400//cw))
rows=-(-len(ims)//cols); o=Image.new('RGB',(cols*cw,rows*ch*2),(97,117,52)); d=ImageDraw.Draw(o)
for k,(n,i) in enumerate(ims):
    a=Image.open('E:/Caesar2Updated/Caesar2Win/BuildingExport/zoom0/'+n.replace('__','/')+'.png').convert('RGBA'); a=a.resize((a.width*4,a.height*4),0)
    x,y=k%cols*cw,k//cols*ch*2; o.paste(a,(x+14,y+ch-a.height-10),a); o.paste(i,(x+6,y+2*ch-i.height-2),i); d.text((x+4,y+2),n,fill='white')
o.save(sys.argv[1]); print(o.size)
