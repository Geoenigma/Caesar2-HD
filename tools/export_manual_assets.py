#!/usr/bin/env python
"""Export every Caesar II (Win95 v1.01) picture that BuildingExport does not cover.

Standalone, stdlib only (reuses the decoders in export_buildings.py next to this file):
    python -I export_manual_assets.py <GameDir> <OutDir>

Writes, under <OutDir>:
  pictures/<NAME>.png     single-picture PL8 files (building illustrations, busts, event
                          pictures, full-screen backgrounds) with their own .256 palette
  lbm/<NAME>.png          the Windows-only LBM screens in C2Win95\\DATA (Forum, Ratings, ...)
  sprites/<NAME>/NNN.png  every sprite of the multi-sprite PL8 files (icons, walkers,
                          province buildings, interface panels, battle units, ...)
  sheets/<NAME>.png       a contact sheet per multi-sprite file, sprites in index order,
                          16 per row, so an index can be read off the sheet
  index.csv               one row per written file

City buildings and houses (BUILD*.PL8, HOUSES*.PL8) are skipped: BuildingExport has them.

Palettes: a PL8 uses the .256 of the same name when the game ships one.  Otherwise the
fixture palette of the map it is drawn on: city (CITYFIXT.256), province (PROVFIXT.256)
or battle (BATLFIX2.256); see PALETTE_RULES.  Index 0 is transparent in sprites.
"""
import csv
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from export_buildings import PL8, load_palette, write_png_rgba  # noqa: E402

SKIP_PREFIXES = ("BUILD", "HOUSES")

# first matching prefix wins; checked only when no same-name .256 exists
PALETTE_RULES = [
    (("PRVBLD", "PROVFIX", "INT_PROV", "MY_STDS", "MOUNTNS"), "PROVFIXT.256"),
    (("INT_BATL", "BATLFIX", "HORSEB", "PACAVA"), "BATLFIX2.256"),
    (("RAT_FRON",), "RAT_BACK.256"),
    (("FORUMBIT",), "FORUM.256"),
    (("MESS1",), "MESSAGE.256"),
]
# battle unit sets in C2Win95\PL8: two-letter army code + zoom digit + weapon code
UNIT_ARMIES = ("AF", "AR", "BR", "CA", "EG", "GK", "GL", "GM", "HN", "PA", "RO")


def find_ci(folder, name):
    """Case-insensitive file lookup."""
    if not os.path.isdir(folder):
        return None
    low = name.lower()
    for f in os.listdir(folder):
        if f.lower() == low:
            return os.path.join(folder, f)
    return None


def palette_for(game, name):
    p = find_ci(game, name + ".256")
    if p:
        return p, name + ".256"
    for prefixes, pal in PALETTE_RULES:
        if name.startswith(prefixes):
            return find_ci(game, pal), pal
    if name[:2] in UNIT_ARMIES and len(name) > 2 and name[2].isdigit():
        return find_ci(game, "BATLFIX2.256"), "BATLFIX2.256"
    return find_ci(game, "CITYFIXT.256"), "CITYFIXT.256"


def to_rgba(idx, pal, transparent):
    out = bytearray(len(idx) * 4)
    for k, v in enumerate(idx):
        r, g, b = pal[v]
        out[k * 4:k * 4 + 4] = bytes((r, g, b, 0 if (transparent and v == 0) else 255))
    return out


def decode_sprite(pl, i):
    s = pl.sprites[i]
    idx, w, h, _ = pl.decode(i)
    return idx, w, h, s.blit


