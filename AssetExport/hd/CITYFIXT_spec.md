# CITYFIXT HD tiles: what a sheet must meet to tile in the game

This spec is for the next HD sheet of the city terrain: grass, flowers, trees, rivers, bridges,
roads and aqueducts. The game builds the map from these tiles by sprite number. A tile joins its
neighbours only if its edges are exactly where the original's are. The rules below were measured
from the original CITYFIXT sprites (58 x 30; copies of the ones needed are in `guide\originals\NNN.png`,
from `AssetExport\sprites\CITYFIXT`).

Files in `guide\`:

| file | what it is |
|---|---|
| `CITYFIXT_ground.png`, `_rivers.png`, `_roads.png`, `_aqueducts.png` | The original tiles at the HD size (232 x 120), numbered and grouped, on magenta. Use them as the layout and shape reference (image-to-image). |
| `CITYFIXT_template.png` | One tile with the river and road openings marked. |
| `originals\NNN.png` | The original tiles at their own size (58 x 30), numbers 14-108 and 112-135. |
| `CITYFIXT_borders.csv` | For every original tile, what lies on each border row: g grass, p paving or light stone, d dark (wall, shadow, rock), w water. |

## 1. Shape and projection (all tiles)

- **Size.** Each tile is a diamond **232 x 120** px: the original 58 x 30, x4. It is a true 2:1
  diamond. The edges climb 1 px for every 2 px across, the top and bottom corners are at x 116,
  and the side corners at rows 59-60.
- **No 3:2 diamonds.** The last sheet's diamonds were 110 x 73. The game would squash them by
  about 22%, flattening bridges and arches.
- **Projection.** The same as the originals: a 2:1 isometric top view.
- **Raised parts.** Bridges, road kerbs and aqueduct decks sit at the same height as in the
  original.
- **Light.** From the upper left, as in the originals: left faces lit, right faces in shade.
- **Inside the diamond only.** The game cuts every tile to the diamond. Anything outside it is
  lost, and nothing may stick out above it.
- **Scaled down for zoom.** The same picture is drawn scaled down to 26 x 14 and 10 x 6 for the
  zoomed-out views. Clear shapes survive that; fine detail does not.
- **One number, one file.** Deliver `CITYFIXT\NNN.png` as 232 x 120 RGBA with NNN = sprite
  number, or a sheet laid out exactly like the guide images, so it can be cut by position. The
  last two sheets had to be matched by similarity, which produced the weak matches.

## 2. Seams: grass and the border

- **Plain grass.** All plain grass tiles have the same mean brightness and colour, within about
  3%. No gradient across the tile, no creases, paths, lines or symbols. In the last sheet the
  brightness ranged from 72 to 83, which shows as a checkerboard. h7 had a crease, h21 a line,
  and h16, h45 and h53 white symbols.
- **Grass at the border.** Wherever any tile (river, road, tree, flower, aqueduct) has grass at
  its border, it must be that same plain grass, so the seams disappear.
- **Variants.** Variants of one kind differ only inside the tile. Their borders are identical.

## 3. Which numbers, and what each must be (119 tiles)

| numbers | count | kind | rule |
|---|---|---|---|
| 0-13 | – | not needed | 0-9 are empty in the bank; 10-13 are flat green |
| 14, 15, 32-42, 44, 45 | 15 | plain grass | section 2 |
| 43 | 1 | grass with a dark patch | |
| 16-23 | 8 | flower meadows | white, red and pink flowers; grass border |
| 24-31 | 8 | trees | 1 to 4 trees standing inside the diamond; grass border. The last sheet had none. |
| 46-93 | 48 | rivers | section 4 |
| 94-97 | 4 | bridges | section 5 |
| 98-108 | 11 | roads | section 5 |
| 109-111, 136-139 | – | not needed | empty or placeholders |
| 112-135 | 24 | aqueducts | section 6 |

**Leave out anything else.** The last sheet's 12 blue-roofed pavilions have no CITYFIXT number.

## 4. Rivers (46-93): 6 connections, 8 variants each

Every river tile has water on **exactly two edges**. There are no junctions, crossings, pools,
lakes or dead ends: the game has no tile for them. The water reaches the border only at the
**river opening** of those two edges. Everywhere else the border is grass, with the bank inside.

- **River opening:** border rows **28-43** on the upper edges (NW, NE) and **84-99** on the lower
  edges (SW, SE). That is about the middle of the edge, the same rows on every tile (blue in the
  template).
- **Never at a corner.** Water must not leave through the corner of the diamond. In the last sheet,
  h22, h23, h34 and h47 ran corner to corner.

| numbers | water on edges | shape |
|---|---|---|
| 46-53 | NW, SE | straight |
| 54-61 | NE, SW | straight |
| 62-65, 70-73 | NE, SE | bend on the right |
| 66-69, 74-77 | NW, SW | bend on the left |
| 78-81, 90-93 | NW, NE | bend at the top |
| 82-89 | SE, SW | bend at the bottom |

In the original, the river is about a quarter of the edge wide where it crosses. Keep that width
on every tile, so a straight tile meets a bend without a step.

## 5. Bridges and roads (94-108)

- **Road opening:** a road edge is paved on border rows **12-55** (upper edges) or **68-111**
  (lower edges), with grass only in the corners. A closed edge is all grass (cream in the
  template).
- **Raised blocks.** The originals' roads are raised paving blocks. The front faces (towards SW
  and SE) show the kerb wall, and the back edges have a grass strip where no road joins.
- **No water.** Roads carry no water: the last sheet's h58, h67, h76 and h84 had pools in the
  paving.

| number | road opens on | shape |
|---|---|---|
| 98 | NE, SW | straight |
| 99 | NW, SE | straight |
| 100 | NE, SE | corner |
| 101 | SE, SW | corner |
| 102 | NW, SW | corner |
| 103 | NW, NE | corner |
| 104 | NE, SE, SW | T |
| 105 | NW, SE, SW | T |
| 106 | NW, NE, SW | T |
| 107 | NW, NE, SE | T |
| 108 | all four | cross |

| numbers | bridge |
|---|---|
| 94, 95 | Road NE-SW (road openings on NE and SW) over a river NW-SE (river openings on NW and SE). |
| 96, 97 | Road NW-SE over a river NE-SW. |

The river under a bridge uses the river opening of section 4, so it continues into the next river
tile. The last sheet's h61, h66, h79 and h81 are the right idea.

## 6. Aqueducts (112-135): 8 shapes x 3 states

Each shape comes **three times**: dry (empty channel), then two states with water, exactly as in
the originals. Columns in `CITYFIXT_aqueducts.png` are the shapes, rows the states.

| dry | water | water | shape | joins (tested by laying the originals side by side) |
|---|---|---|---|---|
| 112 | 113 | 114 | Straight over a road; the road runs NE-SW under the arch | NW, SE |
| 115 | 116 | 117 | Straight over a road; the road runs NW-SE under the arch | NE, SW |
| 118 | 119 | 120 | Straight on arches over grass | NW, SE |
| 121 | 122 | 123 | Straight on arches over grass | NE, SW |
| 124 | 125 | 126 | End, capped on the NW side | SE |
| 127 | 128 | 129 | Corner, apex at the top corner of the tile | SE, SW |
| 130 | 131 | 132 | End, capped on the NE side | SW |
| 133 | 134 | 135 | Stand-alone pier | none |

**Copy each original's silhouette.** Neighbouring decks join only if the deck sits where the
original's does. Copy:
- the deck's outline and height;
- where the channel runs along the deck;
- where the piers stand;
- what touches the border (`CITYFIXT_borders.csv`).

The last sheet had 8 aqueduct tiles, all with water and none over a road.

## 7. Checking a sheet before it goes in

1. Cut it into `CITYFIXT\NNN.png` (232 x 120). Alpha = the true diamond |x-116|/120 + |y-60|/60 < 1
   (anti-aliased); the original mask x4 is that diamond as a staircase. Keep the colour valid a few px
   past the edge: the game blends neighbouring HD tiles across it (`HDSmoothEdges`).
2. Compare each tile's border with `CITYFIXT_borders.csv`. River tiles have water at the
   river-opening rows of their two edges and nowhere else on the border. Road tiles have paving
   at the road-opening rows of their open edges.
3. Lay the tiles out in a small test map: one river with each bend, one road loop with Ts and a
   cross, an aqueduct over a road. Look at the seams.
4. Tiles that fail can be listed in `[Style] HDKeep` in `c2hd.ini` (e.g. `46-97,112-135`): they keep
   the original picture. The default is empty.
