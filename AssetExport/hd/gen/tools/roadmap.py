from PIL import Image
exec(open('testmap.py').read().split('N=12')[0])
N=9
M={(c,r):34 for c in range(N) for r in range(N)}
# grid of roads: lines at c in {1,4,7} (run along r: NE+SW = 98) and r in {1,4,7} (run along c: NW+SE = 99)
L=[1,4,7]
for c in range(1,8):
    for r in range(1,8):
        onc=c in L; onr=r in L
        if onc and onr:
            nw=c>1; se=c<7; ne=r>1; sw=r<7
            key=(nw,ne,se,sw)
            M[(c,r)]={(1,1,1,1):108,(0,1,1,1):104,(1,1,1,0):107,(1,0,1,1):105,(1,1,0,1):106,(0,0,1,1):101,(1,0,0,1):102,(1,1,0,0):103,(0,1,1,0):100}[tuple(int(v) for v in key)]
        elif onc: M[(c,r)]=98
        elif onr: M[(c,r)]=99
def render(f, half=True):
    im=Image.new('RGBA',(N*2*116+232,N*2*60+120),(20,20,20,255))
    for (c,r),t in sorted(M.items(),key=lambda p:p[0][0]+p[0][1]): im.alpha_composite(f(t),((c-r)*116+(N-1)*116,(c+r)*60))
    return im
a=render(orig); b=render(hd)
b.convert('RGB').save('sheet2/roadmap_hd_full.png')
w=a.resize((a.width//2,a.height//2),Image.LANCZOS); v=b.resize((b.width//2,b.height//2),Image.LANCZOS)
out=Image.new('RGB',(w.width*2+10,w.height),(255,0,255)); out.paste(w,(0,0)); out.paste(v,(w.width+10,0)); out.save('sheet2/roadmap.png')
b.crop((700,350,1500,800)).convert('RGB').save('sheet2/roadmap_zoom.png')
