from PIL import Image, ImageDraw
exec(open('aqline.py').read().split("if __name__")[0])
def layout(state):           # state 0 dry, 1 water
    s=state
    M={}
    M[(1,1)]=127+s
    for c in (2,3,5,6): M[(c,1)]=118+s
    M[(4,1)]=112+s; M[(4,0)]=98; M[(4,2)]=98; M[(4,3)]=98      # road NE-SW under the NW-SE deck
    for r in (2,3,5,6): M[(1,r)]=121+s
    M[(1,4)]=115+s; M[(0,4)]=99; M[(2,4)]=99; M[(3,4)]=99       # road NW-SE under the NE-SW deck
    M[(3,6)]=124+s; M[(4,6)]=118+s; M[(5,6)]=118+s               # end piece, run to the SE
    M[(6,3)]=130+s; M[(6,4)]=121+s; M[(6,5)]=121+s               # end piece, run to the SW
    M[(4,8)]=133+s                                               # stand-alone
    return M
N=10
rows=[]
for s in (1,0):
    M=layout(s)
    a=render(M,orig,N); b=render(M,hd,N)
    a=a.resize((a.width//2,a.height//2),Image.LANCZOS); b=b.resize((b.width//2,b.height//2),Image.LANCZOS)
    rows.append((a,b))
W,H=rows[0][0].size
out=Image.new('RGB',(2*W+10,2*H+10),(255,0,255))
for k,(a,b) in enumerate(rows): out.paste(a,(0,k*(H+10))); out.paste(b,(W+10,k*(H+10)))
out.save('sheet2/aqmap.png'); print(out.size)
M=layout(1); b=render(M,hd,N); b.crop((500,0,1900,900)).convert('RGB').save('sheet2/aqmap_zoom.png')
