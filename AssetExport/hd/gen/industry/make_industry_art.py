"""Industry buildings from the concept sheet: one per type, with its goods in a cobbled yard that fills up.

    python make_industry_art.py            all 16
    python make_industry_art.py 3 5        only 03 and 05

Reads concept\\sheet.jpg (4 x 4 buildings of 500 x 500 on a dark ground, the labels in the corner).  For
each type:
  * the building and everything on its floor stays; it is made smaller, onto the back 2.2 x 2.2 squares
    of the game's 3 x 3, with its back walls on the back edges;
  * what stands outside its floor (sacks, barrels, tables, pens ...) are the goods: they keep their
    places in front, on cobbles laid over the whole 3 x 3, each with a soft shadow;
  * four fills: 0 none of the goods (idle or empty), 1 the third nearest the building, 2 two thirds,
    3 all of them.  The game's output level picks one (c2hd: [Style] IndustryArt).
Writes
  art\\TT_Name\\fill0..3.png        the whole building, 744 x 624 (one square is 232 x 120)
  art\\TT_Name\\goods.png           the goods it found, numbered in the order they come
  art\\overview.png                 all 16 at fill 3, and fill 0
  ..\\hd\\INDUSTRY\\TT\\F\\062..070.png the nine pictures c2hd draws; fill F only where it differs from F-1
Needs Pillow, numpy, scipy.
"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
from scipy import ndimage as nd

HERE = os.path.dirname(os.path.abspath(__file__))
OUT_HD = os.path.join(HERE, '..', '..', 'INDUSTRY') if os.path.basename(os.path.dirname(HERE)) == 'gen' else \
         os.path.join(HERE, '..', 'hd', 'INDUSTRY')          # AssetExport\hd\gen\industry (public) or AssetExport\industry
NAMES = ['Bakery', 'Winery', 'Butcher', 'Tailor', 'Jeweler', 'Lead Works', 'Iron Works', 'Copper Works',
         'Pottery Works', 'Glass Works', 'Marble Works', 'Stone Works', 'Silk Dealer', 'Spice Dealer',
         'Ivory Dealer', 'Fish Monger']
BG = np.array([49., 45., 42.])
# the building's floor in a 500 x 500 cell: back, left, front, right corner
B, L, F, R = (250, 197), (35, 311), (250, 425), (465, 311)
SIZE = 2.0                                   # the building's floor: the back 2 x 2 of the 3 x 3; the L in front is yard
SIZE_OF = {}                                 # per type, if one needs another size
KX, KY = SIZE * 232 / (R[0] - L[0]), SIZE * 120 / (F[1] - B[1])
def set_size(t):
    global KX, KY
    s = SIZE_OF.get(t, SIZE)
    KX, KY = s * 232 / (R[0] - L[0]), s * 120 / (F[1] - B[1])
FW, FH, X0, Y0 = 744, 624, 372, 240          # frame; back corner of the 3 x 3 at (X0, Y0)
SLAB = 6                                     # the floor's front face, rows below its edge
NFILL = 4
rng0 = np.random.default_rng

def yfront(x):
    x = np.clip(x, L[0], R[0])
    return F[1] - np.abs(x - F[0]) * (F[1] - L[1]) / (F[0] - L[0])

def to_hd(x, y): return X0 + (x - B[0]) * KX, Y0 + (y - B[1]) * KY

# ---- 1. one building out of the sheet ---------------------------------------------------------------------
def cut(sheet, t):
    r, c = divmod(t, 4)
    a = sheet[r * 500:(r + 1) * 500, c * 500:(c + 1) * 500].astype(float)
    d = np.sqrt(((a - BG) ** 2).sum(2))
    d[488:] = 0; d[:, :8] = 0; d[:, 492:] = 0                         # the sheet's grid
    hard = nd.binary_fill_holes(nd.binary_closing(d > 22, iterations=2))
    lab, n = nd.label(hard)
    keep = np.zeros(n + 1, bool)
    for i, sl in enumerate(nd.find_objects(lab), 1):
        ys, xs = sl
        if ys.stop < 70: continue                                     # the label
        if (xs.start <= 3 or xs.stop >= 497 or ys.start <= 3 or ys.stop >= 497) and \
           ((lab[sl] == i).sum() < 5000 or ys.stop - ys.start < 40 or xs.stop - xs.start < 40): continue   # the grid
        keep[i] = True
    fg = keep[lab]
    # the label in the upper left, where it touches the roof: all but the roof's red
    yy, xx = np.mgrid[0:500, 0:500]
    red = (a[..., 0] > a[..., 1] + 35) & (a[..., 0] > 110)
    fg &= ~((yy < 58) & (xx < 258) & ~red)
    alpha = np.clip((d - 12) / (34 - 12), 0, 1) * nd.binary_dilation(fg, iterations=1)
    alpha[fg & (d > 22)] = 1
    alpha = np.maximum(alpha, nd.binary_erosion(fg, iterations=2))   # dark insides are solid, not the ground
    col = (a - (1 - alpha[..., None]) * BG) / np.maximum(alpha[..., None], 1e-3)
    return np.clip(col, 0, 255), alpha, fg

def floor_model(col, fg):
    yy, xx = np.mgrid[0:500, 0:500]
    yf = yfront(xx)
    m = fg & (yy > yf - 45) & (yy < yf - 10) & (xx > 90) & (xx < 410)
    s = col[m]
    beige = (s[:, 0] > s[:, 2] + 8) & (s.mean(1) > 120) & (s.max(1) - s.min(1) < 70)
    if beige.sum() > 300: s = s[beige]
    else:                                                              # the floor hidden: the whole of it
        inside = fg & (np.abs(xx - B[0]) / (R[0] - B[0]) + np.abs(yy - (B[1] + F[1]) / 2) / ((F[1] - B[1]) / 2) < 1)
        s = col[inside]; s = s[(s[:, 0] > s[:, 2] + 8) & (s.mean(1) > 120)]
    lum = s.mean(1)
    s = s[(lum > np.percentile(lum, 35))]                              # the stones, not what stands on them
    med = np.median(s, 0)
    sat = s.max(1) - s.min(1)
    s = s[(np.sqrt(((s - med) ** 2).sum(1)) < 32) & (sat < np.percentile(sat, 80))]
    return med, s

def split(col, alpha, fg, med):
    """goods: everything standing in front of the floor's edge, with what of it rises above the edge"""
    yy, xx = np.mgrid[0:500, 0:500]
    yf = yfront(xx)
    floorish = (np.sqrt(((col - med) ** 2).sum(2)) < 48) & (col.mean(2) > med.mean() - 45)
    seeds = fg & (yy > yf + SLAB)
    lab, n = nd.label(seeds, structure=np.ones((3, 3)))
    parts = []
    for i in range(1, n + 1):
        g = lab == i
        if g.sum() < 15: continue
        # a pile of several things: one part each (split where it is narrow)
        big = []
        for it in ((3, 5, 7) if g.sum() > 1500 else ()):
            core, k = nd.label(nd.binary_erosion(g, iterations=it))
            sizes = nd.sum(np.ones_like(core), core, range(1, k + 1))
            big = [j + 1 for j, v in enumerate(sizes) if v >= 60]
            if len(big) > 1: break
        if True:
            if len(big) > 1:
                seedm = np.isin(core, big)
                _, ind = nd.distance_transform_edt(~seedm, return_indices=True)
                owner = core[ind[0], ind[1]]
                for b in big: parts.append(g & (owner == b))
                continue
        parts.append(g)
    goods = []
    for g in parts:
        ys, xs = np.nonzero(g)
        h_below = ys.max() - ys.min() + 1
        cap = int(np.clip(1.4 * h_below, 10, 95 if xs.max() - xs.min() < 200 else 40))
        pal = col[g][:: max(1, g.sum() // 400)]
        ext = np.zeros_like(g)
        for x in np.unique(xs):
            if x < L[0] + 12 or x > R[0] - 12: continue
            top = ys[xs == x].min()
            if top > yf[0, x] + SLAB + 3: continue
            run = 0
            for y in range(int(top) - 1, max(int(top) - cap, 0), -1):
                if not fg[y, x]: break
                like = np.sqrt(((pal - col[y, x]) ** 2).sum(1)).min() < 40
                if (floorish[y, x] and y < yf[0, x]) or not like: run += 1
                else: run = 0
                if run >= 3: break
                ext[y, x] = True
        ext = nd.binary_opening(ext, structure=np.ones((3, 3)))
        # and whatever is not floor just above the edge, over the same columns (tops of shelves, leaves)
        x0, x1 = xs.min(), xs.max()
        band = (yy > yf - 20) & (yy <= yf + SLAB) & (xx >= x0) & (xx <= x1) & fg & ~floorish
        ext |= band
        g2 = g | ext
        lab2, _ = nd.label(g2, structure=np.ones((3, 3)))
        g2 = np.isin(lab2, np.unique(lab2[g])) & g2
        goods.append(nd.binary_closing(g2, iterations=1) & fg)
    return goods

def heal(col, alpha, hole, ok):
    """fill a hole in the floor from the stones beside it, along the floor's own lines"""
    col = col.copy(); alpha = alpha.copy()
    yy, xx = np.mgrid[0:500, 0:500]
    left = xx < F[0]
    todo = hole.copy()
    for k in (1, -1, 2, -2, 3, -3, 4, -4, 5, -5):
        for side in (True, False):
            sx = np.clip(xx + k * 24, 0, 499); sy = np.clip(yy + (k * 13 if side else -k * 13), 0, 499)
            m = todo & (left == side) & ok[sy, sx] & ~hole[sy, sx]
            col[m] = col[sy[m], sx[m]]; alpha[m] = alpha[sy[m], sx[m]]
            todo &= ~m
    return col, alpha

# ---- 2. cobbles for the whole 3 x 3 ------------------------------------------------------------------------
def cobbles(samples, seed):
    rng = rng0(seed)
    yy, xx = np.mgrid[0:FH, 0:FW].astype(float) + .5
    u = (xx - X0) / 116; v = (yy - Y0) / 60
    cc, rr = (u + v) / 2, (v - u) / 2                                  # ground squares
    g = 0.072
    gi, gj = np.floor(rr / g).astype(int), np.floor(cc / g).astype(int)
    jit = rng.random((400, 400, 2)) * .7 + .15
    f1 = np.full(rr.shape, 9.); f2 = np.full(rr.shape, 9.); idn = np.zeros(rr.shape, int)
    for di in (-1, 0, 1):
        for dj in (-1, 0, 1):
            i, j = gi + di, gj + dj
            jr = jit[(i + 200) % 400, (j + 200) % 400]
            pr, pc = (i + jr[..., 0]) * g, (j + jr[..., 1]) * g
            dd = np.hypot((rr - pr) * 1.25, cc - pc)                   # stones a little long one way
            k = (i + 200) * 400 + (j + 200)
            new1 = dd < f1
            f2 = np.where(new1, f1, np.minimum(f2, dd)); idn = np.where(new1, k, idn); f1 = np.where(new1, dd, f1)
    gap = (f2 - f1) / g
    pick = samples[rng.integers(0, len(samples), 160000)]
    base = pick[idn % 160000]
    lumv = 0.9 + 0.2 * rng.random(160000)[idn % 160000]
    edge = np.clip(gap / 0.16, 0, 1)
    shade = (0.55 + 0.45 * edge) * lumv
    # light from the upper left: the stone's upper-left side brighter
    grad = np.clip(((rr - (np.floor(rr / g) + .5) * g) + (cc - (np.floor(cc / g) + .5) * g)) / g, -1, 1)
    shade = shade * (1 - 0.06 * grad)
    img = base * shade[..., None] + rng.normal(0, 3.5, base.shape)
    mortar = np.array([92., 84., 74.])
    w = np.clip(1 - gap / 0.07, 0, 1)[..., None]
    img = img * (1 - w) + mortar * w
    img = np.array(Image.fromarray(np.clip(img, 0, 255).astype('uint8')).filter(ImageFilter.GaussianBlur(.55))).astype(float)
    inside = np.abs(xx - X0) / 348 + np.abs(yy - (Y0 + 180)) / 180
    a = np.clip((1 - inside) * 160 + .5, 0, 1)
    return img, a

# ---- 3. into the frame -------------------------------------------------------------------------------------
def place(col, alpha, dx=0., dy=0., q=1.):
    """a layer (straight colour, alpha; sheet pixels times q) into the frame, moved by dx, dy frame pixels"""
    pm = np.dstack([col * alpha[..., None], alpha * 255]).clip(0, 255).astype('uint8')
    im = Image.fromarray(pm, 'RGBA')
    # frame -> layer: x = q * (B.x + (X - X0 - dx) / KX)
    inv = (q / KX, 0, q * (B[0] - (X0 + dx) / KX), 0, q / KY, q * (B[1] - (Y0 + dy) / KY))
    out = np.array(im.transform((FW, FH), Image.AFFINE, inv, resample=Image.BICUBIC)).astype(float)
    a = out[..., 3] / 255
    c = out[..., :3] / np.maximum(a[..., None], 1e-3)
    return np.clip(c, 0, 255), a

def over(dc, da, sc, sa):
    a = sa + da * (1 - sa)
    c = (sc * sa[..., None] + dc * (da * (1 - sa))[..., None]) / np.maximum(a[..., None], 1e-4)
    return c, a

def darken(dc, amount):
    return dc * (1 - amount[..., None])

INSIDE_M = 4
def fit(a):
    """how far to move a placed object towards the middle so that where it stands is inside the 3 x 3"""
    ys, xs = np.nonzero(a > .5)
    if not len(ys): return 0., 0.
    foot = [(x, ys[xs == x].max()) for x in np.unique(xs)]
    def out(x, y): return abs(x - X0) / (348 - INSIDE_M) + abs(y - (Y0 + 180)) / (180 - INSIDE_M / 2) > 1
    vx = vy = 0.
    for x, y in foot:                                  # straight in from the edge it stands over
        if out(x, y):
            vx += -180 if x > X0 else 180; vy += -348 if y > Y0 + 180 else 348
    n = np.hypot(vx, vy) or 1.; vx, vy = vx / n, vy / n
    for step in range(0, 160, 2):
        if all(abs(x + vx * step - X0) / (348 - INSIDE_M) + abs(y + vy * step - (Y0 + 180)) / (180 - INSIDE_M / 2) <= 1 for x, y in foot):
            return vx * step, vy * step
    return vx * 160, vy * 160

def soft_shadow(a, strength=.42):
    s = np.array(Image.fromarray((a * 255).astype('uint8')).filter(ImageFilter.GaussianBlur(4))) / 255.
    s = nd.shift(s, (3, 6), order=1)
    return np.clip(s * strength, 0, 1)

LAYERS = os.path.join(HERE, 'layers')

def cut_layers(t, sheet):
    """the sheet's building as layers: building.png (the empty building) and goods\\NN.png, 500 x 500 each"""
    col, alpha, fg = cut(sheet, t)
    med, samples = floor_model(col, fg)
    goods = split(col, alpha, fg, med)
    yy, xx = np.mgrid[0:500, 0:500]
    gall = np.zeros_like(fg)
    for g in goods: gall |= g
    # the building: without the goods; the floor where they stood healed; nothing below the slab
    hole = gall & (yy <= yfront(xx) + SLAB)
    bcol, balpha = heal(col, alpha * ~gall, hole, fg & ~gall)
    balpha = balpha * (yy <= yfront(xx) + SLAB)
    d = os.path.join(LAYERS, name(t)); gd = os.path.join(d, 'goods')
    os.makedirs(gd, exist_ok=True)
    for f in os.listdir(gd): os.remove(os.path.join(gd, f))
    save_layer(os.path.join(d, 'building.png'), bcol, balpha)
    for k, g in enumerate(goods): save_layer(os.path.join(gd, f'{k + 1:02d}.png'), col, alpha * g)
    return len(goods)

def save_layer(path, col, alpha):
    Image.fromarray(np.dstack([col, alpha * 255]).clip(0, 255).round().astype('uint8'), 'RGBA').save(path)

def load_layer(path):
    a = np.array(Image.open(path).convert('RGBA')).astype(float)
    return a[..., :3], a[..., 3] / 255

def slots(n):
    """yard places for goods that come without a place (cut out pictures): along both front edges,
    nearest the middle first; feet in sheet pixels"""
    out = []
    for k in range(n):
        side = k % 2; i = k // 2
        tpos = 0.25 + 0.5 * ((i * 0.618) % 1)                         # spread along the edge
        x = F[0] - (F[0] - L[0]) * tpos if side == 0 else F[0] + (R[0] - F[0]) * tpos
        out.append((x, yfront(x) + 40 + 18 * (i // 3)))
    return out

def compose(t, font):
    d = os.path.join(LAYERS, name(t))
    bcol, balpha = load_layer(os.path.join(d, 'building.png'))
    q = bcol.shape[1] / 500.                                           # layers may be drawn larger than 500
    small = lambda c, a: (np.array(Image.fromarray(c.astype('uint8')).resize((500, 500), Image.LANCZOS)).astype(float),
                          np.array(Image.fromarray((a * 255).astype('uint8')).resize((500, 500), Image.LANCZOS)) / 255.)
    sc, sa = small(bcol, balpha) if q != 1 else (bcol, balpha)
    med, samples = floor_model(sc, sa > .5)
    ground, ga = cobbles(samples, 1000 + t)
    bc, ba = place(bcol, balpha, q=q)
    yF, xF = np.mgrid[0:FH, 0:FW]
    xc = B[0] + (xF - X0) / KX
    edge_y = Y0 + (yfront(xc) + SLAB - B[1]) * KY
    below = yF - edge_y
    ao = np.where((below > 0) & (np.abs(xc - F[0]) < (F[0] - L[0])), np.clip(1 - below / 14, 0, 1) * .32, 0)
    gd = os.path.join(d, 'goods')
    files = sorted(f for f in os.listdir(gd) if f.lower().endswith('.png')) if os.path.isdir(gd) else []
    loose = []
    placed = []
    sized = []
    for f in files:
        gcol, galpha = load_layer(os.path.join(gd, f))
        if gcol.shape[:2] != bcol.shape[:2]: loose.append((f, gcol, galpha)); continue
        gc, gA = place(gcol, galpha, q=q)
        sized.append((gcol, galpha, ground_of(gA)))
    # the goods stand in the L in front of the 2 x 2: spread them out over it as they stood in the concept
    far = max([max(u, v) - SIZE for _, _, (u, v) in sized if max(u, v) > SIZE] or [0])
    k = min(SPREAD_MAX, (3 - SIZE - .1) / far) if far > .05 else 1.
    for gcol, galpha, (u, v) in sized:
        u2 = SIZE + (u - SIZE) * k if u > SIZE else u
        v2 = SIZE + (v - SIZE) * k if v > SIZE else v
        dx, dy = (u2 - v2 - u + v) * 116, (u2 + v2 - u - v) * 60
        gc, gA = place(gcol, galpha, dx, dy, q=q)
        mx, my = fit(gA)
        if mx or my: gc, gA = place(gcol, galpha, dx + mx, dy + my, q=q)
        add(placed, gc, gA, mx or my)
    for (f, gcol, galpha), (fx, fy) in zip(loose, slots(len(loose))):
        # a picture of one thing, at the building's scale: its feet (lowest middle) on a yard place
        ys, xs = np.nonzero(galpha > .5)
        h, w = galpha.shape
        canvas_c = np.zeros((int(500 * q), int(500 * q), 3)); canvas_a = np.zeros(canvas_c.shape[:2])
        ox, oy = int(fx * q - xs.mean()), int(fy * q - ys.max())
        x0, y0 = max(ox, 0), max(oy, 0); x1, y1 = min(ox + w, canvas_a.shape[1]), min(oy + h, canvas_a.shape[0])
        canvas_c[y0:y1, x0:x1] = gcol[y0 - oy:y1 - oy, x0 - ox:x1 - ox]; canvas_a[y0:y1, x0:x1] = galpha[y0 - oy:y1 - oy, x0 - ox:x1 - ox]
        gc, gA = place(canvas_c, canvas_a, q=q)
        mx, my = fit(gA)
        if mx or my: gc, gA = place(canvas_c, canvas_a, mx, my, q=q)
        add(placed, gc, gA, mx or my)
    placed.sort(key=lambda p: p[0])
    n = len(placed)
    fills = []
    for f in range(NFILL):
        k = int(np.ceil(n * f / (NFILL - 1)))
        show = sorted(placed[:k], key=lambda p: p[1])                  # back to front
        c, a = ground.copy(), ga.copy()
        c = darken(c, ao * a)
        for p in show: c = darken(c, soft_shadow(p[3]) * a)
        c, a = over(c, a, bc, ba)
        for p in show: c, a = over(c, a, p[2], p[3])
        fills.append((c, a))
    c, a = ground.copy() * .35, ga
    for p in sorted(placed, key=lambda p: p[1]): c, a = over(c, a, p[2], p[3])
    gsheet = Image.fromarray(np.dstack([c, a * 255]).clip(0, 255).astype('uint8'))
    dr = ImageDraw.Draw(gsheet)
    for i, p in enumerate(placed):
        ys, xs = np.nonzero(p[3] > .5)
        dr.text((xs.mean() - 6, ys.min() - 16), str(i + 1), fill=(255, 255, 0, 255), font=font)
    return fills, gsheet, n, sum(1 for p in placed if p[4])

SPREAD_MAX = 2.2
def ground_of(gA):
    """map squares (u, v) under a placed piece's lowest point (its front corner)"""
    ys, xs = np.nonzero(gA > .5)
    if not len(ys): return 0., 0.
    y = ys.max(); x = xs[ys >= y - 1].mean()
    a, b = (x - X0) / 116, (y - Y0) / 60
    return (a + b) / 2, (b - a) / 2

def add(placed, gc, gA, moved):
    ys, xs = np.nonzero(gA > .5)
    if not len(ys): return
    foot = ys.max(); cx = xs.mean()
    dist = foot - (Y0 + (yfront(B[0] + (cx - X0) / KX) - B[1]) * KY)
    placed.append((dist, foot, gc, gA, bool(moved)))

# ---- 4. the nine pictures -------------------------------------------------------------------------------
yy120, xx232 = np.mgrid[0:120, 0:232] + .5
DIA = np.clip((1 - np.abs(xx232 - 116) / 120 - np.abs(yy120 - 60) / 60) * 53.7 + .5, 0, 1)

ORDER = [62, 64, 67, 63, 66, 69, 65, 68, 70]   # the game's picture for each square, rows of the 3 x 3 (BuildingExport index.csv)

def tiles(c, a):
    out = {}
    for j in range(9):
        r, cc = divmod(j, 3)
        cx, cy = X0 + (cc - r) * 116, Y0 + (r + cc) * 60 + 60
        x0, bot = cx - 116, cy + 60
        u = np.arange(232) + .5
        yb = cy - 60 * (1 - np.abs(u - 116) / 116)                     # back edges
        col_a = a[:, x0:x0 + 232]
        top = bot - 120
        for k in range(232):
            ys = np.nonzero(col_a[:int(yb[k]), k] > .02)[0]
            if len(ys): top = min(top, ys.min())
        h = int(np.ceil((bot - top) / 4) * 4); h = max(h, 120)
        y0 = bot - h
        pc = np.zeros((h, 232, 3)); pa = np.zeros((h, 232))
        sy0 = max(y0, 0)
        pc[sy0 - y0:] = c[sy0:bot, x0:x0 + 232]; pa[sy0 - y0:] = a[sy0:bot, x0:x0 + 232]
        rows = np.arange(y0, bot)[:, None] + .5
        above = rows < yb[None, :]
        A = np.where(above, pa, 0.)
        A[-120:] = np.maximum(A[-120:], DIA)
        out[ORDER[j]] = np.dstack([pc, A * 255]).clip(0, 255).round().astype('uint8')
    return out

def name(t): return f'{t:02d}_' + NAMES[t].replace(' ', '_')

def main():
    types = [int(v) for v in sys.argv[1:] if v.isdigit()] or \
            [t for t in range(16) if not os.path.exists(os.path.join(HERE, 'kit', 'layouts', name(t) + '.txt'))]   # kit types: make_industry_kit.py
    sheet = np.array(Image.open(os.path.join(HERE, 'concept', 'sheet.jpg')).convert('RGB'))
    font = ImageFont.truetype('arialbd.ttf', 14)
    os.makedirs(os.path.join(HERE, 'art'), exist_ok=True)
    recut = '--cut' in sys.argv
    for t in types:
        set_size(t)
        if recut or not os.path.exists(os.path.join(LAYERS, name(t), 'building.png')):
            print(f'{t:02d} {NAMES[t]}: cut from the sheet into layers, {cut_layers(t, sheet)} goods')
        fills, gsheet, n, moved = compose(t, font)
        d = os.path.join(HERE, 'art', name(t)); os.makedirs(d, exist_ok=True)
        prev = None; written = 0
        for f, (c, a) in enumerate(fills):
            Image.fromarray(np.dstack([c, a * 255]).clip(0, 255).astype('uint8')).save(os.path.join(d, f'fill{f}.png'))
            tl = tiles(c, a)
            od = os.path.join(OUT_HD, f'{t:02d}', str(f)); os.makedirs(od, exist_ok=True)
            for i in range(62, 71):
                p = os.path.join(od, f'{i:03d}.png')
                if prev is not None and tl[i].shape == prev[i].shape and np.array_equal(tl[i], prev[i]):
                    if os.path.exists(p): os.remove(p)
                    tl[i] = prev[i]; continue
                Image.fromarray(tl[i]).save(p); written += 1
            prev = tl
        gsheet.save(os.path.join(d, 'goods.png'))
        print(f'{t:02d} {NAMES[t]}: {n} goods ({moved} moved in), {written} pictures')
    overview()

def overview():
    cw, ch = 744 // 2, 624 // 2
    ov = Image.new('RGB', (cw * 4, ch * 8 + 40), (34, 30, 28)); d = ImageDraw.Draw(ov)
    font = ImageFont.truetype('arialbd.ttf', 15)
    d.text((10, 10), 'Industry buildings: fill 3 (full) and fill 0 (idle or empty)', fill=(240, 220, 170), font=font)
    for t in range(16):
        p = os.path.join(HERE, 'art', name(t))
        if not os.path.exists(os.path.join(p, 'fill3.png')): continue
        for k, f in enumerate((3, 0)):
            im = Image.open(os.path.join(p, f'fill{f}.png')).resize((cw, ch), Image.LANCZOS)
            x, y = (t % 4) * cw, 40 + ((t // 4) * 2 + k) * ch
            ov.paste(im, (x, y), im)
            d.text((x + 8, y + 6), f'{t:02d} {NAMES[t]}  fill {f}', fill=(255, 235, 190), font=font)
    ov.save(os.path.join(HERE, 'art', 'overview.png'))

if __name__ == '__main__':
    main()
