"""Industry buildings from the kit: one empty building and pieces, each a transparent picture (kit\\items,
cut by make_kit_items.py from kit\\sheet.jpg), put together by a layout per type (kit\\layouts\\TT_Name.txt).

Layout lines:   <item> <u> <v> [fill] [scale] [lift]
  item    a number of kit\\items (02 = items\\02.png), or of kit\\b, kit\\c, kit\\d with that letter before it (b12, c05, d12); an m after
          it mirrors the piece, to face the other way (b26m)
  u, v    where the piece's front corner (its lowest point) stands, in map squares of the 3 x 3 from the
          back corner: u to the right edge, v to the left edge (0..3).  The building stands on the back 2 x 2
          (u, v 0..2); its porticos end at about u 0.37 (left wing) and v 0.25 (right wing), in front of that
          is its courtyard.  The L in front (u or v 2..3) is cobbled yard: the goods stand there.
  fill    0 = always there (the work place); 1, 2, 3 = shown from that output level on (the goods)
  scale   of the piece against the building (0.8)
  lift    frame pixels up: a piece standing on a table
  # starts a comment.
The building is item 01; its floor is made to fill the back 2 x 2.

Writes art\\TT_Name\\fill0..3.png and the game's tiles ..\\hd\\INDUSTRY\\TT\\F\\0NN.png (as make_industry_art.py).
Run: python make_industry_kit.py [TT ...]     (default: every type with a layout)
"""
import os, sys, re
import numpy as np
from PIL import Image, ImageFilter, ImageDraw, ImageFont
import make_industry_art as art

HERE = os.path.dirname(os.path.abspath(__file__))
K = os.path.join(HERE, 'kit')
FW, FH, X0, Y0 = 744, 700, 372, 316                     # taller than the cut art: the roof is high
art.X0, art.Y0, art.FW, art.FH = X0, Y0, FW, FH
SIZE = 2.0                                               # the building on the back 2 x 2; the L in front is yard
# the building's floor in items\01.png: left, front, right corner (the slab's lower edge)
BL, BF, BR = (12, 459), (379, 658), (742, 461)
SCALE = 0.8

def P(u, v): return np.array([X0 + (u - v) * 116., Y0 + (u + v) * 60.])

def affine(src, dst):
    """2 x 3 matrix taking the three src points to the three dst points"""
    S = np.array([[x, y, 1.] for x, y in src]); D = np.array(dst, float)
    return np.linalg.solve(S, D).T

M = affine([BL, BF, BR], [P(0, SIZE), P(SIZE, SIZE), P(SIZE, 0)])

def put(im, A):
    """premultiplied RGBA picture through the affine A (picture -> frame) into a frame (colour, alpha)"""
    a = np.array(im.convert('RGBA')).astype(float)
    pm = np.dstack([a[..., :3] * a[..., 3:] / 255, a[..., 3]]).round().astype('uint8')
    full = np.vstack([A, [0, 0, 1]]); inv = np.linalg.inv(full)
    o = Image.fromarray(pm, 'RGBA').transform((FW, FH), Image.AFFINE, tuple(inv[:2].ravel()), Image.BICUBIC)
    o = np.array(o).astype(float)
    al = o[..., 3] / 255
    col = o[..., :3] / np.maximum(al[..., None], 1e-3)
    return np.clip(col, 0, 255), np.clip(al, 0, 1)

# the sheets of pieces: "12" = kit\items\12.png, "b12" = kit\b\items\12.png; the size of a sheet's pieces
# against the first sheet's building (a table on sheet b is drawn 4 times as large)
SHEETS = {'': ('', 1.0), 'b': ('b', 0.25), 'c': ('c', 0.31), 'd': ('d', 0.37)}

_items = {}
def item(n):
    n = str(n)
    if n not in _items:
        core = n[:-1] if n.endswith('m') else n                  # m: mirrored, to face the other way
        sh = core.rstrip('0123456789'); folder, f = SHEETS[sh]
        im = Image.open(os.path.join(K, folder, 'items', f'{int(core[len(sh):]):02d}.png')).convert('RGBA')
        if core != n: im = im.transpose(Image.FLIP_LEFT_RIGHT)
        al = np.array(im)[..., 3] > 128
        ys, xs = np.nonzero(al); yb = ys.max(); xb = xs[ys >= yb - 2].mean()
        _items[n] = (im, xb, yb, xs.min(), xs.max(), f)
    return _items[n]

def footprint(n, u, v, s):
    im, xb, yb, x0, x1, f = item(n)
    k = M[0, 0] * s * f / 116
    return u - (xb - x0) * k, u, v - (x1 - xb) * k, v                    # u0, u1, v0, v1

def layout(t):
    p = os.path.join(K, 'layouts', art.name(t) + '.txt')
    if not os.path.exists(p): return None
    out = []
    for ln, line in enumerate(open(p), 1):
        f = line.split('#')[0].split()
        if not f: continue
        n, u, v = f[0], float(f[1]), float(f[2])
        fill = int(f[3]) if len(f) > 3 else 0
        s = float(f[4]) if len(f) > 4 else SCALE
        lift = float(f[5]) if len(f) > 5 else 0.
        out.append(dict(n=n, u=u, v=v, fill=fill, s=s, lift=lift, ln=ln))
    return out

