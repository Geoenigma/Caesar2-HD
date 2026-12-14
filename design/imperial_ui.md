# Imperial UI: the look, broken into parts

Reference: the Treasurer mock-up (`design/reference/treasurer_mockup.jpg`).  Everything below is drawn by
`tools/hd/imperial.cpp` (GDI+, anti-aliased) in a 2000 x 1125 design space that is scaled to the window, so
one set of numbers works at any size.  The Treasurer is the first screen built from these parts; the same
parts are meant for every other report and dialog.

## 1. Tokens

### Colours

| Token        | Hex       | Use                                                     |
|--------------|-----------|---------------------------------------------------------|
| `ink`        | `#2E2418` | headings, labels, body text                             |
| `ink-soft`   | `#6B5B45` | captions, axis labels, secondary text                   |
| `parchment`  | `#F8F2E4` | card fill (top)                                         |
| `parchment-2`| `#EFE5CF` | card fill (bottom), field fill                          |
| `rule`       | `#DCCCAA` | hair rules under headings, row separators, grid         |
| `gold`       | `#C9A04A` | frames, knobs, ornaments                                |
| `gold-hi`    | `#F3DB94` | top of gold gradients, highlights                       |
| `gold-lo`    | `#8A6424` | bottom of gold gradients, outlines of gold text         |
| `red`        | `#7B1E1B` | title plaque, bands, primary button, steppers           |
| `red-hi`     | `#A33029` | top of red gradients, hover                             |
| `red-lo`     | `#4A100E` | bottom of red gradients, pressed                        |
| `marble`     | `#ECE6DA` | architecture (columns, cornice, walls)                  |
| `marble-2`   | `#D6CDBC` | marble veins and shading                                |
| `gain`       | `#3A8F5A` | income amounts, profit bars, employment ring            |
| `loss`       | `#C23B2E` | costs, loss bars, "net loss" badge                      |
| `estimate`   | `#D2641E` | estimate badges (projected, not yet booked)             |
| `treasury`   | `#3A6EA8` | the treasury line                                       |

Surfaces are never flat: parchment, gold and red are vertical gradients (hi -> base -> lo); marble and red
marble are procedural textures (fractal noise + veins, tiled mirrored so they never seam).

### Type

| Role      | Face (first installed wins)                      | Design size | Notes                                      |
|-----------|--------------------------------------------------|-------------|--------------------------------------------|
| Display   | Palatino Linotype Bold, Book Antiqua, Georgia    | 34-60 px    | capitals, tracked +6%, gold gradient fill, dark outline, drop shadow |
| Heading   | Palatino Linotype Bold                           | 26 px       | capitals, `ink`, tracked +4%               |
| Body      | Segoe UI                                         | 20-22 px    | `ink`                                      |
| Strong    | Segoe UI Semibold                                | 20-22 px    | amounts, field values, tab labels          |
| Caption   | Segoe UI                                         | 16-18 px    | `ink-soft`                                 |

`c2hd.ini [Style] DisplayFont=` / `BodyFont=` override the faces (e.g. Cinzel, if installed).
Numbers: thousands separators ("13,140 Dn"); signed amounts carry their sign ("+1 Dn", "-341 Dn").

### Shape and spacing

* Card padding 24, header baseline 30 from the card top, hair rule at 52.
* Frame strokes: gold 3 px outside + gold 1 px inset 6 px; corner brackets 18 px.
* Radii: cards 4, fields 4, badges 6, primary button 14, steppers 4, circles for medallions.
* Gutters between cards 20.

## 2. Components

