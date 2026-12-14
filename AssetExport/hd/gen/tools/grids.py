import sys; sys.path.insert(0,'.')
from iso import *
from PIL import Image
def aq(s):
    M={}
    M[(1,1)]=127+s
    for c in (2,3,5,6): M[(c,1)]=118+s
    M[(4,1)]=112+s; M[(4,0)]=98; M[(4,2)]=98; M[(4,3)]=98
    for r in (2,3,5,6): M[(1,r)]=121+s
    M[(1,4)]=115+s; M[(0,4)]=99; M[(2,4)]=99; M[(3,4)]=99
    M[(3,6)]=124+s; M[(4,6)]=118+s; M[(5,6)]=118+s
    M[(6,3)]=130+s; M[(6,4)]=121+s; M[(6,5)]=121+s
    M[(4,8)]=133+s
    N=10; full={(c,r):34 for c in range(N) for r in range(N)}; full.update(M); return full
def save_pair(M,name,half=True):
    a=render(M,'orig'); b=render(M,'hd')
    if half: a=a.resize((a.width//2,a.height//2),Image.LANCZOS); b=b.resize((b.width//2,b.height//2),Image.LANCZOS)
    o=Image.new('RGB',(a.width*2+10,a.height),(255,0,255)); o.paste(a,(0,0)); o.paste(b,(a.width+10,0)); o.save(name); return b
if __name__=='__main__':
    rows=[]
    for s in (1,0): rows.append(save_pair(aq(s),f'sheet2/aq_s{s}.png'))
    M=aq(1); b=render(M,'hd'); b.crop((500,0,1900,900)).save('sheet2/aq_zoom_hd.png')
    b.crop((900,250,1500,600)).resize((1200,700),Image.NEAREST).save('sheet2/aq_zoom2.png')