def check(t, lay):
    """pieces that stand outside the 3 x 3, or on one another (not counting what stands on a table)"""
    fp = [(d, footprint(d['n'], d['u'], d['v'], d['s'])) for d in lay]
    for d, (u0, u1, v0, v1) in fp:
        if u0 < 0.02 or v0 < 0.02 or u1 > 2.98 or v1 > 2.98:
            print(f'  line {d["ln"]}: item {d["n"]} outside the 3 x 3 ({u0:.2f}..{u1:.2f}, {v0:.2f}..{v1:.2f})')
        if (u0 < 0.37 and 0.35 < v1 and v0 < 2) or (v0 < 0.25 and 0.4 < u1 and u0 < 2):
            print(f'  line {d["ln"]}: item {d["n"]} reaches into a portico (behind the pillars)')
    for i, (a, A) in enumerate(fp):
        for b, Bb in fp[i + 1:]:
            if a['lift'] or b['lift']: continue
            ou = min(A[1], Bb[1]) - max(A[0], Bb[0]); ov = min(A[3], Bb[3]) - max(A[2], Bb[2])
            if ou > 0.04 and ov > 0.04:
                print(f'  lines {a["ln"]} and {b["ln"]}: items {a["n"]} and {b["n"]} overlap ({ou:.2f} x {ov:.2f})')

def piece(d):
    im, xb, yb, x0, x1, f = item(d['n'])
    A = M.copy(); A[:, :2] *= d['s'] * f
    at = P(d['u'], d['v']) - np.array([0, d['lift']])
    A[:, 2] = at - A[:, :2] @ np.array([xb, yb])
    return put(im, A)

# cast shadows: the light from the upper left, as on the game's trees and buildings.  A piece's outline is laid
# on the ground from where it stands: SH_K = how far right per pixel of height, SH_Q = how flat.
SH_K, SH_Q, SH_BLUR, SH_STRENGTH = .85, .38, 2.0, .55

def cast_shadow(a, yb):
    """the shadow of a piece (alpha a in the frame) standing at the frame row yb"""
    b, c = SH_K / SH_Q, -SH_K / SH_Q * yb
    im = Image.fromarray((a * 255).astype('uint8')).transform((FW, FH), Image.AFFINE, (1, b, c, 0, 1 / SH_Q, yb * (1 - 1 / SH_Q)), Image.BILINEAR)
    im = im.filter(ImageFilter.GaussianBlur(SH_BLUR))
    return np.array(im) / 255. * SH_STRENGTH

def compose(t, lay):
    bc, ba = put(item('01')[0], M)
    # the yard: cobbles coloured like the building's floor, and the building's shadow on them
    yy, xx = np.mgrid[0:FH, 0:FW] + .5
    a_, b_ = (xx - X0) / 116, (yy - Y0) / 60
    uu, vv = (a_ + b_) / 2, (b_ - a_) / 2
    fl = (ba > .99) & (uu > 1.0) & (uu < 1.9) & (vv > 1.0) & (vv < 1.9)
    smp = bc[fl]; lum = smp.mean(1); smp = smp[(lum > np.percentile(lum, 30)) & (lum < np.percentile(lum, 97))]
    gc, ga = art.cobbles(smp, 2000 + t)
    gc = art.darken(gc, art.soft_shadow(ba, .5) * (1 - ba))
    bc, ba = art.over(gc, ga, bc, ba)
    pieces = []
    stand = [(d, footprint(d['n'], d['u'], d['v'], d['s'])) for d in lay if not d['lift']]
    for i, d in enumerate(lay):
        c, a = piece(d)
        key = d['u'] + d['v']
        if d['lift']:                                    # on a table: just after that table
            under = [e['u'] + e['v'] for e, (u0, u1, v0, v1) in stand if u0 - .05 <= d['u'] <= u1 + .05 and v0 - .05 <= d['v'] <= v1 + .05]
            if under: key = max(under) + 0.001 + i * 1e-5
        sh = None if d['lift'] else np.maximum(cast_shadow(a, P(d['u'], d['v'])[1]), art.soft_shadow(a, .3))
        pieces.append((key, d, c, a, sh))
    pieces.sort(key=lambda p: p[0])                                    # back to front
    fills = []
    for f in range(art.NFILL):
        c, a = bc.copy(), ba.copy()
        show = [p for p in pieces if p[1]['fill'] <= f]
        shade = np.zeros((FH, FW))
        for p in show:
            if p[4] is not None: shade = np.maximum(shade, p[4])          # overlapping shadows do not add up
        c = art.darken(c, shade * a)
        for p in show: c, a = art.over(c, a, p[2], p[3])
        fills.append((c, a))
    return fills

# workers standing about, more the fuller the building: how many at fill 0..3 (each one comes for a shift,
# stays STAY0..STAY1 game ticks, is away about AWAY), and how far they stroll (HD pixels)
WORKERS = [1, 4, 7, 10]
STAY0, STAY1, AWAY, STROLL = 1500, 4000, 400, 12
HALL = (0.55, 1.88, 0.45, 1.88)                                   # the open floor of the hall (u0, u1, v0, v1)

