# Caesar II HD

**A passion project that brings *Caesar II* (1995) to the modern age.**

![The Forum: a Roman family, with the buttons drawn over the picture](docs/images/forum.jpg)

## ☕ Buy me a coffee

This is a passion project, and it will stay free. If it brought back some good memories and you would
like to support the work, you can buy me a coffee. Thank you!

[![Buy me a coffee with PayPal](https://img.shields.io/badge/Buy%20me%20a%20coffee-PayPal-0070BA?style=for-the-badge&logo=paypal&logoColor=white)](https://www.paypal.com/ncp/payment/6X3FY5RM4MV8W)

## About

Caesar II is the city builder a lot of us grew up with. This project modernizes it in high
definition: it keeps the game exactly as it plays, and gives it the resolution, the detail and the
comfort of a game made today. It runs on Windows 10 and 11, fills your screen, and redraws the city
with new HD art.

It is made in my spare time, for the love of the game.

![The city in HD, with the docked Construction panel and the top bar](docs/images/city.jpg)

## New in 1.5 alpha

[Download 1.5 alpha](https://github.com/Geoenigma/Caesar2-HD/releases/tag/v1.5-alpha) ·
[all releases](https://github.com/Geoenigma/Caesar2-HD/releases)

### Crowds on the buildings

People now gather on the buildings: shoppers in the market, citizens in the forum courtyards, worshippers
on the temple steps, bathers outside the baths and spectators outside theatres and arenas. They come and
go: each one walks in, stays a while, turns and strolls a few steps, then leaves, and someone else
takes the place. When you pause the game, they stop too. The streets in front of the buildings stay
clear.

![People in the forum courtyards, on the temple steps and outside the baths](docs/images/crowds.jpg)

The crowds are only drawn. The game does not know about them, so nothing in how it plays changes.
`Bustle=0` turns them off; 2 or 3 brings more. Where they can stand is listed in `hd\crowds.txt`.

### People in proportion

People were a little too tall next to the HD buildings. They are now a quarter shorter
(`PeopleSize=75`), and each casts a soft shadow on the ground (`PeopleShadow=1`). Where they walk does
not change.

![The same street with people at full size (left) and at 75 % (right)](docs/images/people_size.jpg)

Half of the market traders, businessmen and tax collectors now look like one of the new people
(`WalkerPeople=50`). A trader can be a woman with a basket, a matron or a young woman. A businessman can
be the workman with his sack or the noble lady. A tax collector can be the old man in a toga. Only
their picture changes; what they do is the game's. You can also zoom in 10 % further than before.

### A workshop for every trade

In the original game all 16 industries share one building, told apart only by a small icon on the roof.
Now each trade has its own workshop (`IndustryArt=1`). Each is a tiled hall on the back of its plot with
the trade's own work place inside: the baker's ovens, the winepress, the smith's forge and anvil, the
potter's kilns. In front is a cobbled yard where the goods pile up as the workshop makes more. Every
piece casts a shadow on the ground.

![The same city in 1.4 and in 1.5: winery, pottery and iron works](docs/images/industry_before_after.jpg)

![All 16 workshops, full](docs/images/industry_types.jpg)

The yard shows how much the workshop makes, from idle to full. Its workers do the same: 1 person when
it is idle, then 4, 7 and 10 when it is full. They stand in the hall and in the yard, come and go like
the crowds, and keep clear of the goods.

![An iron works from idle to full](docs/images/industry_fill.jpg)

## What it does

* **HD city.** The terrain, all 32 stages of housing, every public building and the people in the
  streets are redrawn in high detail.
* **Smooth zoom.** Use the mouse wheel to glide from the whole map down to street level, twice as
  close as the original game allowed.
* **Livelier streets.** Twice as many citizens walk the roads. The extra ones are only for show, so
  the way the game plays does not change. You can choose one to five times as many.
* **Crowds on the buildings.** People come and go in the market, the forums, at the temples, the baths and
  the arenas, and in the industry yards.
* **A workshop for every trade.** The 16 industries each have their own building. The goods and the
  workers in the yard grow with how much it makes.
* **Your full resolution.** The city view is larger, everything scales to your desktop, and menus and
  text stay sharp.
* **New people.** Business people, traders, tax collectors, watchmen and citizens are newly drawn, each
  in their own colours, and they face the way they walk. Women now walk the streets too: a matron, a
  young woman, a working woman with her basket and a noble lady, with a workman and an old man in a toga.
* **A living Forum.** The Forum is a painting of a Roman family, and its buttons are glass plates drawn
  over it. Point at the man in red and the Treasurer's button lights up; click a person to open their
  page.
* **Moving water.** Rivers, aqueducts, fountains and baths ripple gently.
* **A new Roman interface.** The Construction panel is part of the screen, at the left or the right as
  you like, and you can hide it. A bar at the top shows population, treasury, month and year. The
  Imperial Treasurer, now with a tribute chart, the Merchant and the game's dialogs get marble,
  parchment and gold.
* **Charts of your city's history.** The Treasurer charts profit and loss month by month, and the
  tribute you have paid each year (see below).
* **Helpful overlays.** See how far a building reaches before you place it, and where the water goes.
* **Runs on modern Windows.** No CD in the drive, no compatibility tricks, and a game speed that suits
  today's computers.
* **An illustrated manual** in HTML, plus working in-game help.

*Left: the original graphics, enlarged. Right: Caesar II HD.*

![The original graphics on the left, the HD city on the right](docs/images/before_after.jpg)

![Walls, gates, circuses and forums](docs/images/public_buildings.jpg)

![A full house at the Circus Maximus](docs/images/circus_maximus.jpg)

## Charts: your city's history

The original Treasurer shows one year of accounts. Caesar II HD keeps your city's history and charts it.
Open it from the Forum: point at the man in red and click.

![The Treasurer: accounts, a monthly profit and loss chart and the tribute paid each year](docs/images/treasurer_chart.jpg)

* **Profit and loss by month.** Each month's result is a bar: green for a profit, red for a loss.
  The treasury runs as a line above the bars. The chart shows the last 24 months. Point at a month to
  read its figures: taxes earned, money spent and the treasury at month's end.
* **Tribute by year.** Every year's tribute to Rome is a bar, and this year's estimate is hatched. The
  total paid is written below.
* **Accounts and estimate side by side.** Last year's accounts sit next to this year's estimate, and each
  shows its surplus or loss in a coloured tag. The tax buttons and sliders show the average bill per
  citizen as you change the rate.
* **The history is kept with your saved game.** As each month ends, the game's own figures are written
  down: the treasury, what was spent and a twelfth of the year's tax. They are kept in a small
  `<name>.trend` file next to the saved game in `SAVE`. Load the game and the chart is back. The
  automatic `lastyear.sav` gets one too. A game saved before you installed Caesar II HD starts a
  fresh chart from the next month.

The chart only reads the game's figures. It never changes them. `[Treasury] Chart=0` in `c2hd.ini`
turns it off.

## What you need

* Your own copy of **Caesar II for Windows 95, version 1.01**: the CD itself, or an image of it
  (`.iso`, `.bin`/`.cue`). The installer checks the version and stops if it is a different one.
* Windows 10 or 11, 64-bit.

**No part of the original game is included here.** This repository and the installer hold only the new
code, the new art and the tools. You need to own the game.

## Install

1. Download **`Caesar2-HD-Setup.exe`** from the
   [releases page](https://github.com/Geoenigma/Caesar2-HD/releases) and start it.
2. Choose your CD image, or put the disc in your CD drive.
3. Click **Install**, then **Play now**.

![The installer](docs/images/installer.png)

The installer only reads your disc, and it does not need administrator rights. You can remove the game
again in Windows **Settings → Apps**; your saved games are kept. To update, install a newer version into
the same folder.

> Windows may show "Windows protected your PC", because the installer has no paid signature. Choose
> **More info → Run anyway**, or use the script below if you prefer to see every step.

<details>
<summary>Install with the script instead</summary>

This needs [Python 3](https://www.python.org/downloads/) on your PATH.

1. Download this repository (**Code → Download ZIP**) and unpack it, or clone it.
2. Put your CD image in the folder and name it `CAESAR2.ISO`.
3. Open PowerShell in the folder and run:

   ```powershell
   powershell -ExecutionPolicy Bypass -File make_install.ps1
   ```

   If your image is somewhere else, add `-Iso "D:\path\to\your.iso"`.

4. Start `Game\Caesar2HD.exe`.

</details>

## Controls

| Key | What it does |
|---|---|
| Mouse wheel | Zoom at the pointer |
| W A S D or arrow keys | Scroll the city |
| V | Show or hide a building's reach while placing it |
| O | Show or hide the water overlay |
| Tab | Show or hide the Construction panel |
| Shift+Tab | Move the Construction panel to the other side (or right-click its button in the top bar) |

The settings are in `c2hd.ini` in the game folder, with a comment for each one. You can turn the HD art, the smooth
zoom and the new panels on or off one by one. `Layout=classic` brings the floating windows back.

## Not finished yet

* The province map and the battles still use the original graphics, enlarged.
* Fire, flags, goods icons and the report overlays in the city still use smoothed original graphics.
* The crowds and the industry workers are not drawn while an overlay (water, reach) is shown, or when
  zoomed far out.
* A few terrain and people pictures have no HD version yet, so the original one is shown.

Found a problem? Please [open an issue](https://github.com/Geoenigma/Caesar2-HD/issues) and say what
you were doing and what your screen resolution is.

## Release history

| Version | What came with it |
|---|---|
| [1.5 alpha](https://github.com/Geoenigma/Caesar2-HD/releases/tag/v1.5-alpha) | Crowds on the buildings, people in proportion with shadows, a workshop for each of the 16 trades |
| [1.4 alpha](https://github.com/Geoenigma/Caesar2-HD/releases/tag/v1.4-alpha) | The Forum painting with its glass buttons, women in the streets, the Construction panel at the left or right |
| [1.3 alpha](https://github.com/Geoenigma/Caesar2-HD/releases/tag/v1.3-alpha) | New people facing the way they walk, the docked Construction panel and top bar, moving water, the one-file installer, the Treasurer's tribute chart |
| [1.1 alpha](https://github.com/Geoenigma/Caesar2-HD/releases/tag/v1.1-alpha) | Livelier streets: twice as many citizens |
| [1.0 alpha](https://github.com/Geoenigma/Caesar2-HD/releases/tag/v1.0-alpha) | The first release: HD terrain, houses and public buildings, smooth zoom, full resolution, the Treasurer's monthly profit and loss chart |

## For developers

| Folder | What is in it |
|---|---|
| `tools/hd` | The display layer, `c2hd.dll` (C and C++). `python tools/hd/build_c2hd.py` builds it with Visual Studio 2022 |
| `installer` | The one-file installer (C#). `python installer/build_installer.py` builds it with the compiler that comes with Windows |
| `patches` | The patches for the game program: wider city view, no 256-colour prompt |
| `AssetExport/hd` | The HD pictures, one per original sprite number, and the scripts that made them |
| `AssetExport/hd/gen/industry` | The industry workshops: parts sheets, layouts and the scripts that build them ([README](AssetExport/hd/gen/industry/README.md)) |
| `AssetExport/hd/gen/crowds` | Where the crowds stand (`make_spots.py` writes `hd\crowds.txt`) |
| `design`, `docs` | How the drawing works, the interface design and the [technical notes](docs/TECHNICAL_NOTES.txt) |

The display layer records what the 1995 engine draws and redraws it from the HD pictures at your
screen's resolution. The game's own logic is untouched. See
[design/city_hd_sprites.md](design/city_hd_sprites.md).

## Credits

* *Caesar II* was created by Impressions Games and published by Sierra On-Line.
* The [caesar2-reconstruction](https://github.com/second-impressions/caesar2-reconstruction) project
  made it possible to understand how the game works inside.
* The HD building art was made with AI image tools (Tripo) from the original designs, then cut,
  aligned and checked against the game's sprites.
* The industry workshops are put together from parts sheets made for this project. The pieces are cut
  out, placed on the plot and given shadows by script.

This is an unofficial fan project. It is not affiliated with or endorsed by the owners of Caesar II.
All trademarks belong to their owners.

The code is licensed under the [GNU GPL v3](LICENSE).
