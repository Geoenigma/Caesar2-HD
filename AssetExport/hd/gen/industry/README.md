# Industry buildings

In the original game all 16 industry types share one building. Caesar II HD gives each type its own
(`[Style] IndustryArt=1` in `c2hd.ini`). All 16 use the same empty L-shaped workshop:

* The hall stands on the back 2 x 2 of the 3 x 3 site, with the trade's work place inside it.
* A cobbled yard fills the front L. The yard fills with goods as the industry produces more (fill 0
  idle or empty .. 3 full).
* Workers stand in the hall and the yard, more of them the fuller the building is: 1, 4, 7, 10.

The pieces come from four parts sheets made for this project:

| Sheet | Background | Types |
|---|---|---|
| `kit/sheet.jpg` | grey | bakery, jeweler, pottery works, silk dealer, and the empty building |
| `kit/b/sheet.jpg` | white | winery, lead works, glass works, spice dealer |
| `kit/c/sheet.jpg` | dark | butcher, iron works, marble works, ivory dealer |
| `kit/d/sheet.jpg` | beige | tailor, copper works, stone works, fish monger |

## Make the pictures again

```
python make_kit_items.py kit        # cut each sheet into pieces (kit\items\NN.png); also kit\b, kit\c, kit\d
python make_industry_kit.py         # all 16 types -> ..\..\INDUSTRY\TT\F\062..070.png and kit\spots\TT.txt
python ..\crowds\make_spots.py      # adds the workers' spots to ..\..\crowds.txt (needs the building export)
```

* **The cutter** finds the background from the sheet's border inward. It removes drop shadows and
  enclosed gaps, and keeps textured stone that is close to the paper colour.
* **A layout** (`kit/layouts/TT_Name.txt`) has one line per piece: `piece u v fill scale lift`.
  * `u` and `v` are where the piece stands on the 3 x 3. The hall is 0..2, the yard is beyond 2.
  * `fill` is the output level from which the piece is shown.
  * `lift` puts a piece on a table.
  * `b12` is piece 12 of sheet b. A trailing `m` mirrors a piece, so it faces the other way.
* **Shadows:** each standing piece casts its outline onto the ground toward the lower right
  (`SH_K`, `SH_Q`, `SH_BLUR`, `SH_STRENGTH` in `make_industry_kit.py`).
* **Workers' spots** keep clear of every piece the building shows (`WORKERS`, `STAY0`, `STAY1`, `AWAY`).
  A preview is written to `art/TT_Name/spots.png`.

`make_industry_art.py` holds the shared helpers: the frame, cobbles, cutting into the game's nine
squares, and the overview.
