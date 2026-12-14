#!/usr/bin/env python
"""Export every Caesar II (Win95 v1.01) city building as PNG.

Standalone, stdlib only.  Run with:
    python -I export_buildings.py <GameDir> <OutDir> [--zooms 0,1,2]

Decoder logic ported from the retired c2/parsers/pl8_compose.py::decode_iso_tile
(git 2d70204) and cross-checked against src/pm_map1.c / src/map.c.  Building
composition (which sprite goes in which cell) follows src/map.c put_x*_area,
src/data.c diamond_ofsets_* and src/rot_data.c (direction 0 column).
"""
import csv
import os
import struct
import sys
import zlib

# --------------------------------------------------------------------------
# PNG writer (indexed + tRNS, or RGBA)
# --------------------------------------------------------------------------


def _chunk(tag, data):
    c = struct.pack(">I", len(data)) + tag + data
    return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def write_png_rgba(path, w, h, rgba):
    """rgba: bytes/bytearray of w*h*4."""
    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)
        raw += rgba[y * stride:(y + 1) * stride]
    png = b"\x89PNG\r\n\x1a\n"
    png += _chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += _chunk(b"IDAT", zlib.compress(bytes(raw), 6))
    png += _chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


def write_png_indexed(path, w, h, idx, palette):
    """idx: bytes of w*h palette indices; palette: list of 256 (r,g,b). Index 0 transparent."""
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw += idx[y * w:(y + 1) * w]
    plte = b"".join(bytes(c) for c in palette)
    trns = b"\x00"
    png = b"\x89PNG\r\n\x1a\n"
    png += _chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0))
    png += _chunk(b"PLTE", plte)
    png += _chunk(b"tRNS", trns)
    png += _chunk(b"IDAT", zlib.compress(bytes(raw), 6))
    png += _chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


# --------------------------------------------------------------------------
# Tiny 3x5 font for the contact sheets
# --------------------------------------------------------------------------

_FONT_SRC = {
    "A": "010101111101101", "B": "110101110101110", "C": "011100100100011",
    "D": "110101101101110", "E": "111100110100111", "F": "111100110100100",
    "G": "011100101101011", "H": "101101111101101", "I": "111010010010111",
    "J": "001001001101010", "K": "101101110101101", "L": "100100100100111",
    "M": "101111111101101", "N": "110101101101101", "O": "010101101101010",
    "P": "110101110100100", "Q": "010101101111011", "R": "110101110101101",
    "S": "011100010001110", "T": "111010010010010", "U": "101101101101111",
    "V": "101101101101010", "W": "101101111111101", "X": "101101010101101",
    "Y": "101101010010010", "Z": "111001010100111",
    "0": "111101101101111", "1": "010110010010111", "2": "110001010100111",
    "3": "110001010001110", "4": "101101111001001", "5": "111100110001110",
    "6": "011100111101111", "7": "111001010010010", "8": "111101111101111",
    "9": "111101111001110",
    "-": "000000111000000", "_": "000000000000111", ".": "000000000000010",
    "/": "001001010100100", "(": "010100100100010", ")": "010001001001010",
    ",": "000000000010100", ":": "000010000010000", "+": "000010111010000",
    " ": "000000000000000",
}
FONT = {k: [int(c) for c in v] for k, v in _FONT_SRC.items()}


