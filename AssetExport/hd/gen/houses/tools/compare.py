"""original (x4, hard pixels) above, rebuilt HD below"""
import glob,os,sys
from PIL import Image,ImageDraw
here=os.path.dirname(os.path.abspath(__file__)); R=os.path.join(here,'..'); src='E:/Caesar2Updated/Caesar2Win/BuildingExport/zoom0/01_house'
fs=sorted(glob.glob(src+'/*.png'))
def sheet(ids,cols,cw,ch,name,bg=(97,117,52)):
    rows=-(-len(ids)//cols); im=Image.new('RGB',(cols*cw,rows*ch*2),bg); d=ImageDraw.Draw(im)
    for k,i in enumerate(ids):
        o=Image.open(fs[i]).convert('RGBA'); o=o.resize((o.width*4,o.height*4),0); n=Image.open(f'{R}/built/{i:02d}.png').convert('RGBA')
        x=(k%cols)*cw; y=(k//cols)*ch*2
        im.paste(o,(x+(cw-o.width)//2,y+ch-o.height-10),o); im.paste(n,(x+(cw-n.width)//2,y+2*ch-n.height-2),n)
        d.text((x+6,y+4),os.path.basename(fs[i])[:-4].replace('_',' '),fill='white')
    im.save(f'{sys.argv[1]}/{name}.png')
sheet(range(0,12),6,250,180,'cmp_1_huts_houses'); sheet(range(12,20),4,250,245,'cmp_2_insulae'); sheet(range(20,26),3,250,165,'cmp_3_domus')
sheet(range(26,30),2,490,300,'cmp_4_villas'); sheet(range(30,32),2,730,515,'cmp_5_palaces')
