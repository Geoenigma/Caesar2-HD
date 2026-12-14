import json
common = ("image[1] is a sheet of isometric ground tiles from a 1990s Roman city-building game: each tile is a 232x120 px 2:1 diamond "
"on a flat magenta background, with a white number label above it. Repaint every tile as high-definition, detailed, realistic painted "
"game art (natural grass, stone, clear water). Keep EXACTLY the same layout: same image size, same tile positions, same diamond outlines "
"and sizes, same labels, same flat magenta background; draw nothing outside a diamond. Keep the 2:1 isometric top-down projection and "
"light from the upper left. Each tile keeps the content and shapes of its original; add nothing that is not there (no junctions, pools, "
"buildings, symbols, extra objects). Tiles must join seamlessly with neighbours in the game: wherever a tile's border is grass it is the "
"same uniform plain grass on every tile (same colour and brightness, no gradients, lines or creases). image[2] shows the edge rule: "
"water may touch a tile's border only inside the blue openings (middle of each edge), paving only inside the cream openings; the rest "
"of every border is grass. ")
spec = {
 'rivers': "Every row is one river connection, named in the labels (e.g. NW-SE): water touches exactly those two edges, crossing at the "
   "middle of each with the same width as the original, never through a corner; all tiles in a row have identical edge crossings and "
   "differ only inside (bank shapes, rocks). Rocky banks inside the tile, grass at the border.",
 'roads': "94-97 are stone bridges: the road crosses an arched bridge over a river; the river enters and leaves at the middle of the "
   "other two edges. 98-108 are roads: raised pale paving blocks with a low kerb wall on the front faces; the paving reaches the border "
   "exactly where the original's does (most of the edge, grass only near the corners) and is plain dry paving with no water.",
 'aqueducts': "Each column is one aqueduct piece, the rows its states: top row dry empty channel, the two lower rows with blue water "
   "in the channel. Keep each piece's deck outline, height, arches and piers exactly where the original has them, so neighbouring "
   "pieces join; 112-117 stand over a paved road. Pale stone, grass around.",
 'ground': "Grass tiles (14, 15, 32-45): uniform seamless grass, all identical in colour and brightness; 43 keeps its small dark patch. "
   "Flowers 16-23: the same flower meadows with flowers of the same colours. Trees 24-31: the same number of trees in the same places, "
   "standing inside the diamond.",
}
for k,v in spec.items():
    p=common+v; assert len(p)<=1800,(k,len(p)); open(f'prompt_{k}.txt','w').write(p); print(k,len(p))