class Canvas:
    """Simple RGBA canvas for contact sheets."""

    def __init__(self, w, h, bg=(40, 40, 48, 255)):
        self.w, self.h = w, h
        self.px = bytearray(bytes(bg) * (w * h))

    def blit_indexed(self, idx, w, h, x0, y0, pal):
        for y in range(h):
            yy = y0 + y
            if yy < 0 or yy >= self.h:
                continue
            for x in range(w):
                v = idx[y * w + x]
                if v == 0:
                    continue
                xx = x0 + x
                if xx < 0 or xx >= self.w:
                    continue
                o = (yy * self.w + xx) * 4
                r, g, b = pal[v]
                self.px[o] = r
                self.px[o + 1] = g
                self.px[o + 2] = b
                self.px[o + 3] = 255

    def rect(self, x0, y0, x1, y1, col):
        for y in range(max(0, y0), min(self.h, y1)):
            for x in range(max(0, x0), min(self.w, x1)):
                o = (y * self.w + x) * 4
                self.px[o:o + 4] = bytes(col)

    def text(self, x0, y0, s, col=(230, 230, 230, 255), scale=2):
        x = x0
        for ch in s.upper():
            g = FONT.get(ch)
            if g is None:
                g = FONT[" "]
            for i, bit in enumerate(g):
                if bit:
                    cx = x + (i % 3) * scale
                    cy = y0 + (i // 3) * scale
                    self.rect(cx, cy, cx + scale, cy + scale, col)
            x += 4 * scale
        return x

    def save(self, path):
        write_png_rgba(path, self.w, self.h, self.px)


def text_width(s, scale=2):
    return len(s) * 4 * scale


# --------------------------------------------------------------------------
# Palette and PL8 parsing / decoding
# --------------------------------------------------------------------------


def load_palette(path):
    d = open(path, "rb").read()
    assert len(d) == 768, "palette must be 768 bytes"
    pal = []
    for i in range(256):
        r, g, b = d[i * 3], d[i * 3 + 1], d[i * 3 + 2]
        pal.append((r * 255 // 63, g * 255 // 63, b * 255 // 63))
    return pal


class Sprite:
    __slots__ = ("index", "w", "h", "start", "dx", "dy", "blit", "ylen", "data")


class PL8:
    def __init__(self, path):
        d = open(path, "rb").read()
        self.path = path
        self.name = os.path.splitext(os.path.basename(path))[0].upper()
        assert d[0] == 2, "bad PL8 version"
        self.zoom = d[1]
        n = struct.unpack_from("<H", d, 2)[0]
        self.sprites = []
        for i in range(n):
            o = 8 + 16 * i
            s = Sprite()
            s.index = i
            s.w, s.h = struct.unpack_from("<HH", d, o)
            s.start = d[o + 4] | (d[o + 5] << 8) | (d[o + 6] << 16)
            s.dx, s.dy = struct.unpack_from("<HH", d, o + 8)
            s.blit = d[o + 12]
            s.ylen = d[o + 13]
            self.sprites.append(s)
        self.raw = d
        for s in self.sprites:
            s.data = d[s.start:s.start + self.byte_size(s)]
            if len(s.data) < self.byte_size(s):
                raise ValueError("sprite %s/%d truncated" % (self.name, s.index))

    @staticmethod
    def byte_size(s):
        if s.blit == 0:
            return s.w * s.h
        dia = (s.h // 2) * (s.w + 2)
        if s.blit == 1:
            return dia
        if s.blit == 2:
            return dia + s.ylen * s.w
        return dia + s.ylen * (s.w // 2 + 1)  # 3/4: half roofs, 30 bytes/row at zoom 0

    def decode(self, i):
        """Return (pixels, w, h, ylen): canvas incl. roof rows above the diamond."""
        s = self.sprites[i]
        return decode_iso_tile(s.data, s.w, s.h, s.blit, s.ylen if s.blit >= 2 else 0)


def decode_iso_tile(pixels, width, height, blitter, extra_rows):
    """Port of pl8_compose.decode_iso_tile (git 2d70204).  Returns (bytes, w, h)."""
    if blitter == 0:
        return bytes(pixels), width, height, 0
    half_w = width // 2
    half_h = height // 2
    canvas_h = extra_rows + height
    out = bytearray(canvas_h * width)
    src = 0
    for row in range(half_h):
        rw = 4 * row + 2
        cs = (half_w - 1) - 2 * row
        dst = (extra_rows + row) * width + cs
        out[dst:dst + rw] = pixels[src:src + rw]
        src += rw
    for row in range(half_h, height):
        rw = 4 * (height - 1 - row) + 2
        cs = 2 * (row - half_h)
        dst = (extra_rows + row) * width + cs
        out[dst:dst + rw] = pixels[src:src + rw]
        src += rw
    if blitter >= 2 and extra_rows > 0:
        roof = pixels[src:]
        rs = 0
        left = half_w - 1 if blitter == 4 else 0
        right = half_w + 1 if blitter == 3 else width
        for y_ in range(extra_rows, 0, -1):
            for x in range(left, right):
                if rs >= len(roof):
                    break
                if x <= half_w:
                    y = y_ + (half_h - 1) - (x // 2)
                else:
                    y = y_ + (x // 2) - (half_h - 1)
                v = roof[rs]
                rs += 1
                if 0 <= y < canvas_h and v != 0:
                    out[y * width + x] = v
    return bytes(out), width, canvas_h, extra_rows


def decode_layers(pl8, i):
    """Return (w, total_h, ylen, base, roof): `base` is the diamond only, `roof`
    holds only the roof/hat pixels (0 elsewhere); both are w*total_h bytes."""
    s = pl8.sprites[i]
    if s.blit == 0:
        return s.w, s.h, 0, bytes(s.data), bytes(s.w * s.h)
    ylen = s.ylen if s.blit >= 2 else 0
    # diamond only
    base, w, th, _ = decode_iso_tile(s.data, s.w, s.h, 1, 0)
    # decode_iso_tile with blit 1 gives h rows; pad on top with ylen empty rows
    base = bytes(w * ylen) + base[:w * s.h]
    full, w, th, _ = decode_iso_tile(s.data, s.w, s.h, s.blit, ylen)
    roof = bytearray(len(full))
    for k in range(len(full)):
        if full[k] != base[k]:
            roof[k] = full[k]
    return w, th, ylen, base, bytes(roof)


# --------------------------------------------------------------------------
# Game tables (verified against the C source; see comments)
# --------------------------------------------------------------------------

# src/data.c:57-61 diamond_ofsets_Nx[i], i = row*N + col (src/map.c put_x*_area loops
# y outer / x inner and use extra_edge = color + diamond_ofsets_Nx[i]).
OFS = {
    1: [0],
    2: [0, 2, 1, 3],
    3: [0, 2, 5, 1, 4, 7, 3, 6, 8],
    4: [0, 2, 5, 9, 1, 4, 8, 12, 3, 7, 11, 14, 6, 10, 13, 15],
}

# Cell (col,row) -> top-left of its diamond at each zoom (src/refresh.c:455-476,
# pm_diamond_width/half_height = 60/15, 28/7, 12/3 => half-width 30/14/6).
ZOOM_HALF = {0: (30, 15), 1: (14, 7), 2: (6, 3)}
ZOOM_NAMES = {0: "zoom0", 1: "zoom1", 2: "zoom2"}


def file_names(z):
    n = str(z + 1)
    return {
        "H": "HOUSES" + n, "A": "BUILD%sA" % n, "B": "BUILD%sB" % n,
        "C": "BUILD%sC" % n, "D": "BUILD%sD" % n, "F": "BUILD%sF" % n,
        "X": ("CITYFIXT" if z == 0 else "CITYFIX" + n), "T": "CITYTOP" + n,
    }


# src/rot_data.c, column 0 (map_direction 0) of rotated_bank0..4.  Identity for all
# ids that matter except the following.
ROT0_BANK0 = {  # reservoirs: logical id (resevoir_data choice + water 0..3) -> HOUSES sprite
    110: 90, 111: 91, 112: 92, 113: 93, 114: 90, 115: 91, 116: 92, 117: 93, 118: 98, 119: 99,
    120: 100, 121: 101, 122: 94, 123: 95, 124: 96, 125: 97, 126: 90, 127: 91, 128: 92, 129: 93,
    130: 98, 131: 99, 132: 100, 133: 101, 134: 102, 135: 103, 136: 104, 137: 105, 138: 94,
    139: 95, 140: 96, 141: 97, 142: 90, 143: 91, 144: 92, 145: 93, 146: 94, 147: 95, 148: 96,
    149: 97, 150: 98, 151: 99, 152: 100, 153: 101, 154: 102, 155: 103, 156: 104, 157: 105,
    158: 102, 159: 103, 160: 104, 161: 105, 162: 94, 163: 95, 164: 96, 165: 97, 166: 98,
    167: 99, 168: 100, 169: 101, 170: 102, 171: 103, 172: 104, 173: 105}
ROT0_BANK2 = {  # gateways 140-147 and towers 148-163 -> BUILD?B sprites
    140: 20, 141: 22, 142: 20, 143: 23, 144: 21, 145: 22, 146: 21, 147: 23, 148: 24, 149: 24,
    150: 26, 151: 25, 152: 24, 153: 26, 154: 27, 155: 25, 156: 24, 157: 25, 158: 26, 159: 27,
    160: 27, 161: 25, 162: 26, 163: 27}


def rot0(bank, gfx):
    if bank == "H":
        return ROT0_BANK0.get(gfx, gfx)
    if bank == "B":
        return ROT0_BANK2.get(gfx, gfx)
    if bank in ("D", "F"):
        return (gfx + 50) % 100  # rotated_bank4 column 0
    return gfx  # banks A, C, fixt (rotated_map) are identity at direction 0


# --------------------------------------------------------------------------
# Building catalogue
# --------------------------------------------------------------------------

HOUSE_NAMES = [
    "One Hut", "Two Huts", "Three Huts", "Communal Huts", "Large Communal Hut",
    "Primitive House", "Simple House", "Small House", "Average House", "Improved House",
    "Large House", "Grand House", "Primitive Insula", "Simple Insula", "Small Insula",
    "Average Insula", "Improved Insula", "Large Insula", "Grand Insula", "Imperial Insula",
    "Simple Domus", "Small Domus", "Average Domus", "Improved Domus", "Large Domus",
    "Grand Domus", "Simple Villa", "Small Villa", "Improved Villa", "Grand Villa",
    "Small Palace", "Large Palace"]
# src/data.c:282 house_gfxdat: (gfx, size) per tier, 4 bytes each
HOUSE_GFX = [(i, 1) for i in range(26)] + [(26, 2), (30, 2), (34, 2), (38, 2), (42, 3), (51, 3)]


def slug(s):
    out = []
    for ch in s.lower():
        out.append(ch if ch.isalnum() else "_")
    r = "".join(out)
    while "__" in r:
        r = r.replace("__", "_")
    return r.strip("_")


class State:
    def __init__(self, name, tiles, overlays=(), note="", kinds=""):
        self.name = name
        self.tiles = tiles        # list of (col, row, bank, logical_gfx)
        self.overlays = list(overlays)  # (bank, sprite, tile_col, tile_row, dx, dy)
        self.note = note
        self.kinds = kinds


class Building:
    def __init__(self, name, footprint, desc):
        self.name = name
        self.footprint = footprint   # (cols, rows)
        self.desc = desc
        self.states = []


def block(n, bank, gfx, c0=0, r0=0):
    """n x n block starting at cell (c0,r0) using put_xN_area numbering."""
    t = []
    for r in range(n):
        for c in range(n):
            t.append((c0 + c, r0 + r, bank, gfx + OFS[n][r * n + c]))
    return t


def build_catalogue(z):
    B = []

    # 01 houses ---------------------------------------------------------
    b = Building("house", (3, 3), "base_kind 0x82+tier; house_gfxdat (data.c:282); evolver.c change_house")
    for t, (g, n) in enumerate(HOUSE_GFX):
        b.states.append(State("%02d_%s" % (t, slug(HOUSE_NAMES[t])), block(n, "H", g),
                              kinds="0x%02x gfx %d size %dx%d" % (0x82 + t, g, n, n)))
    B.append(b)

    # temples ------------------------------------------------------------
    b = Building("shrine_small_temple", (1, 1), "base_kind 0xa2+tier, 1x1, HOUSES gfx 0x3c+tier (evolver.c:1670 / action.c:1362)")
    for t in range(4):
        b.states.append(State("tier%d" % t, block(1, "H", 0x3C + t), kinds="0x%02x gfx %d" % (0xA2 + t, 0x3C + t)))
    B.append(b)
    b = Building("temple_medium_temple", (2, 2), "base_kind 0xa6+tier, 2x2, HOUSES gfx 0x40+4*tier")
    for t in range(4):
        b.states.append(State("tier%d" % t, block(2, "H", 0x40 + 4 * t), kinds="0x%02x gfx %d" % (0xA6 + t, 0x40 + 4 * t)))
    B.append(b)
    b = Building("basilica_large_temple", (3, 3), "base_kind 0xaa+tier, 3x3, BUILD?C gfx 9*tier, edge_bits 0xc")
    for t in range(4):
        b.states.append(State("tier%d" % t, block(3, "C", 9 * t), kinds="0x%02x gfx %d" % (0xAA + t, 9 * t)))
    B.append(b)

    # forums -------------------------------------------------------------
    for nm, n, k0, g0, gs in (("forum_aventine_small", 2, 0xAE, 0, 4),
                              ("forum_janiculan_medium", 3, 0xB2, 16, 9),
                              ("forum_palatine_large", 4, 0xB6, 52, 16)):
        b = Building(nm, (n, n), "base_kind 0x%02x+tier, %dx%d, BUILD?A gfx %d+%d*tier (forum_gfxdat data.c:284)" % (k0, n, n, g0, gs))
        for t in range(4):
            b.states.append(State("tier%d" % t, block(n, "A", g0 + gs * t), kinds="0x%02x gfx %d" % (k0 + t, g0 + gs * t)))
        B.append(b)

    # prefecture / barracks ---------------------------------------------
    b = Building("praefecture", (1, 1), "base_kind 0xe3, HOUSES gfx 0x50 (action.c:1313); smoke/flag overlay CITYTOP 33-40 (pm_map1.c:1298)")
    b.states.append(State("base", block(1, "H", 0x50), kinds="0xe3 gfx 80"))
    off = {0: (28, -30), 1: (14, -15), 2: (3, -6)}[z]
    for f in range(8):
        b.states.append(State("flag_frame%d" % f, block(1, "H", 0x50), overlays=[("T", 33 + f, 0, 0, off[0], off[1])],
                              note="animation frame %d (sprite 0x21+frame)" % f, kinds="0xe3 gfx 80 + CITYTOP %d" % (33 + f)))
    B.append(b)
    b = Building("barracks", (3, 3), "base_kind 0xe4, 3x3, HOUSES gfx 0x51 (action.c:1319)")
    b.states.append(State("base", block(3, "H", 0x51), kinds="0xe4 gfx 81"))
    B.append(b)

    # wells / fountains / baths -----------------------------------------
    b = Building("well", (1, 1), "base_kind 0xd7+tier, BUILD?B gfx 0x10+tier (action.c:1469, evolver.c:1687)")
    for t, nm in enumerate(("simple", "maintained", "large", "grand")):
        b.states.append(State("tier%d_%s_well" % (t, nm), block(1, "B", 0x10 + t), kinds="0x%02x gfx %d" % (0xD7 + t, 0x10 + t)))
    B.append(b)
    b = Building("fountain", (1, 1), "base_kind 0xdb+tier; gfx fountain_gfxdat[tier] (12,14,95,97) +1 when watered (evolver.c:428)")
    for t, nm in enumerate(("simple", "maintained", "large", "grand")):
        g = (12, 14, 95, 97)[t]
        b.states.append(State("tier%d_%s_dry" % (t, nm), block(1, "B", g), kinds="0x%02x gfx %d" % (0xDB + t, g)))
        b.states.append(State("tier%d_%s_water" % (t, nm), block(1, "B", g + 1), kinds="0x%02x gfx %d" % (0xDB + t, g + 1)))
    B.append(b)
    b = Building("baths", (2, 2), "base_kind 0xdf+tier, 2x2; gfx 0x20+4*tier with water, 0x63+4*tier without (evolver.c:454, action.c:1291)")
    for t in range(4):
        b.states.append(State("tier%d_water" % t, block(2, "B", 0x20 + 4 * t), kinds="0x%02x gfx %d" % (0xDF + t, 0x20 + 4 * t)))
        b.states.append(State("tier%d_dry" % t, block(2, "B", 0x63 + 4 * t), kinds="0x%02x gfx %d" % (0xDF + t, 0x63 + 4 * t)))
    B.append(b)

    # market / schools / library / hospital -----------------------------
    b = Building("market", (2, 2), "base_kind 0xfc+state, 2x2, BUILD?B gfx 0x30+4*state (evolver.c market_image :1251)")
    for t in range(4):
        b.states.append(State("state%d" % t, block(2, "B", 0x30 + 4 * t), kinds="0x%02x gfx %d" % (0xFC + t, 0x30 + 4 * t)))
    B.append(b)
    b = Building("grammaticus_school", (2, 2), "base_kind 0xf3, BUILD?B gfx 0x40 (action.c:1347)")
    b.states.append(State("base", block(2, "B", 0x40), kinds="0xf3 gfx 64"))
    B.append(b)
    b = Building("rhetor_academy", (3, 3), "base_kind 0xf4, BUILD?B gfx 0x44")
    b.states.append(State("base", block(3, "B", 0x44), kinds="0xf4 gfx 68"))
    B.append(b)
    b = Building("library", (3, 3), "base_kind 0xf5, BUILD?B gfx 0x4d")
    b.states.append(State("base", block(3, "B", 0x4D), kinds="0xf5 gfx 77"))
    B.append(b)
    b = Building("hospital", (3, 3), "base_kind 0xfb, BUILD?B gfx 0x56 (action.c:1311)")
    b.states.append(State("base", block(3, "B", 0x56), kinds="0xfb gfx 86"))
    B.append(b)

    # entertainment ------------------------------------------------------
    b = Building("theater", (2, 2), "base_kind 0xe5, BUILD?C gfx 0x24")
    b.states.append(State("base", block(2, "C", 0x24), kinds="0xe5 gfx 36"))
    B.append(b)
    b = Building("odeum", (2, 2), "base_kind 0xe6, BUILD?C gfx 0x28")
    b.states.append(State("base", block(2, "C", 0x28), kinds="0xe6 gfx 40"))
    B.append(b)
    b = Building("arena", (3, 3), "base_kind 0xe7, BUILD?C gfx 0x2c (CITYTOP arena top sprite 0x3b is outside the 59-sprite CITYTOP file)")
    b.states.append(State("base", block(3, "C", 0x2C), kinds="0xe7 gfx 44"))
    B.append(b)
    b = Building("coliseum", (3, 3), "base_kind 0xe8, BUILD?C gfx 0x35 (CITYTOP colosseum top sprite 0x3c is outside the 59-sprite CITYTOP file)")
    b.states.append(State("base", block(3, "C", 0x35), kinds="0xe8 gfx 53"))
    B.append(b)

    # circus ---------------------------------------------------------------
    # action.c:1368-1406.  Map direction 0 placement: halves at (x,y) gfx 0 and (x,y+3) gfx 9;
    # map dir 2 placement: gfx 0x32 at (x-3,y) and 0x3b at (x,y).  Sprite = rotated_bank4[...][col 0].
    b = Building("circus", (3, 6), "base_kind 0xe9/0xea (N-S) or 0xeb/0xec (E-W), two 3x3 halves, BUILD?D (even year) / BUILD?F (odd year), edge_bits 0x14")
    for bank, yr in (("D", "even_year_D"), ("F", "odd_year_F")):
        b.states.append(State("NS_%s" % yr, block(3, bank, 0, 0, 0) + block(3, bank, 9, 0, 3),
                              kinds="0xe9+0xea gfx 0 / 9", note="halves stacked along rows"))
        b.states.append(State("EW_%s" % yr, block(3, bank, 0x32, 0, 0) + block(3, bank, 0x3B, 3, 0),
                              kinds="0xeb+0xec gfx 0x32 / 0x3b", note="halves side by side along cols"))
    B.append(b)
    b = Building("circus_maximus", (4, 8), "base_kind 0xed/0xee (N-S) or 0xef/0xf0 (E-W), two 4x4 halves, BUILD?D/F")
    for bank, yr in (("D", "even_year_D"), ("F", "odd_year_F")):
        b.states.append(State("NS_%s" % yr, block(4, bank, 0x12, 0, 0) + block(4, bank, 0x22, 0, 4),
                              kinds="0xed+0xee gfx 0x12 / 0x22"))
        b.states.append(State("EW_%s" % yr, block(4, bank, 0x44, 0, 0) + block(4, bank, 0x54, 4, 0),
                              kinds="0xef+0xf0 gfx 0x44 / 0x54"))
    B.append(b)

    # business -------------------------------------------------------------
    b = Building("business_industry", (3, 3), "base_kind 0xfa, BUILD?C gfx 0x3e (action.c:1321); cargo icon overlays CITYTOP 9-24 not composited")
    b.states.append(State("base", block(3, "C", 0x3E), kinds="0xfa gfx 62"))
    B.append(b)

    # water infrastructure ------------------------------------------------
    b = Building("reservoir", (1, 1), "base_kind 0xbe, HOUSES logical gfx resevoir_data (data.c:263)+water 0-3, rotated_bank0[0] -> sprites 90-105")
    seen = {}
    names = {90: "no_stub", 94: "stub_c", 98: "stub_b", 102: "stub_bc"}
    # choice patterns (neighbour bits a,b,c,d): visible stubs depend only on b,c at direction 0
    for k in range(16):
        for w in range(4):
            spr = ROT0_BANK0[110 + 4 * k + w]
            seen.setdefault(spr, (k, w))
    for spr in sorted(seen):
        k, w = seen[spr]
        grp = spr - (spr - 90) % 4
        b.states.append(State("%s_water%d" % (names[grp], w), [(0, 0, "H", 110 + 4 * k + w)],
                              kinds="logical gfx %d (resevoir_data[%d] + water %d) -> sprite %d" % (110 + 4 * k + w, k, w, spr)))
    B.append(b)

    b = Building("aqueduct", (1, 1), "base_kind 0xcb-0xd4, CITYFIXT sprite aquaduct_gfxdat (data.c:299) + water (0 dry, 1 partial, 2 full) (map.c:1536); kinds 0xcb..0xd4 -> bases 121,121,118,118,121,118,124,127,130,133")
    for base, label in ((118, "base118"), (121, "base121"), (124, "base124"), (127, "base127"), (130, "base130"), (133, "base133")):
        for w, wn in enumerate(("dry", "water1", "water2")):
            b.states.append(State("%s_%s" % (label, wn), [(0, 0, "X", base + w)],
                                  kinds="CITYFIXT %d (aquaduct_gfxdat base %d + %d)" % (base + w, base, w)))
    B.append(b)
    b = Building("aqueduct_and_road", (1, 1), "base_kind 0xd5/0xd6, CITYFIXT 115/112 (+water) with CITYTOP arch overlay 53-58 (pm_map1.c:1383)")
    for base, idx0 in ((112, 0), (115, 3)):
        for w, wn in enumerate(("dry", "water1", "water2")):
            idx = idx0 + w
            offx = (16 if idx <= 2 else 0) if z == 0 else (8 if idx <= 2 else 0)
            ov = [] if z == 2 else [("T", 53 + idx, 0, 0, offx, 0)]
            b.states.append(State("base%d_%s" % (base, wn), [(0, 0, "X", base + w)], overlays=ov,
                                  kinds="CITYFIXT %d + CITYTOP %d" % (base + w, 53 + idx)))
    B.append(b)
    b = Building("aqueduct_and_wall", (1, 1), "base_kind 0xbc/0xbd, BUILD?B sprites 3 and 7 (map.c:1166)")
    b.states.append(State("kind_0xbc", [(0, 0, "B", 3)], kinds="0xbc sprite 3"))
    b.states.append(State("kind_0xbd", [(0, 0, "B", 7)], kinds="0xbd sprite 7"))
    B.append(b)

    # walls, towers, gateways ---------------------------------------------
    b = Building("wall", (1, 1), "base_kind 0xc1-0xca, BUILD?B sprite wall_gfxdat (data.c:288)")
    for k, sp in enumerate((0, 4, 8, 9, 10, 11, 1, 2, 5, 6)):
        b.states.append(State("kind_0x%02x_sprite%d" % (0xC1 + k, sp), [(0, 0, "B", sp)], kinds="0x%02x sprite %d" % (0xC1 + k, sp)))
    B.append(b)
    b = Building("tower", (1, 1), "base_kind 0xbf, BUILD?B logical gfx tower_data 148-163 -> sprites 24-27 at direction 0")
    for sp in (24, 25, 26, 27):
        lg = [k for k, v in ROT0_BANK2.items() if v == sp and k >= 148][0]
        b.states.append(State("sprite%d" % sp, [(0, 0, "B", lg)], kinds="logical %d -> sprite %d" % (lg, sp)))
    B.append(b)
    b = Building("gateway", (1, 1), "base_kind 0xc0, BUILD?B logical gfx gateway_data 140-147 -> sprites 20-23; CITYTOP 49-52 repeats the same roof")
    for sp in (20, 21, 22, 23):
        lg = [k for k, v in ROT0_BANK2.items() if v == sp and k < 148][0]
        b.states.append(State("sprite%d" % sp, [(0, 0, "B", lg)], kinds="logical %d -> sprite %d" % (lg, sp)))
    B.append(b)

    # plaza / garden -------------------------------------------------------
    b = Building("plaza", (1, 1), "base_kind 0x7c-0x7e, BUILD?A gfx 0x74-0x76 by land value (evolver.c:2009)")
    for t in range(3):
        b.states.append(State("tier%d" % t, [(0, 0, "A", 0x74 + t)], kinds="0x%02x gfx %d" % (0x7C + t, 0x74 + t)))
    B.append(b)
    b = Building("garden", (1, 1), "base_kind 0x78-0x7b, BUILD?A gfx 0x77+variant (map.c:2110)")
    for t in range(4):
        b.states.append(State("variant%d" % t, [(0, 0, "A", 0x77 + t)], kinds="0x%02x gfx %d" % (0x78 + t, 0x77 + t)))
    B.append(b)
    return B


# --------------------------------------------------------------------------
# Composition
# --------------------------------------------------------------------------


def compose(state, banks, z, pal_ignored=None):
    hw, hh = ZOOM_HALF[z]
    items = []
    for c, r, bank, g in state.tiles:
        spr = rot0(bank, g)
        pl = banks[bank]
        w, th, ylen, base, roof = decode_layers(pl, spr)
        x = (c - r) * hw
        y = (c + r) * hh - ylen
        items.append((c + r, c - r, x, y, w, th, base, roof, spr, bank))
    ovs = []
    for bank, spr, c, r, dx, dy in state.overlays:
        pl = banks[bank]
        w, th, ylen, base, roof = decode_layers(pl, spr)
        px = (c - r) * hw + dx
        py = (c + r) * hh + dy - 0  # overlay sprites are flat rectangles
        full = bytes(a if a else b for a, b in zip(roof, base)) if ylen else base
        ovs.append((px, py, w, th, full))
    xs0 = [i[2] for i in items] + [o[0] for o in ovs]
    ys0 = [i[3] for i in items] + [o[1] for o in ovs]
    xs1 = [i[2] + i[4] for i in items] + [o[0] + o[2] for o in ovs]
    ys1 = [i[3] + i[5] for i in items] + [o[1] + o[3] for o in ovs]
    minx, miny, maxx, maxy = min(xs0), min(ys0), max(xs1), max(ys1)
    W, H = maxx - minx, maxy - miny
    cv = bytearray(W * H)

    def put(buf, x0, y0, w, h):
        for yy in range(h):
            row = (y0 + yy - miny) * W + (x0 - minx)
            src = yy * w
            for xx in range(w):
                v = buf[src + xx]
                if v:
                    cv[row + xx] = v

    for it in items:  # pass 1: all diamonds
        put(it[6], it[2], it[3], it[4], it[5])
    for it in sorted(items, key=lambda t: (t[0], t[1])):  # pass 2: roofs back to front
        put(it[7], it[2], it[3], it[4], it[5])
    for o in ovs:  # pass 3: top overlays
        put(o[4], o[0], o[1], o[2], o[3])
    # crop to content
    rows = [y for y in range(H) if any(cv[y * W:(y + 1) * W])]
    cols = [x for x in range(W) if any(cv[y * W + x] for y in range(H))]
    if not rows:
        return bytes(1), 1, 1, [it[8] for it in items]
    y0, y1, x0, x1 = rows[0], rows[-1] + 1, cols[0], cols[-1] + 1
    out = bytearray()
    for y in range(y0, y1):
        out += cv[y * W + x0:y * W + x1]
    return bytes(out), x1 - x0, y1 - y0, [it[8] for it in items]


def crop(idx, w, h):
    rows = [y for y in range(h) if any(idx[y * w:(y + 1) * w])]
    cols = [x for x in range(w) if any(idx[y * w + x] for y in range(h))]
    if not rows:
        return bytes(1), 1, 1
    y0, y1, x0, x1 = rows[0], rows[-1] + 1, cols[0], cols[-1] + 1
    out = bytearray()
    for y in range(y0, y1):
        out += idx[y * w + x0:y * w + x1]
    return bytes(out), x1 - x0, y1 - y0


# --------------------------------------------------------------------------
# Main export
# --------------------------------------------------------------------------

OVERLAY_NAMES = {}
for _i in range(8):
    OVERLAY_NAMES[_i] = "fire_frame%d" % _i
OVERLAY_NAMES[8] = "riot_icon"
for _i in range(9, 25):
    OVERLAY_NAMES[_i] = "business_icon_%d" % (_i - 9)
for _i in range(25, 33):
    OVERLAY_NAMES[_i] = "business_goods_pile_%d" % (_i - 25)
for _i in range(33, 41):
    OVERLAY_NAMES[_i] = "praefecture_flag_%d" % (_i - 33)
for _i in range(41, 49):
    OVERLAY_NAMES[_i] = "blue_flag_%d" % (_i - 41)
for _i in range(49, 53):
    OVERLAY_NAMES[_i] = "gateway_roof_top_%d" % (_i - 49)
for _i in range(53, 59):
    OVERLAY_NAMES[_i] = "aqueduct_road_arch_%d" % (_i - 53)


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    game, out = argv[1], argv[2]
    zooms = [0, 1, 2]
    if "--zooms" in argv:
        zooms = [int(x) for x in argv[argv.index("--zooms") + 1].split(",")]
    pal = load_palette(os.path.join(game, "CITYFIXT.256"))
    rows = []
    for z in zooms:
        fn = file_names(z)
        banks = {}
        for k, name in fn.items():
            banks[k] = PL8(os.path.join(game, name + ".PL8"))
        # --- raw sprites ------------------------------------------------
        nraw = 0
        for k, pl in banks.items():
            for i in range(len(pl.sprites)):
                w, th, ylen, base, roof = decode_layers(pl, i)
                full = bytes(a if a else b for a, b in zip(roof, base))
                write_png_indexed(os.path.join(out, "raw", pl.name, "%03d.png" % i), w, th, full, pal)
                nraw += 1
        print("zoom %d: %d raw sprites" % (z, nraw))
        # --- buildings ----------------------------------------------------
        cat = build_catalogue(z)
        zdir = os.path.join(out, ZOOM_NAMES[z])
        sheet_items = []  # (title, [(label, idx, w, h)])
        total = 0
        for bi, b in enumerate(cat, 1):
            folder = "%02d_%s" % (bi, b.name)
            items = []
            for st in b.states:
                idx, w, h, sprites = compose(st, banks, z)
                rel = "%s/%s/%s.png" % (ZOOM_NAMES[z], folder, st.name)
                write_png_indexed(os.path.join(out, rel.replace("/", os.sep)), w, h, idx, pal)
                files = sorted({fn[t[2]] + ".PL8" for t in st.tiles} | {fn[o[0]] + ".PL8" for o in st.overlays})
                rows.append([ZOOM_NAMES[z], "%02d" % bi, b.name, st.name, "%dx%d" % b.footprint,
                             len(st.tiles), ";".join(files), ";".join(str(s) for s in sprites),
                             st.kinds, st.note, rel, "%dx%d" % (w, h)])
                items.append((st.name, idx, w, h))
                total += 1
            sheet_items.append(("%02d %s" % (bi, b.name), items))
        # overlays folder (raw CITYTOP sprites, named)
        ov = banks["T"]
        bi = len(cat) + 1
        items = []
        for i in range(len(ov.sprites)):
            w, th, ylen, base, roof = decode_layers(ov, i)
            full = bytes(a if a else b for a, b in zip(roof, base))
            nm = "%02d_%s" % (i, OVERLAY_NAMES.get(i, "sprite"))
            rel = "%s/%02d_overlays_citytop/%s.png" % (ZOOM_NAMES[z], bi, nm)
            write_png_indexed(os.path.join(out, rel.replace("/", os.sep)), w, th, full, pal)
            rows.append([ZOOM_NAMES[z], "%02d" % bi, "overlays_citytop", nm, "overlay", 1, ov.name + ".PL8", str(i),
                         "tops_data sprite %d" % i, "", rel, "%dx%d" % (w, th)])
            items.append((nm, full, w, th))
            total += 1
        sheet_items.append(("%02d overlays citytop" % bi, items))
        print("zoom %d: %d composed images" % (z, total))
        make_sheet(os.path.join(out, "contact_sheet_%s.png" % ZOOM_NAMES[z]), sheet_items, pal, z)
    hdr = ["zoom", "building_no", "building", "state", "footprint_cells", "tiles", "source_files",
           "sprite_indices_row_major", "kinds_and_gfx", "note", "png", "png_size"]
    with open(os.path.join(out, "index.csv"), "w", newline="", encoding="utf-8") as f:
        wr = csv.writer(f)
        wr.writerow(hdr)
        wr.writerows(rows)
    write_html(os.path.join(out, "index.html"), hdr, rows)
    print("done: %d index rows" % len(rows))
    return 0


def make_sheet(path, groups, pal, z):
    maxw = 2000
    pad = 8
    scale = 1
    # layout pass
    placements = []
    y = pad
    for title, items in groups:
        y += 14
        x = pad
        rowh = 0
        placements.append(("T", pad, y - 12, title))
        for lab, idx, w, h in items:
            lw = max(w, text_width(lab[:14], 1) + 2)
            if x + lw > maxw:
                x = pad
                y += rowh + 14
                rowh = 0
            placements.append(("I", x, y + 8, lab, idx, w, h, lw))
            x += lw + pad
            rowh = max(rowh, h + 8)
        y += rowh + 14
    H = y + pad
    cv = Canvas(maxw, H)
    for p in placements:
        if p[0] == "T":
            cv.text(p[1], p[2], p[3], col=(255, 220, 120, 255), scale=2)
        else:
            _, x, yy, lab, idx, w, h, lw = p
            cv.text(x, yy - 7, lab[:14], col=(160, 190, 230, 255), scale=1)
            cv.blit_indexed(idx, w, h, x + (lw - w) // 2, yy, pal)
    cv.save(path)


def write_html(path, hdr, rows):
    parts = ["<!doctype html><meta charset=utf-8><title>Caesar II building export</title>",
             "<style>body{background:#303038;color:#ddd;font:13px sans-serif}td,th{padding:2px 6px;border:1px solid #555;vertical-align:top}",
             "img{background:#556}</style><table><tr><th>image</th>"]
    for h in hdr:
        if h != "png":
            parts.append("<th>%s</th>" % h)
    parts.append("</tr>")
    for r in rows:
        parts.append("<tr><td><img src=\"%s\"></td>" % r[10])
        for i, v in enumerate(r):
            if i != 10:
                parts.append("<td>%s</td>" % str(v).replace("&", "&amp;").replace("<", "&lt;"))
        parts.append("</tr>")
    parts.append("</table>")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(parts))


if __name__ == "__main__":
    sys.exit(main(sys.argv))
