# HD sprites and smooth zoom on the city view (terrain, houses, public buildings, people)

How Caesar II Win95 **v1.01** draws the city view, and how `c2hd.dll` re-draws it with the HD
art at screen resolution.  Addresses are v1.01 (`CAESAR2.EXE` / `CAESAR2_WIDE.EXE`; the wide patches
change strides and clamps, not function addresses).  The names come from the reconstructed source in
`CaesarGit\src` (`pm_map0.c`, `pm_map1.c`, `display.c`, `c2.c`, `sprites.asm`, `dia*.asm`), which is
for v1.0: its `C2WIN` addresses do not apply to v1.01.  The v1.01 addresses below were found in the
v1.01 disassembly; the hand-written asm blitters have the same layout as v1.0, so each group matched
by relative offset.

## 1. Banks and zoom

`load_map_graphics(mode, level)` **0x495A8C** reloads eight sprite banks whenever the zoom changes.
The table `c2_map_gfx[48]` at **0x4DCFC8** holds `{ char name[16]; int size; }` entries, indexed
`mode*24 + level*8 + bank`:

| bank | global (`[mode]`, 2 dwords) | zoom 0 | zoom 1 | zoom 2 |
|---|---|---|---|---|
| people | `people_data` **0x4D3050** | LTLMEN1B (16x16) | LTLMEN2B (8x8) | LTLMEN3B (4x4) |
| fixtures | `fixt_data` **0x4D3058** | CITYFIXT (58x30) | CITYFIX2 (26x14) | CITYFIX3 (10x6) |
| houses, build a..d | 0x4D3060 .. 0x4D3080 | HOUSES1, BUILD1A..D | ...2 | ...3 |
| tops | `tops_data` **0x4D3088** | CITYTOP1 | CITYTOP2 | CITYTOP3 |

`city_gfx_loaded` 0x4D66A0, `city_gfx_zoom` 0x4D66A4.  `zoom_level` is the byte **0x54F440**;
`map_mode` the byte 0x4D3030 (0 city, 1 province, 2 battle).  The battle map loads its own fixtures
into `fixt_data[0]`, and the report overlays load OVERLAY1..3 into `people_data`
(`load_overlay_graphics`), so a bank pointer alone does not say what is in it.

Every zoom has the same sprite numbering: CITYFIX2 sprite *n* is CITYFIXT sprite *n* drawn smaller,
LTLMEN3B sprite *n* is LTLMEN1B sprite *n*.  A PL8 bank starts with `u16 ?, u16 count`, then 16-byte
headers at `8 + n*16`: `u16 w, u16 h, u24 start, u8 ?, ..., +0x0C height in tiles, +0x0D y_length`.
A fixture is a packed diamond: rows 2, 6, 10 .. w, w .. 6, 2 bytes wide (900 / 196 / 36 bytes); a
person is a plain w x h rectangle where index 0 is transparent.

Zoom picks the drawing routine (large / medium / small diamond blitters) and the tile pitch:
`pm_diamond_width` 0x52C128 = 60 / 28 / 12, `pm_diamond_half_height` 0x54B6F8 = 15 / 7 / 3.

## 2. One frame of the city

`show_citymap` **0x476AE0** (also reached through 0x467DDB / 0x468180, which call the three passes
directly) draws the whole visible pseudo-map every frame, in three passes over the same rows:

1. **Base** `show_citymap_base` **0x476C14** (rows: 0x47772A, 0x4778D3).  Per cell:
   * off-map cells (`pseudo_map` >= 0x0FFF0000): `place_diamond` with fixture 0..6, only while
     `update_map` is set;
   * a report overlay: `show_overlay` 0x47A9F8 -> `place_overlay` 0x498CFF (+ left / right halves
     0x498E36 / 0x498F67), people bank;
   * a building (`base_kind` >= 0x78): `place_a_building_base` **0x4783C7**: the base diamond from
     the houses, build a..d or **fixtures** bank (aqueducts, roads...), chosen by `edge_bits & 0x1C`;
   * terrain: `rotated_map[base_kind].dir[map_direction>>1] + 0x10` -> `place_diamond` **0x49894A**
     (+ left / right half 0x498A9D / 0x498BCE at the row ends), fixtures bank.
   The diamonds tile the view exactly: no gaps, no overlaps.