def sheet(path, items, cols=16, pad=4, bg=(40, 40, 48, 255)):
    """items: list of (rgba, w, h) in index order."""
    if not items:
        return
    cw = max(w for _, w, _ in items) + pad
    ch = max(h for _, _, h in items) + pad
    rows = (len(items) + cols - 1) // cols
    W, H = cols * cw + pad, rows * ch + pad
    can = bytearray(bytes(bg) * (W * H))
    for n, (rgba, w, h) in enumerate(items):
        x0 = pad + (n % cols) * cw
        y0 = pad + (n // cols) * ch
        for y in range(h):
            for x in range(w):
                a = rgba[(y * w + x) * 4 + 3]
                if a:
                    o = ((y0 + y) * W + x0 + x) * 4
                    can[o:o + 4] = rgba[(y * w + x) * 4:(y * w + x) * 4 + 4]
    write_png_rgba(path, W, H, can)


def read_lbm(path):
    """IFF PBM (chunky) or ILBM-free LBM: returns (w, h, idx, pal8)."""
    d = open(path, "rb").read()
    assert d[:4] == b"FORM", "not IFF"
    kind = d[8:12]
    pos = 12
    w = h = comp = 0
    pal = None
    body = None
    while pos + 8 <= len(d):
        cid = d[pos:pos + 4]
        size = struct.unpack_from(">I", d, pos + 4)[0]
        chunk = d[pos + 8:pos + 8 + size]
        if cid == b"BMHD":
            w, h = struct.unpack_from(">HH", chunk, 0)
            comp = chunk[10]
        elif cid == b"CMAP":
            pal = [(chunk[i * 3], chunk[i * 3 + 1], chunk[i * 3 + 2]) for i in range(len(chunk) // 3)]
        elif cid == b"BODY":
            body = chunk
        pos += 8 + size + (size & 1)
    if kind != b"PBM ":
        raise ValueError("%s: %s LBM not supported" % (path, kind))
    if comp == 1:  # ByteRun1
        out = bytearray()
        i = 0
        while i < len(body) and len(out) < w * h:
            n = body[i]
            i += 1
            if n < 128:
                out += body[i:i + n + 1]
                i += n + 1
            elif n > 128:
                out += bytes([body[i]]) * (257 - n)
                i += 1
        body = bytes(out)
    # rows are padded to even width in PBM
    stride = w + (w & 1)
    idx = bytearray()
    for y in range(h):
        idx += body[y * stride:y * stride + w]
    while len(pal) < 256:
        pal.append((0, 0, 0))
    return w, h, bytes(idx), pal


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    game, out = argv[1], argv[2]
    os.makedirs(out, exist_ok=True)
    rows = []
    sources = [game, os.path.join(game, "C2Win95", "PL8")]
    for folder in sources:
        if not os.path.isdir(folder):
            continue
        for f in sorted(os.listdir(folder)):
            if not f.upper().endswith(".PL8"):
                continue
            name = f[:-4].upper()
            if name.startswith(SKIP_PREFIXES):
                continue
            path = os.path.join(folder, f)
            try:
                pl = PL8(path)
            except Exception as e:  # noqa: BLE001
                print("skip %s: %s" % (f, e))
                continue
            pal_path, pal_name = palette_for(game, name)
            pal = load_palette(pal_path)
            if len(pl.sprites) == 1:
                idx, w, h, blit = decode_sprite(pl, 0)
                rel = "pictures/%s.png" % name
                write_png_rgba(os.path.join(out, rel), w, h, to_rgba(idx, pal, blit != 0))
                rows.append((rel, f, 0, w, h, pal_name))
                continue
            items = []
            for i in range(len(pl.sprites)):
                try:
                    idx, w, h, blit = decode_sprite(pl, i)
                except Exception as e:  # noqa: BLE001
                    print("skip %s/%d: %s" % (f, i, e))
                    continue
                if w == 0 or h == 0:
                    continue
                rgba = to_rgba(idx, pal, True)
                rel = "sprites/%s/%03d.png" % (name, i)
                write_png_rgba(os.path.join(out, rel), w, h, rgba)
                rows.append((rel, f, i, w, h, pal_name))
                items.append((rgba, w, h))
            sheet(os.path.join(out, "sheets", name + ".png"), items)
            print("%-14s %3d sprites  palette %s" % (f, len(items), pal_name))
    data = os.path.join(game, "C2Win95", "DATA")
    if os.path.isdir(data):
        for f in sorted(os.listdir(data)):
            if not f.upper().endswith(".LBM"):
                continue
            try:
                w, h, idx, pal = read_lbm(os.path.join(data, f))
            except Exception as e:  # noqa: BLE001
                print("skip %s: %s" % (f, e))
                continue
            rel = "lbm/%s.png" % f[:-4].upper()
            write_png_rgba(os.path.join(out, rel), w, h, to_rgba(idx, pal, False))
            rows.append((rel, f, 0, w, h, "embedded"))
            print("%-14s LBM %dx%d" % (f, w, h))
    with open(os.path.join(out, "index.csv"), "w", newline="") as fh:
        wr = csv.writer(fh)
        wr.writerow(["png", "source", "sprite", "width", "height", "palette"])
        wr.writerows(rows)
    print("%d files written to %s" % (len(rows), out))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
