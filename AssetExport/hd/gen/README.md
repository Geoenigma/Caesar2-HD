# Generated CITYFIXT HD tiles (2026-12-10)

`CITYFIXT\NNN.png`: 119 tiles, 232 x 120 RGBA, alpha = the true diamond (|x-116|/120 + |y-60|/60 < 1,
anti-aliased; colour is valid 3 px past it): grass and
flowers and trees 14-45, rivers 46-93, bridges and roads 94-108, aqueducts 112-135. Made to
`..\CITYFIXT_spec.md`.

How they were made:
1. `inputs\`: the four guide sheets (`..\guide\CITYFIXT_*.png`) and the template, padded with
   magenta to 21:9 (`padding.json`). The image model only accepts fixed aspect ratios.
2. Tripo CLI: `tripo generate image-to-image <sheet> <template> --model banana_pro -p aspect_ratio=21:9
   -p size=2K` with the prompts from `tools\prompts.py`, 15 credits per sheet. The raw results are in
   `<group>\tripo-out\`.
3. `tools\cutgen.py`: cut each diamond at its guide position, scaled to the result. Each tile is
   aligned by a few px so that the least background falls inside its mask.
4. `tools\extrude.py` (aqueducts and ground: replaces the outer 4 px, where the background blended
   in), `tools\grassnorm.py` (every tile's grass brought to the plain-grass average; the slope is
   flattened on ground and river tiles). Before grassnorm: `backup_before_grassnorm\`.
5. `tools\roadfix.py` (roads and bridges 94-108): the generator painted a grass strip, up to about
   13 px deep, along road edges that continue into the next tile, which showed as green lines across
   the road at every joint. On each edge where the original is paved at the border, everything
   outside the first real paving is replaced with paving from further along the road (one shift per
   edge, so the pattern stays intact). `tools\roadedge.py` lists the rows with grass left at those
   borders. Before roadfix: `backup_before_roadfix\`.
6. `tools\aqlevel.py` (aqueducts 112-135, redone from `backup_before_grassnorm\`): step 4 measured
   the mostly shaded grass under the NE-SW arches as dark grass and brightened it to neon green.
   The aqueducts are now matched on their sunlit grass only (70th-95th brightness percentile
   against the same share of the plain grass tiles), with the gain capped at +/-20%.
7. `tools\underfix.py` (112-117, aqueduct over a road): the road under the arch is the plain road
   tile's (98 / 99) inside the polygons of `tools\underpoly.py`, darkened by the aqueduct tile's own
   smooth shading, so paving and kerbs run straight on into the road tiles. Before: `backup_before_smooth\`.
8. `tools\smooth.py`: the outline is the true diamond, not the original's x4 staircase (the original
   rows are that diamond sampled at row centres). What the staircase had cut off is filled from half a
   stair further along the same edge, so lines meeting the edge stay straight.
9. `tools\flatten.py`, then `tools\edgelevel.py`: one sunlit-grass brightness and hue for every tile
   (smooth per-tile gain field), then the generator's darker strip along the lower edges (up to 14%,
   7 px) divided out. Before: `backup_before_flatten\`.
10. `tools\harmonize.py`: both sides of each open joint get the same pixels. Per direction one
   reference (rivers 46 / 54, roads 99 / 98, aqueducts 118-120 / 121-123 per state) gives the strip
   along its NW / NE edge; tiles open on the opposite edge take it folded across the joint along the
   run's axis (aqueducts unfolded, their arches are not a flat texture). Faded into the tile's own art
   6-18 px from the edge. Before: `backup_before_harmonize\`.

Checks:
- Rivers: on every edge, the water of 47 of 48 tiles is within 4 px of the original's opening, with
  no water elsewhere on the border. 89 is slightly narrower on SE.
- Test map (`testmap_original_vs_hd.png`, original left, HD right): the river through every bend
  type, a road loop with corners and a T, trees and flowers. Everything joins.
- The test renders (`tools\iso.py`, `grids.py`, `roadgrid2.py`) place tiles on the game's 60 x 30
  lattice (240 x 120 here) and blend across the true edge like the game's HD layer.
- Road grid (`roadgrid_original_vs_hd.png`): straights, all four corners, all four Ts and the cross;
  the paving runs through every joint.
- Aqueduct network (`aqueducts_original_vs_hd.png`, water state above, dry below): a corner with
  both arms, each crossing a road, both end pieces and the stand-alone pier. Deck and channel run
  through every joint; the roads pass under the arches. Connections per piece: `..\CITYFIXT_spec.md`
  section 6.
