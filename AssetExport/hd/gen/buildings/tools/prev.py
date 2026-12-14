import sys,glob,os
from PIL import Image
ns=sys.argv[2:]; o=Image.new('RGB',(2000,0+ (len(ns)+1)//2*760)); 
for k,n in enumerate(ns):
    f=max(glob.glob(f'out/{n}/**/generated_image.png',recursive=True),key=os.path.getmtime); a=Image.open(f).convert('RGB'); print(n,a.size)
    a.thumbnail((990,750)); o.paste(a,((k%2)*1000,(k//2)*760))
o.save(sys.argv[1])
