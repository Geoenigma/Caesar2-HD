# Caesar II HD

**A passion project that brings *Caesar II* (1995) to the modern age.**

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

## What it does

* **HD city.** The terrain, all 32 stages of housing, every public building and the people in the
  streets are redrawn in high detail.
* **Smooth zoom.** Use the mouse wheel to glide from the whole map down to street level, twice as
  close as the original game allowed.
* **Livelier streets.** Twice as many citizens walk the roads. The extra ones are only for show, so
  the way the game plays does not change. You can choose one to five times as many.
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
* **Helpful overlays.** See how far a building reaches before you place it, and where the water goes.
* **Runs on modern Windows.** No CD in the drive, no compatibility tricks, and a game speed that suits
  today's computers.
* **An illustrated manual** in HTML, plus working in-game help.

*Left: the original graphics, enlarged. Right: Caesar II HD.*

![The original graphics on the left, the HD city on the right](docs/images/before_after.jpg)

![Walls, gates, circuses and forums](docs/images/public_buildings.jpg)

![A full house at the Circus Maximus](docs/images/circus_maximus.jpg)

![The Forum: a Roman family, with the buttons drawn over the picture](docs/images/forum.jpg)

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
* A few terrain and people pictures have no HD version yet, so the original one is shown.

Found a problem? Please [open an issue](https://github.com/Geoenigma/Caesar2-HD/issues) and say what
you were doing and what your screen resolution is.

## For developers

| Folder | What is in it |
|---|---|
| `tools/hd` | The display layer, `c2hd.dll` (C and C++). `python tools/hd/build_c2hd.py` builds it with Visual Studio 2022 |
| `installer` | The one-file installer (C#). `python installer/build_installer.py` builds it with the compiler that comes with Windows |
| `patches` | The patches for the game program: wider city view, no 256-colour prompt |
| `AssetExport/hd` | The HD pictures, one per original sprite number, and the scripts that made them |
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

This is an unofficial fan project. It is not affiliated with or endorsed by the owners of Caesar II.
All trademarks belong to their owners.

The code is licensed under the [GNU GPL v3](LICENSE).