def crowd_spots(t, lay):
    """[(fill from which they are there, u, v)]: in the hall and the yard, clear of every piece the building shows"""
    rng = np.random.default_rng(500 + t)
    boxes = [footprint(d['n'], d['u'], d['v'], d['s']) for d in lay if not d['lift']]
    def free(u, v):
        for u0, u1, v0, v1 in boxes:                              # behind a piece (smaller u, v) it hides them
            if u0 - .28 < u < u1 + .1 and v0 - .28 < v < v1 + .1: return False
        return True
    g = np.arange(0.1, 2.95, .05)
    hall = [(u, v) for u in g for v in g if HALL[0] <= u <= HALL[1] and HALL[2] <= v <= HALL[3] and free(u, v)]
    yard = [(u, v) for u in g for v in g if ((2.1 <= u <= 2.9 and .15 <= v <= 2.9) or (2.1 <= v <= 2.9 and .15 <= u <= 2.9)) and free(u, v)]
    want = ['hall', 'yard', 'hall', 'yard', 'yard', 'yard', 'hall', 'yard', 'yard', 'hall']   # in the order they appear
    got = []
    for where in want:
        cand = hall if where == 'hall' else yard
        for gap in (.45, .35, .25):
            ok = [c for c in cand if all((c[0] - u) ** 2 + (c[1] - v) ** 2 >= gap * gap for _, u, v in got)]
            if ok: break
        if not ok: ok = [c for c in hall + yard if all((c[0] - u) ** 2 + (c[1] - v) ** 2 >= .25 ** 2 for _, u, v in got)]
        if not ok: continue
        u, v = ok[rng.integers(len(ok))]
        k = len(got)
        got.append((next(f for f in range(4) if k < WORKERS[f]), u, v))
    return got

def spot_lines(t, spots):
    out = []
    for f0, u, v in spots:
        iu, iv = min(int(u), 2), min(int(v), 2)
        c = P(iu + .5, iv + .5); x, y = P(u, v)
        for f in range(f0, 4):                                    # there at this fill and every fuller one
            out.append(f'IND_{t:02d}_{f} {art.ORDER[iv * 3 + iu]:03d} {x - c[0]:.0f} {y - c[1]:.0f} 1 {STROLL} {STAY0} {STAY1} {AWAY}')
    return out

def spots_preview(t, spots, fills):
    c, a = fills[3]
    im = Image.fromarray(np.dstack([c, a * 255]).clip(0, 255).astype('uint8'))
    bg = Image.new('RGB', im.size, (60, 110, 40)); bg.paste(im, (0, 0), im); dr = ImageDraw.Draw(bg)
    col = [(255, 255, 255), (255, 230, 0), (255, 140, 0), (255, 40, 40)]
    for f0, u, v in spots:
        x, y = P(u, v); dr.ellipse((x - 6, y - 4, x + 6, y + 4), fill=col[f0], outline=(0, 0, 0)); dr.line((x, y, x, y - 34), fill=col[f0], width=3)
    return bg

def write(t, fills):
    d = os.path.join(HERE, 'art', art.name(t)); os.makedirs(d, exist_ok=True)
    prev = None; written = 0
    for f, (c, a) in enumerate(fills):
        Image.fromarray(np.dstack([c, a * 255]).clip(0, 255).astype('uint8')).save(os.path.join(d, f'fill{f}.png'))
        tl = art.tiles(c, a)
        od = os.path.join(art.OUT_HD, f'{t:02d}', str(f)); os.makedirs(od, exist_ok=True)
        for i in range(62, 71):
            p = os.path.join(od, f'{i:03d}.png')
            if prev is not None and tl[i].shape == prev[i].shape and np.array_equal(tl[i], prev[i]):
                if os.path.exists(p): os.remove(p)
                tl[i] = prev[i]; continue
            Image.fromarray(tl[i]).save(p); written += 1
        prev = tl
    return written

def main():
    want = [int(v) for v in sys.argv[1:] if v.isdigit()]
    types = want or [t for t in range(16) if os.path.exists(os.path.join(K, 'layouts', art.name(t) + '.txt'))]
    for t in types:
        lay = layout(t)
        if lay is None: print(f'{t:02d}: no layout'); continue
        print(f'{t:02d} {art.NAMES[t]}: {len(lay)} pieces')
        check(t, lay)
        fills = compose(t, lay)
        n = write(t, fills)
        sp = crowd_spots(t, lay)
        os.makedirs(os.path.join(K, 'spots'), exist_ok=True)
        with open(os.path.join(K, 'spots', f'{t:02d}.txt'), 'w') as f:
            f.write('\n'.join(spot_lines(t, sp)) + '\n')
        spots_preview(t, sp, fills).save(os.path.join(HERE, 'art', art.name(t), 'spots.png'))
        print(f'   {n} pictures, {len(sp)} workers ({", ".join(str(sum(1 for s in sp if s[0] <= f)) for f in range(4))} by fill)')
    art.overview()

if __name__ == '__main__':
    main()