2. **Sprites** `show_citymap_sprites` **0x476FBC** (rows 0x47742B, 0x4775B4), skipped while a
   report overlay is held: `place_sprite` **0x479C8C** draws up to two walkers per cell
   (`citizen_a`, `citizen_b`) from the people bank at `image_id`, bottom-centred on the cell plus the
   walk offset tables, clipped to the view by `xclip`/`yclip`, and the road/aqueduct markers from
   `mice` (0x519320).
3. **Top** `show_citymap_top` **0x477174** (rows 0x477D30, 0x477E58, bottom rows 0x4780BC,
   0x4782C9): `place_a_building_top` **0x4787C9** (hats: the part of a 2..4-tile-high building above
   its diamond), `place_a_building_roof` **0x478E30** (the bottom edge), and `top_it` **0x47953F**
   (fire, riots, jars, smoke... from the tops bank).

So painter's order is: all terrain and building bases, then all people, then all building tops.

## 3. The blitters

All are hand-written asm (`sprites.asm`, `dia*.asm`), `cdecl`, and begin with the same seven bytes
`55 8B EC 60 8B 45 08` (`push ebp / mov ebp,esp / pushad / mov eax,[ebp+8]`).  They take the bank
as the first argument and everything else from globals:

| global | v1.01 |
|---|---|
| `internal_screen` (the back buffer they write to) | 0x4F2F44 |
| `screen_width` (stride: 640, or 1280 in the wide exe) | 0x509180 |
| `sprite_x`, `sprite_y` | 0x4FD598, 0x4FD59C |
| `sprite_start` | 0x519294 |
| `sprite_image_no` | 0x509110 |
| `sprite_hat_start` | 0x50F190 |
| `sprite_width`, `y_length`, `x_length`, `x_ofset` | 0x4FD948, 0x4F2FA4, 0x5192F0, 0x4FD56C |

| routine | zoom 0 | zoom 1 | zoom 2 |
|---|---|---|---|
| diamond (bank, style 0 / 1 top half / 2 bottom half) | 0x48D6F2 | 0x469D64 | 0x4B0B84 |
| diamond left / right half | 0x48E244 / 0x48E7B6 | 0x469FF6 / 0x46A12E | 0x4B0C38 / 0x4B0C92 |
| hat, left hat, right hat (bank, clip) | 0x48ED28, 0x49063B, 0x49134B | 0x46A263, 0x46A876, 0x46ABC6 | 0x4B0CEC, 0x4B0E5F, 0x4B0F3B |
| left / right half hat (bank, clip, side) | 0x492058 / 0x492E5C | 0x46AF13 / 0x46B2DF | 0x4B1014 / 0x4B1130 |
| roof, left roof, right roof (bank) | 0x46F151, 0x470948, 0x471569 | 0x46B672, 0x46BC09, 0x46BEF2 | 0x4B124F, 0x4B1396, 0x4B1447 |
| right / left half roof (bank, side) | 0x47218A / 0x472FA1 | 0x46C1DB / 0x46C5BE | 0x4B14F8 / 0x4B162B |
| diamond pointer (+ left, right) | 0x486FC6 .. | 0x487396 .. | 0x487598 .. |

`write_i_sprite` **0x45E57C**, `write_i_left_sprite` **0x45E60A**, `write_i_right_sprite`
**0x45E661** draw a rectangle row by row, skipping index 0; the clipped variants draw `x_length` of
each row and skip `x_ofset`; `xclip`/`yclip` have already moved `sprite_x`, `sprite_y` and
`sprite_start` to the first visible pixel.  Diamonds copy every byte; hats and roofs skip index 0.

Where the diamonds land (measured by running each blitter, zoom 0): the full diamond covers
`sprite_x .. +57`, `sprite_y .. +29`; style 1 the rows 0..14, style 2 the rows 15..29.  The half
diamonds are named after the screen edge they are used at, not the half they draw: the *left*
routine (0x48E244, 0x469FF6, 0x4B0C38) draws the diamond's **right** part (columns 30..57 at zoom 0)
with its straight edge at `sprite_x`, so the diamond itself starts at `sprite_x - 30` (`- 14`,
`- 6` at zoom 1, 2); the *right* routine draws the left part (columns 0..27) in place.  Both skip
the first and last row.

