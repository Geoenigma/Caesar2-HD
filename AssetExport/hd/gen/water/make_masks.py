#!/usr/bin/env python
"""Write hd\\<SHEET>\\NNN_w.png: where an HD picture shows water (grey, white = water), for tools\\hd\\water.c.

    python AssetExport\\hd\\gen\\water\\make_masks.py            (needs numpy and Pillow)

Water is told by its blue in the pictures below: those the original animates by turning its palette
(indices 0x40-0x47), and the pools that only the HD pictures show well enough to move.
"""
import os
from collections import deque
import numpy as np
from PIL import Image

HD = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WATER = {
    "CITYFIXT": list(range(46, 98)) + [113, 114, 116, 117, 119, 120, 122, 123, 125, 126, 128, 129, 131, 132, 134, 135],  # rivers, bridges, aqueducts
    "CITYTOP1": [54, 55, 57, 58],                                                   # aqueduct pieces drawn over people
    "HOUSES1": [26, 28, 36, 37, 39, 41] + [91, 92, 93, 95, 96, 97, 99, 100, 101, 103, 104, 105],    # garden pools; reservoirs
    "BUILD1A": [47, 50, 119],                                                       # forum pool, garden pond
    "BUILD1B": [3, 7, 13, 15, 16, 17, 18, 19] + list(range(32, 43)) + [44, 45, 46, 96, 98],      # aqueduct over a wall, fountains, wells, baths
    "BUILD1C": [25, 34],                                                            # the statue's pool
}


def shifted(a, f):
    p = np.pad(a, 1, constant_values=f)
    return [p[1:-1, 1:-1], p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]]


def dilate(a, n=1):
    for _ in range(n):
        a = np.logical_or.reduce(shifted(a, False))
    return a


def erode(a, n=1):
    for _ in range(n):
        a = np.logical_and.reduce(shifted(a, True))
    return a


def label(a):
    lab, sizes, (h, w) = np.zeros(a.shape, int), [0], a.shape
    for y, x in zip(*np.nonzero(a)):
        if lab[y, x]:
            continue
        lab[y, x], q, c = len(sizes), deque([(y, x)]), 0
        while q:
            j, i = q.popleft()
            c += 1
            for u, v in ((j + 1, i), (j - 1, i), (j, i + 1), (j, i - 1)):
                if 0 <= u < h and 0 <= v < w and a[u, v] and not lab[u, v]:
                    lab[u, v] = len(sizes)
                    q.append((u, v))
        sizes.append(c)
    return lab, np.array(sizes)


def gauss(a, s):
    r = int(3 * s) + 1
    k = np.exp(-np.arange(-r, r + 1) ** 2 / (2 * s * s))
    k /= k.sum()
    for ax in (0, 1):
        p = np.pad(a, [(r, r) if t == ax else (0, 0) for t in range(a.ndim)])
        a = sum(k[j] * np.take(p, range(j, j + a.shape[ax]), axis=ax) for j in range(2 * r + 1))
    return a


def mask(sheet, i):
    a = np.asarray(Image.open(os.path.join(HD, sheet, "%03d.png" % i)).convert("RGBA")).astype(float)
    r, g, b, al = (a[..., k] for k in range(4))
    mx, mn = a[..., :3].max(-1), a[..., :3].min(-1)
    score = np.minimum((b - r - 18) / 30, (b - g * 0.92 - 4) / 14)          # teal and grey-blue walls have g close to b
    score = np.minimum(score, ((mx - mn) / np.maximum(mx, 1) - 0.28) / 0.15)
    if (sheet == "CITYFIXT" and i >= 113) or sheet == "CITYTOP1":           # the aqueducts' grey-blue shallows
        score = np.maximum(score, np.minimum((b - r - 8) / 20, (b - g + 2) / 8))
    hard = (score > 0.35) & (al > 128)
    hard = erode(dilate(hard, 2), 2) & (al > 128)
    hard = dilate(erode(hard)) & hard
    lab, sz = label(hard)
    ok = sz >= (200 if sheet == "BUILD1A" and i == 119 else 60)             # (119: violets are not water)
    ok[0] = False
    hard = ok[lab]
    lab, sz = label(~hard)                                                  # small highlights inside the water belong to it
    ok = sz < 50
    ok[0] = False
    hard |= ok[lab] & (al > 128)
    # soft towards the bank, full up to the picture's own edge and a little beyond it, where the next tile goes on
    solid = (al > 128).astype(float)
    w = gauss(hard.astype(float), 0.8) / np.maximum(gauss(solid, 0.8), 0.02)
    w = np.where(al > 128, np.where(hard, w, 0), 0)
    far = gauss(w * solid, 1.5) / np.maximum(gauss(solid, 1.5), 0.02)
    w = np.where(al > 128, w, np.where(gauss(solid, 1.5) > 0.03, far, 0))
    return np.clip(w * 255 + 0.5, 0, 255).astype("uint8"), hard


if __name__ == "__main__":
    n = 0
    for s, ids in WATER.items():
        for i in ids:
            w, hard = mask(s, i)
            if not hard.any():
                print("no water found in", s, i)
                continue
            Image.fromarray(w, "L").save(os.path.join(HD, s, "%03d_w.png" % i), optimize=True)
            n += 1
    print(n, "masks written to", HD)