| Component            | What it is                                                                 | Built by            |
|----------------------|----------------------------------------------------------------------------|---------------------|
| **Temple shell**     | background scene, cornice, pediment, two fluted columns with capitals, red frieze and base bands | `imp_shell` |
| **Title plaque**     | red marble plate, gold double frame; display title + caps subtitle (Latin office name, report name, date with AUC year) | `imp_plaque` |
| **Medallion**        | gold coin, rim of beads, wreath; holds the adviser's portrait (art slot) | `imp_medallion` |
| **Close seal**       | red disc in a gold ring with a cream X                                     | `imp_close`         |
| **Laurel sprig**     | gold leaves along a curve; flanks the plaque and the primary button       | `imp_laurel`        |
| **Card**             | parchment panel, gold double frame, corner brackets, caps heading, hair rule | `imp_card`       |
| **Badge**            | small filled pill with caps text (net loss / surplus / estimate)          | `imp_badge`         |
| **Big figure**       | display-size gold number with unit, icon on the left, caption under it    | Treasurer           |
| **Ring gauge**       | track + `gain` arc, % in display face, caption inside                      | `imp_ring`          |
| **Stepper**          | red square − / + buttons around a parchment value field                   | `imp_stepper_btn`   |
| **Slider**           | rounded track, gold fill to the knob, gold knob with a dark rim           | `imp_slider`        |
| **Ledger row**       | icon, signed amount (gain/loss colour), label, hair separator             | `imp_ledger_row`    |
| **Line icons**       | coins, scales, hammer, column, wreath, citizens, coin (bronze fill)       | `imp_icon`          |
| **Info pill**        | white box with a bold lead-in ("October 298 BC:") and the details         | Treasurer chart     |
| **Legend**           | colour chip + label, right-aligned                                         | Treasurer chart     |
| **Chart**            | treasury line (white dots, blue rim) over profit/loss bars, faint grid, month initials, year brackets | Treasurer chart |
| **Primary button**   | red marble pill, gold frame, gold display caps, laurel on both sides; hover = lighter, pressed = darker | `imp_button` |

States: hover lifts red/gold one step (`*-hi`), pressed drops one (`*-lo`), disabled is 40% opacity.

## 3. Art slots (optional pictures)

Everything has a drawn fallback; a picture in `Game\ui\` replaces it.

| File                         | Size (px)  | Replaces                                   |
|------------------------------|------------|--------------------------------------------|
| `ui\treasurer_bg.jpg`        | 2000x1125+ | the scene behind the temple (fallback: `backgrounds\ratings_Background.jpg`) |
| `ui\treasurer_portrait.png`  | 300x300    | the portrait inside the medallion (round crop) |
| `ui\eagle.png`               | 360x180, transparent | the gold eagle in the pediment (fallback: wreath + SPQR) |

## 4. Carrying it across the game

The game's other windows fall in three groups:

1. **Report dialogs built from controls** (Treasurer, Rome / Emperor, Census, the advisers' text reports,
   New Game options, End of Year): same treatment as the Treasurer: the dialog loses its Windows frame,
   the original controls stay alive but hidden (the game keeps writing into them), and a drawn view reads
   them and the game's variables, and forwards clicks to the original controls.  One layout per dialog,
   all parts from section 2.
2. **Message boxes and small prompts**: a generic skin: shell without columns, a card, primary buttons.

**Implemented (c2hd.dll, `[Style] Dialogs`).**  Group 1 except the Treasurer and group 2 share one generic
skin rather than a drawn view per dialog, because the game draws its own pictures (charts, goods icons, maps)
into controls and keeps changing their text.  The skin keeps the game's controls, enlarges the whole dialog
(`DialogScale`, the c2hd factor for the dialog and its children becomes g_s × k so the game's own painting and
the mouse stay consistent), and restyles by control kind:

| Game control | Skin part |
|---|---|
| caption bar | marble header, red band, gold-caps title plaque, laurels sized to the free space, red close seal |
| client | parchment with soft edges |
| SS_ETCHEDFRAME group box | card (gold double line, corner studs); the static itself is hidden |
| white/black/gray frame (game draws into it) | inset kept visible; gold frame only when larger than an icon cell |
| sunken centred static | plaque (section title) |
| bordered static | cream field |
| push button | red marble pill, gold caps; empty text → gold stud with a red stone |
| up-down | two red arrow buttons |
| edit | cream field |

Text statics placed over an icon cell are moved to start after it (the Merchant lists).  Picture dialogs that
c2hd already scales (the Scaled table) are left alone.
3. **Picture screens drawn by the game** (Forum, ratings, maps, the city): already enlarged by c2hd; they take
   the style through their art (HD backgrounds) and the shared frame colours, not through drawn parts.
