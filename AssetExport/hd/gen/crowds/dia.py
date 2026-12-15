"""grid\\dia_<building>.png: the building with its floor diamonds and a grid, to pick spots on"""
import sys; ARGS = sys.argv[1:]
import make_spots as m, csv, os
from PIL import Image, ImageDraw, ImageFont
rows={r['png'][len('zoom0/'):-4].replace('/','__'):r for r in csv.DictReader(open(m.B+'/index.csv')) if r['zoom']=='zoom0'}
f=ImageFont.truetype('arial.ttf',13)
for k in ARGS:
    im=Image.open(os.path.join(m.BUILT,k+'.png')).convert('RGBA')
    bg=Image.new('RGBA',im.size,(40,40,40,255)); bg.alpha_composite(im); d=ImageDraw.Draw(bg)
    for sh,s,dep,X,Y in m.layout(rows[k]):
        d.polygon([(X-116,Y),(X,Y-60),(X+116,Y),(X,Y+60)],outline=(0,255,255,220))
    for x in range(0,im.width,50): d.line([(x,0),(x,im.height)],fill=(255,0,0,60))
    for y in range(0,im.height,50): d.line([(0,y),(im.width,y)],fill=(255,0,0,60))
    for x in range(0,im.width,100):
        for y in range(0,im.height,100): d.text((x+2,y+1),f'{x},{y}',fill=(255,255,0,255),font=f)
    os.makedirs('grid',exist_ok=True); bg.convert('RGB').save(os.path.join('grid','dia_'+k+'.png'))
