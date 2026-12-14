import sys; sys.path.insert(0,'.')
from iso import *
from grids import save_pair
src=open('roadmap.py').read(); exec(src[src.index('N=9'):src.index('def render')])
b=save_pair(M,'sheet2/roadgrid2.png')
render(M,'hd').crop((700,350,1500,800)).resize((1600,900),Image.LANCZOS).save('sheet2/roadgrid2_zoom.png')