The blitters write to `internal_screen`, but the frame the window later shows is not always the
buffer `internal_screen` points to at that moment: with Dual Windows Mode (the city and the province
each in a window, as saved games often have it) the game renders the two maps alternately, swapping
`map_mode` and `zoom_level` (the other map's zoom is kept in 0x551004 / 0x55109C), and copies each
window from its own buffer.

## 4. The HD re-render (c2hd `[Style] HDSprites=1`)

The game keeps drawing its 8-bit frame exactly as before; nothing it reads back changes.  c2hd
records the frame as a display list and re-draws the HD parts at screen resolution when the frame is
copied to the window.  The recording below is as first built; since 2026-12-13 the re-draw covers
every sprite and follows a camera, see section 4b, which replaces what "Re-drawing" says about
sprites without HD art.

**Recording.**  The 42 city blitters (diamonds, halves, hats, roofs, and the three sprite writers)
get a jump to a c2hd hook at their first byte; the hook does its bookkeeping and calls the original
through a trampoline.  Recording is on only between the start of the base pass and the end of the
top pass of the city (`map_mode` 0), so the province, the battle and every other use of the blitters
pass straight through.  Each call becomes an op with a rising number *k* and:

* **what it covered** (the logical pixels it wrote): diamonds by a mask per zoom, kind and style
  (taken once by running the blitter on a scratch buffer with a source of 0xFF); sprites from their
  source bytes (non-zero, inside the clipped rectangle); hats and roofs by running the blitter once
  more into a zeroed scratch buffer (`internal_screen` pointed at it for the call): they never write
  0, so every non-zero byte is theirs.
* **whether it has HD art**: a fixture diamond (bank `fixt_data[0]`, sprite size of the zoom) is an
  HD tile, a people sprite (bank `people_data[0]`, size 16/8/4, not while an overlay is held) an HD
  walker.  The sprite number comes from `sprite_start` (diamonds, looked up in the bank header) or
  `sprite_image_no` (people, checked against the header).

Per logical pixel c2hd keeps three op numbers: `lastNH` (the last op *without* HD art that covered
it), `own` (the last op of any kind) and `tile` (the HD tile under it).  Op numbers keep rising from
frame to frame, so nothing has to be cleared: a number below the frame's first op is stale.  An HD
walker also keeps, for the pixels it covered, the byte that was there before it and whether that
byte belonged to an HD op.

Two checks catch drawing that the hooks do not see.  Per pixel c2hd also keeps the byte the last
recorded op left there (a diamond's bytes are read back after the call, a sprite's and a hat's are
its source bytes); when the top pass ends, every pixel of the view that holds a different byte was
drawn by code c2hd does not follow and counts as drawn after everything (in the tests: none).
Then c2hd copies the finished 8-bit frame; anything drawn into the view later (the diamond pointer,
the "Game Paused" banner, ...) differs from that copy and always wins.

The re-draw is tied to the buffer the passes drew into, not to `internal_screen` (see section 3):
a copy from that buffer to a window that is not a dialog gets the HD layer.  If more than a quarter
of the view has changed since the passes, the buffer holds something else by now (the other map)
and the frame is dropped until the city is drawn again.

**Re-drawing.**  `scaled_blit` first enlarges the 8-bit frame as before (so everything without HD art
is today's look), then for each screen pixel *p* over logical pixel *q* of the city:

1. HD terrain: if `tile[q]` is this frame's and newer than `lastNH[q]`, and *q* still holds what the
   city render left there, *p* takes the HD tile's pixel (opaque: the original diamond mask decides
   where a tile ends, so tiles meet exactly as in the game).
2. HD walkers, in drawing order: inside the walker's box, where no later op without HD art covered
   *q*: if the walker itself covered *q* and what it covered was not HD, *p* first gets back the
   enlarged byte from under the walker; then the HD figure is blended on top with its alpha.

That keeps painter's order exactly: building tops, markers and anything else without HD art still
hide the HD terrain and people behind them; HD people stand on HD ground; and where an HD figure is
narrower than the original, what was behind the original shows instead of the old pixels.

**One sheet for every zoom.**  Every sprite is scaled from one picture, the HD one or else the zoom-0
original, to the size the zoom needs, area-averaged and cached per size.  CITYFIX2/3, LTLMEN2B/3B and
the other small banks are never what the player sees.

**Art.**  `hd\CITYFIXT\NNN.png` (232x120 RGBA) and `hd\LTLMEN1B\NNN.png` (64x64 RGBA), NNN = the
original sprite number, in the game folder (`[Style] HDArt=hd`; any size works, each picture is
scaled into its sprite's box).  CITYFIXT (14-108, 112-135; installed 2026-12-10) was generated to
`AssetExport\hd\CITYFIXT_spec.md` and joined up tile by tile: `AssetExport\hd\gen\README.md`.  The
earlier set cut from `CITYFIXT_hd.jpg` is in `AssetExport\hd\CITYFIXT_from_sheet_2026-12-09` with its
`map.csv`.  LTLMEN1B is cut from `LILMEN1_hd.jpg` (`map.csv` records which part became which sprite).
`make_install.ps1` copies them to `Game\hd`. `[Style] HDKeep` (default empty) lists CITYFIXT numbers
that keep the original even though a picture exists; `HDKeepPeople` does the same for LTLMEN1B.  The
first, cut set's water, bridge and aqueduct tiles did not follow the originals' geometry, so until the
generated set was installed (2026-12-10) the default kept 46-97,112-135.  Missing files simply fall back; with no files at all
the feature switches itself off.

**Edges.**  The game decides which tile owns a pixel at 1x, so enlarged tiles would meet on an
f-pixel staircase.  With `[Style] HDSmoothEdges=1` (default) the composite measures each terrain pixel
against the true diamond of its tile (half width = half the lattice pitch); within half a pixel of
that edge, or past it, it mixes in the neighbour across it (found once per frame: the tile drawn last
at the neighbour's centre, if its box sits exactly half a pitch away).  Only where both tiles have an
HD picture; next to an original the staircase stays.

**Code.**  `tools\hd\hdsprites.c` (+ `hdsprites.h`): the hooks, the recording and `hds_composite`;
`c2hd.c` calls `hds_setup` at start-up and `hds_ready` / `hds_composite` in `scaled_blit`.  The hooks
check every patched routine's first bytes and the two passes' first bytes before patching anything:
on a different exe nothing is hooked.  Test builds (`build_c2hd.py -DC2HD_TEST`): F7 switches the
re-draw off and on, F6 writes statistics to c2hd.log (ops per kind, pixels drawn and skipped and why,
pixels drawn by code not followed, composite time), and the masks are logged once per zoom.

## 4a. Tests (scratch copy of Game\, CAESAR2_WIDE.EXE, Scale 2, a developed city)

`city_hd_sprites_z0.png`, `_z1.png`, `_z2.png`: PrintWindow captures, HD off above, on below.

* All three zoom levels draw the HD terrain and walkers in place, with buildings, roofs and the
  banner on top; tiles at the view's left and right edges (half diamonds) line up.
* With the re-draw off (F7) the window equals a run with `HDSprites=0` except for animated water and
  walkers that moved: recording does not change the game's frame.  `HDSprites=0` hooks nothing.
* Composing costs about 2.3 to 2.7 ms per frame for a 1580 x 980 view.
* What the tests show about the art (not the code): several HD river and road tiles do not join
  their neighbours the way the originals do (the originals' road tiles are a narrow raised road with
  grass margins, the HD ones are paved edge to edge, and some house-plot tiles became paving);
  CITYFIXT 0-13, 21, 47, 52, 54, 57, 62, 63, 67, 71, 73, 77, 85, 86, 89, 93, 101, 103, 104, 109-111,
  117, 121-123, 136-139 and LTLMEN1B 1, 7, 11-13, 16, 19, 21, 24, 25, 34, 38, 40, 43, 80-95 have no
  picture, among them river animation frames.  With the default `HDKeep` the rivers, bridges and
  aqueducts are the originals (they join up again) and grass, flowers, trees and paving are HD.

## 4b. All sheets, and the smooth zoom (2026-12-13)

**Sheets.**  CITYFIXT, HOUSES1, LTLMEN1B, BUILD1A-D, CITYTOP1 and OVERLAY1 are all re-drawn at screen
resolution.  Without an HD picture the zoom-0 original is used: near colours averaged to even out the
dither, then enlarged 4x (Catmull-Rom) with a hard outline.  Hats (building tops) are drawn over their
own ground diamond and their straight sides carried 1 px over the joint, so no seam shows.  Hats and
roofs are found by comparing the recorded bytes with the sheet; for right roof halves the two joint
columns are left out, because the game fills them from the wrong bytes.

**Houses.**  `hd\HOUSES1\000..059.png`: all parts of the 32 stages, generated with Tripo from the
original sheet.  Raw results and tools: `AssetExport\hd\gen\houses`.

**Public buildings** (2026-12-13).  551 sprites in `hd\HOUSES1\060..105`, `BUILD1A-D`, `BUILD1F`, plus the
pieces that cover people in `CITYTOP1\49..58` (gate roofs, aqueduct arches), also from Tripo.  Tools and
raw results: `AssetExport\hd\gen\buildings`.  In odd years with 2000 or more people the game loads
BUILD1F (circuses with a crowd) over BUILD1D in the same bank; `bank4_sheet` tells the two apart by 16
bytes that differ.  The game does this only at the year's end (`swap_circus_gfx` **0x495FBA**), so
`redraw` calls it again whenever a level change has reloaded the banks.

**Paused.**  The "Game Paused" sign can cover much of the view, so `regrey` accepts a frame with 75 %
grey pixels, and `grey_undone` sees the colours come back.  If a frame is lost while the game draws no
new one, `zm_tick` asks for one redraw (`hds_lost`).  Buffer pixels beyond the map's edge are cleared so
the sign is whole.  A game that is not in front draws nothing at all; the wheel is ignored then.

**Camera** (`tools\hd\zoom.c`, `[Style] SmoothZoom=1`).  The city is not one textured plane: the game
paints flat sprites tile by tile into an 8-bit frame.  The camera is P (screen pixels per tile) and
a centre in tiles and rows (4 rows per tile width).  The game's level 0/1/2 only decides how many
tiles it draws; c2hd picks the closest one that still covers the window.  With F = P / {60,28,12}
a frame pixel b lands at X = (b+1)F + Sx, Y = bF + Sy, and the pointer uses the exact inverse.
P runs from 12 x scale (the game's farthest) to 120 x scale (twice the game's closest).  The wheel
zooms by 1.16 per notch at the pointer; commands 1013-1015 (in), 1017/1018 (out), 1019 (all the way
out), 1020 (toggle) and 1021 (all the way in) glide around the centre.  Outside the map is black.

**Grey view.**  Behind messages the game swaps every index for a grey one; `regrey` recognises that and
keeps the art and the zoom, in grey.
A frame we ask for while the view is grey (`zm_tick`: the recorded frame no longer covers the window, or was
lost) is greyed with the game's own table (`hds_grey_table`, `hds_grey_apply`).  It must be drawn in the buffer
of the frame on show (`hds_frame_bits`): with a message up the window is not painted from `G_INTERNAL`
(**0x523CA0**).  Drawn there, the window kept the old frame, unfiltered and too small.
`regrey` takes up to 2 % of coloured pixels: indices the first grey frame did not hold have no entry in the table.

**Tested** (scratch copy, posted messages, Scale 2, 1621 x 1025 view): the whole range by wheel,
scrolling at seven sizes, the commands, tile outline at four sizes, placing a house at the closest
size, water overlay, loading a game, province and back (it keeps its own steps), SmoothZoom=0.  836,238
building tops matched with none missed in that run; an earlier one had one miss, a top cut by the upper
edge.  Composing 1 to 2 ms.  The release build was checked with the zoom commands only: another window
covered the test copy, and the release build zooms by wheel only where the city is really under the
pointer.

## 4c. Extra people (2026-12-13)

`tools\hd\crowd.c`, `[Style] Crowd=2` (1 = off, up to 5).  The game has at most 200 walkers, all with a job.
The extra people are drawn only: they live in `crowd.c`'s own list, with its own random numbers, and
are recorded as ops in our list, never blitted into the game's frame.  The file reads, and never writes:

| What | v1.01 |
|---|---|
| `citizen_list[201]`, 58 bytes: +0 exists, +2 type, +3 heading, +0x1F step, +0x34 picture | **0x568800** |
| `citizen_intelligence`, one tick of all walkers (hooked: the crowd moves after it) | **0x4B3D20** |
| `place_sprite(edge)`, the walkers of one square (hooked: the crowd's ops follow) | **0x479C8C** |
| `pm_shown_ptr`, the square being drawn; `pm_shown_y` | 0x52C0B8; 0x54F8A0 |
| `map_direction` (0, 2, 4, 6) | 0x54B6E8 |
| `walking_x/y_ofsets_zoom0..2`, `[8][16]` each | 0x4DA200 .. 0x4DA480 |

* How many: (Crowd - 1) x the ordinary walkers (types 1, 2, 4, 5, 6; not barbarians and rioters).
* They start and end beside a house (base_kind 0x82-0xA1), fading in and out over one square, and keep to
  squares with the road bit (terrain 0x20).  Straight on is likelier than a turn; 10 squares from the
  last house they turn round.  2 ticks a step, as the game's walkers on a road.
* Pictures: LTLMEN1B 137-160 (a set the game never shows), 54-77 and 27-50, picked by hand (`WALK`) so a
  man keeps his clothes from step to step and every frame has an HD picture.
  (2026-12-13) `WALK` is now 137, 54, 27: whole sets, since the walker pictures were made again.  Picture =
  set + 3 x heading + step; headings on the screen 0 right-up, 1 right, 2 right-down, 3 down, 4 left-down,
  5 left, 6 left-up, 7 up; 6, 7 and 0 show the back.  All sheets: `AssetExport\animations`.
* Paused or slow game: no tick, no step.  Another city opened: whoever is not on a road is gone, and the
  streets are filled at once.
* Proof of "no effect": the test build sums all writable memory of the game before and after each crowd
  tick and counts the changes (F6, "game memory changed").

## 4d. Moving water (2026-12-13)

`tools\hd\water.c` (the pattern) and `hdsprites.c` (`split_water`, `build_water`, `wat_px`), `[Style] WaterAnim=1`.
The game turns the palette entries 0x40-0x47 every 300 ms (its loop at 0x460C50) unless it is paused
(byte **0x4E1918**), scrolling, or not the active program (int **0x51BE70** != 1).  We read the first and last.

* **Masks.**  `hd\<SHEET>\NNN_w.png`, grey, same size as the picture, white = water; made from the picture's
  blue by `AssetExport\hd\gen\water\make_masks.py`.  No mask, or another size: the picture stays still.
* **At load** (`split_water`) the painted ripples are taken out of the water and kept apart as steps between
  the water's own dark and light colour.  2 px along a bank stay as painted, or its stones would sway in;
  towards the picture's border the ripples fade, because the next tile's are not known.
* **The pattern** is a loop of 64 pictures of 256 x 256 (4 s, blended from one to the next), with 5 sizes:
  ripple lines between wandering points, and two swells that move the painted ripples by up to 3.4 % of a
  tile.  It repeats every 2.7 tiles and drifts slowly.  Made at start-up in about 0.1 s.
* It is laid on the map (`g_fpx + (X - Sx) / P`), so it crosses tile joins and stays put while scrolling.
* The game redraws the city all the time while it runs; where it does not, `hds_water_due` asks for a
  redraw 30 times a second, only when the last picture held water.
* Tests: `C2HD_TEST` builds write the next n pictures to `dump\` on WM_APP + 0x52, and take the pointer from
  posted mouse messages, so the game can be driven on a desktop nobody sees (CreateDesktop).

## 5. Limits and next steps

* CITYTOP animations (fire, flags, goods) and the report overlays have no HD art yet and are drawn from
  the smoothed originals; put NNN.png into `hd\CITYTOP1` or `hd\OVERLAY1` to replace them.
* Edges between an HD tile and a building without art follow the original diamond's pixel steps
  (1.5 screen pixels at Scale 1.5).
* Water that the game animates by palette has no counterpart in a fixed HD picture; water animated
  by swapping sprite numbers needs a picture for every frame.
* Not tested: the standard exe, other monitor sizes and scales, the real mouse, map rotation, report
  overlays, battles, people walking under a gate roof.
* A tile outline is picked a few pixels too low near its lower edge, as in the original.
