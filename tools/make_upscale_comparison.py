"""Builds zoom0_upscale/_comparison.png: per row, original nearest 4x (left) vs upscale (right)."""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from upscale_buildings import read_png, write_png, SRC, DST

PICKS = ["01_house/17_large_insula.png", "01_house/29_grand_villa.png", "07_forum_palatine_large/tier3.png",
         "21_coliseum/base.png", "23_circus_maximus/EW_even_year_D.png", "11_fountain/tier3_grand_water.png",
         "17_hospital/base.png"]
BG = np.array([70, 90, 70, 255], np.uint8)
rows = []
for p in PICKS:
    src = read_png(os.path.join(SRC, p))
    near = src.repeat(4, 0).repeat(4, 1)
    up = read_png(os.path.join(DST, p))
    rows.append((near, up))
W = max(n.shape[1] for n, _ in rows) * 2 + 30
H = sum(n.shape[0] + 10 for n, _ in rows) + 10
sheet = np.tile(BG, (H, W, 1))
y = 10
for near, up in rows:
    h, w, _ = near.shape
    for x0, im in ((10, near), (20 + max(n.shape[1] for n, _ in rows), up)):
        reg = sheet[y:y + h, x0:x0 + w]
        m = im[..., 3:4] > 0
        sheet[y:y + h, x0:x0 + w] = np.where(m, im, reg)
    y += h + 10
write_png(os.path.join(DST, "_comparison.png"), sheet)
print(sheet.shape)

