"""kit\\sheet.jpg (pieces on an even grey, white, beige or dark background) -> kit\\items\\NN.png, transparent, and kit\\index.png (numbered).
The background is found from the sheet's border inwards (flood), so its colour inside a piece stays.
python make_kit_items.py [folder]     (default kit; kit\\b is the second sheet)"""
import os, numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
K = os.path.join(HERE, sys.argv[1] if len(sys.argv) > 1 else 'kit')

def main():
    a = np.array(Image.open(os.path.join(K, 'sheet.jpg')).convert('RGB')).astype(float)
    S = a.shape[0] / 2000.                                     # sizes below are for a 2000 px sheet
    W, H = a.shape[1], a.shape[0]
    bgc = np.median(np.concatenate([a[:8].reshape(-1, 3), a[-8:].reshape(-1, 3), a[:, :8].reshape(-1, 3), a[:, -8:].reshape(-1, 3)]), 0)
    # the grey varies a little over the sheet: a smooth estimate where it is grey
    d0 = np.sqrt(((a - bgc) ** 2).sum(2))
    near = d0 < 9
    win = int(61 * S) | 1
    lb = np.dstack([nd.uniform_filter(a[..., c] * near, win) for c in range(3)]) / np.maximum(nd.uniform_filter(near * 1., win), 1e-3)[..., None]
    lb[nd.uniform_filter(near * 1., win) < .05] = bgc
    d = np.sqrt(((a - lb) ** 2).sum(2))
    sat = a.max(2) - a.min(2)
    bgsat = bgc.max() - bgc.min(); bgm = bgc.mean()
    kind = 'dark' if bgm < 100 else 'light' if bgm >= 200 else 'grey'
    flat = (d < 7) & (np.abs(sat - bgsat) < 8)
    lab, n = nd.label(flat)
    edge = set(np.unique(np.concatenate([lab[0], lab[-1], lab[:, 0], lab[:, -1]]))) - {0}
    bg = np.isin(lab, list(edge))
    L = a.mean(2)
    hp = nd.uniform_filter(np.abs(L - nd.gaussian_filter(L, 2)), 9)
    smooth = hp < .5 * S ** -.5   # paper or soft shadow, not stone
    if kind != 'grey':                                         # enclosed gaps of the background colour are background too
        gap = flat
        if kind == 'dark':                                     # with the shadow cast into the gap
            gap = flat | ((sat < bgsat + 6) & (a.mean(2) > bgm - 25) & (a.mean(2) < bgm + 3))
        lab, n = nd.label(gap & (smooth if kind == 'light' else (hp < 1.5)))
        sizes = nd.sum(gap, lab, range(1, n + 1))
        holes = [i + 1 for i, v in enumerate(sizes) if v >= (4 if kind == 'light' else 150) * S * S]
        bg |= np.isin(lab, holes)
    if kind == 'light':                                        # drop shadows: the paper colour, only darker
        r = a / np.maximum(lb, 1); rm = r.mean(2); rs = r.std(2)
        tone = (rm > .55) & (rm < 1.01) & (rs < .035)
        shade = (tone & smooth) | bg
        shade |= nd.binary_dilation(shade, iterations=int(3 * S)) & tone   # the crisp rim of a shadow
        lab2, _ = nd.label(shade)
        bg = np.isin(lab2, np.unique(lab2[bg]))
    bg = nd.binary_opening(bg, iterations=1)
    # the ring of pale blue-grey around pieces (upscaling): peel it from the outside in, a few pixels deep
    mean = a.mean(2)
    if kind == 'grey':                                         # grey sheet: its pale blue-grey ring
        ring = ((a[..., 1] - a[..., 0] > 5) & (a[..., 2] - a[..., 0] > 5) & (d < 34) & (sat < 26)) | \
               ((sat < 16) & (a[..., 2] - a[..., 0] >= -1) & (mean > 150) & (mean < 190))  # cool or neutral, light
    elif kind == 'light':                                      # white/beige sheet: a fringe of the paper colour
        ring = ((sat < bgsat + 12) & (mean > bgm - 25)) | tone    # and what is left of the shadows
    else:                                                      # dark sheet: a dark fringe close to the background
        ring = (d < 18) & (mean < bgm + 18)
    for _ in range(int((8 if kind == 'light' else 5) * S)): bg |= nd.binary_dilation(bg) & ring
    fg = ~bg
    fg = nd.binary_opening(fg, iterations=1)
    lab, n = nd.label(nd.binary_closing(fg, iterations=int(2 * S)))
    sl = nd.find_objects(lab)
    os.makedirs(os.path.join(K, 'items'), exist_ok=True)
    for f in os.listdir(os.path.join(K, 'items')): os.remove(os.path.join(K, 'items', f))
    core = nd.binary_erosion(fg, iterations=int(2 * S))
    alpha_all = np.clip((d - 8) / 22, 0, 1) * nd.binary_erosion(fg, iterations=1)   # the rim: mostly grey
    alpha_all[core] = np.maximum(alpha_all[core], np.clip((d[core] - 2) / 8, 0, 1))
    alpha_all[nd.binary_erosion(fg, iterations=int(4 * S))] = 1
    items = []
    for i, s in enumerate(sl):
        if s is None: continue
        m = lab[s] == i + 1
        if m.sum() < 150 * S * S: continue
        items.append((s[0].start, s[1].start, s, i + 1))
    items.sort(key=lambda t: (int(t[0] // (120 * S)), t[1]))    # rows, left to right
    idx = Image.fromarray(a.astype('uint8')).convert('RGB'); dr = ImageDraw.Draw(idx)
    try: font = ImageFont.truetype('arialbd.ttf', int(26 * S))
    except OSError: font = ImageFont.load_default()
    out = []
    for k, (_, _, s, li) in enumerate(items, 1):
        y0, y1, x0, x1 = max(s[0].start - 3, 0), min(s[0].stop + 3, H), max(s[1].start - 3, 0), min(s[1].stop + 3, W)
        m = nd.binary_dilation(lab[y0:y1, x0:x1] == li, iterations=1)
        al = alpha_all[y0:y1, x0:x1] * m
        c = a[y0:y1, x0:x1]
        col = (c - (1 - al[..., None]) * lb[y0:y1, x0:x1]) / np.maximum(al[..., None], 1e-3)   # no grey fringe
        col = np.where(al[..., None] > .05, col, c)
        Image.fromarray(np.dstack([col.clip(0, 255), al * 255]).round().astype('uint8'), 'RGBA').save(os.path.join(K, 'items', f'{k:02d}.png'))
        out.append((k, x0, y0, x1 - x0, y1 - y0))
        dr.rectangle((x0, y0, x1, y1), outline=(255, 255, 0), width=2); dr.text((x0 + 2, y0 + 2), str(k), fill=(255, 0, 0), font=font)
    idx.resize((1000, 1000), Image.LANCZOS).save(os.path.join(K, 'index.png'))
    with open(os.path.join(K, 'items.txt'), 'w') as f:
        f.write('# item  x y w h  (in kit\\sheet.jpg)\n')
        for o in out: f.write('%02d %d %d %d %d\n' % o)
    print(len(out), 'items')

if __name__ == '__main__':
    main()
