import sys, random; sys.path.insert(0,'.')
from iso import *
from grids import save_pair
src=open('testmap.py').read(); exec(src[src.index('N=12'):src.index('def render')])
save_pair(M,'sheet2/testmap2.png')
b=render(M,'hd'); b.crop((300,100,1500,800)).save('sheet2/testmap2_river.png')
