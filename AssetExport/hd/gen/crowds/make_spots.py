"""People standing about on buildings (c2hd [Style] Bustle): spots.txt -> ..\\..\\crowds.txt, and previews.

spots.txt, one spot a line (# = comment):
    <building> <x> <y> [people [stroll]]
  building  a name from ..\\buildings\\built without .png (13_market__state2); with * after it
            (13_market__state2*) every variant of the building gets the spot, on the same floor tile
  x, y      where the people stand, in pixels of that picture in ..\\buildings\\built (the feet)
  people    how many stand there (1)
  stroll    how far they walk about, in the same pixels (24)

The game reads the spots per tile picture: crowds.txt holds  SHEET NNN dx dy people stroll , dx, dy from the
centre of the tile's ground diamond in its HD picture (232 x 120 at the bottom).  This tool finds the tile
under each spot.  A spot that a part of the building in front of it would hide is reported and left out.

preview\\<building>.png: the building with people at its spots, hidden where the game hides them.
Run: python make_spots.py        (needs Pillow and numpy; reads the game's PL8 files from Game\\)
"""
import csv, os, sys, re
import numpy as np
from PIL import Image

ROOT = 'E:/Caesar2Updated/Caesar2Win'
sys.path.insert(0, ROOT + '/tools'); sys.argv = sys.argv[:1]
import export_buildings as eb
HERE = os.path.dirname(os.path.abspath(__file__))
BUILT = os.path.join(HERE, '..', 'buildings', 'built')
HD = os.path.join(HERE, '..', '..')                       # AssetExport\hd\<SHEET>\NNN.png
B = ROOT + '/BuildingExport'
OFFY = 130

def pl8(sh, cache={}):
    if sh not in cache: cache[sh] = eb.PL8(f'{ROOT}/Game/{sh}.PL8')
    return cache[sh]

def layout(row):
    """tiles of a building as the game draws it: [(sheet, sprite, depth, X, Y)] with X, Y the diamond's centre
    in pixels of its built\\ picture"""
    sh = row['source_files'].split(';')[0][:-4]
    idx = [int(v) for v in row['sprite_indices_row_major'].split(';')]
    key = row['png'][len('zoom0/'):-4]
    orig = np.array(Image.open(f"{B}/{row['png']}").convert('RGBA')); orig[orig[..., 3] == 0] = 0
    oh, ow = orig.shape[:2]
    N = int(round(len(idx) ** .5))
    if N * N == len(idx): cells = [(s,) + divmod(j, N) for j, s in enumerate(idx)]
    else:
        h = len(idx) // 2; N = int(round(h ** .5)); ew = 'EW_' in key; cells = []
        for j, s in enumerate(idx):
            r, c = divmod(j % h, N); cells.append((s, r + (0 if ew else (j // h) * N), c + ((j // h) * N if ew else 0)))
    rows = max(c[1] for c in cells) + 1; cols = max(c[2] for c in cells) + 1
    lay = sorted(((s, r + c, (c - r) * 30 + (rows - 1) * 30, (r + c) * 15) for s, r, c in cells), key=lambda t: t[1])
    W = (rows + cols) * 30 - 2
    full = np.zeros(((rows + cols - 2) * 15 + 30 + OFFY, W, 4), 'uint8')
    P = pl8(sh)
    for s, dep, x, y in lay:
        w, th, yl, base, roof = eb.decode_layers(P, s)
        ra = np.array(Image.open(f'{B}/raw/{sh}/{s:03d}.png').convert('RGBA'))
        t = full[OFFY + y - yl:OFFY + y + 30, x:x + 58]; a = ra[..., 3] > 0; t[a] = ra[a]
    best = min(((np.abs(full[ty:ty + oh, tx:tx + ow].astype(int) - orig).sum(), ty, tx)
                for ty in range(full.shape[0] - oh + 1) for tx in range(W - ow + 1)))
    if best[0]: raise ValueError('layout does not match ' + key)
    ty, tx = best[1:]
    oy0, ox0 = max(ty * 4 + 24, 0), tx * 4 + 24              # built\ = out[oy0:, ox0:], out = 4 * full + 32
    return [(sh, s, dep, x * 4 + 32 + 116 - ox0, (OFFY + y) * 4 + 32 + 60 - oy0) for s, dep, x, y in lay]

def cell_of(tiles, t):
    """(depth, place from the left) of a tile: the same floor square in every variant"""
    return (t[2], sorted(u[3] for u in tiles if u[2] == t[2]).index(t[3]))

def hd_pic(sh, s, cache={}):
    if (sh, s) not in cache:
        p = os.path.join(HD, sh, f'{s:03d}.png')
        cache[sh, s] = np.array(Image.open(p).convert('RGBA')) if os.path.exists(p) else None
    return cache[sh, s]

def cover_map(tiles, dep, shape):
    """alpha of the building in front of depth dep over the whole built\\ picture"""
    c = np.zeros(shape, 'uint8')
    for sh, s, d, X, Y in tiles:
        im = hd_pic(sh, s)
        if d <= dep or im is None: continue
        h, w = im.shape[:2]; x0, y0 = X - 116, Y + 60 - h
        u0, v0 = max(0, -x0), max(0, -y0); u1, v1 = min(w, shape[1] - x0), min(h, shape[0] - y0)
        if u1 > u0 and v1 > v0:
            t = c[y0 + v0:y0 + v1, x0 + u0:x0 + u1]; np.maximum(t, im[v0:v1, u0:u1, 3], out=t)
    return c

def front_alpha(tiles, dep, px, py):
    """how much of the building in front of depth dep covers pixel px, py (0..255)"""
    a = 0
    for sh, s, d, X, Y in tiles:
        if d <= dep: continue
        im = hd_pic(sh, s)
        if im is None: continue
        h = im.shape[0]; u, v = px - (X - 116), py - (Y + 60 - h)
        if 0 <= u < im.shape[1] and 0 <= v < h: a = max(a, int(im[v, u, 3]))
    return a

def main():
    rows = {r['png'][len('zoom0/'):-4].replace('/', '__'): r for r in csv.DictReader(open(f'{B}/index.csv')) if r['zoom'] == 'zoom0'}
    names = sorted(f[:-4] for f in os.listdir(BUILT) if f.endswith('.png'))
    spots, visit = [], (600, 1800, 900)
    for ln, line in enumerate(open(os.path.join(HERE, 'spots.txt')), 1):
        line = line.split('#')[0].split()
        if not line: continue
        if line[0] == '@visit':
            visit = tuple(int(v) for v in line[1:4]); continue
        name, x, y = line[0], int(line[1]), int(line[2])
        n = int(line[3]) if len(line) > 3 else 1; r = int(line[4]) if len(line) > 4 else 24
        every = name.endswith('*'); name = name.rstrip('*')
        if name not in names: print(f'spots.txt:{ln}: no building {name}'); continue
        spots.append((name, x, y, n, r, ln, every, visit))
    out, seen, prev = [], {}, {}
    def lay(k):
        if k not in prev: prev[k] = layout(rows[k])
        return prev[k]
    for name, x, y, n, r, ln, every, visit in spots:
        if name not in rows: print(f'spots.txt:{ln}: {name} not in BuildingExport'); continue
        tiles = lay(name)
        im = Image.open(os.path.join(BUILT, name + '.png'))
        if not (0 <= x < im.width and 0 <= y < im.height): print(f'spots.txt:{ln}: {name} {x},{y} outside the picture'); continue
        on = [t for t in tiles if abs(x - t[3]) / 116 + abs(y - t[4]) / 60 <= 1]
        if not on: print(f'spots.txt:{ln}: {name} {x},{y} not on the building\'s ground'); continue
        t0 = min(on, key=lambda t: abs(x - t[3]) / 116 + abs(y - t[4]) / 60)
        dx, dy, cell = x - t0[3], y - t0[4], cell_of(tiles, t0)
        fam = name.split('__')[0]
        for k in ([v for v in names if v.split('__')[0] == fam and v in rows] if every else [name]):
            tl = lay(k)
            if len(tl) != len(tiles): print(f'spots.txt:{ln}: {k} has another size; left out'); continue
            sh, s, dep, X, Y = next(t for t in tl if cell_of(tl, t) == cell)
            px, py = X + dx, Y + dy
            if front_alpha(tl, dep, px, py) > 128: print(f'spots.txt:{ln}: {k} {px},{py} is hidden by the building in front; left out'); continue
            body = sum(front_alpha(tl, dep, px, py - v) > 128 for v in range(0, 56, 8))
            if body > 2: print(f'spots.txt:{ln}: {k} {px},{py}: the building in front hides {body} of 7 parts of a person')
            if (sh, s, dx, dy) in seen: continue            # (a tile two buildings share)
            seen[sh, s, dx, dy] = 1
            out.append((k, f'{sh} {s:03d} {dx} {dy} {n} {r} {visit[0]} {visit[1]} {visit[2]}', px, py, n, r, dep, tl, visit))
    with open(os.path.join(HD, 'crowds.txt'), 'w', newline='\r\n') as f:
        f.write('# people standing about on buildings (c2hd [Style] Bustle); written by gen\\crowds\\make_spots.py from spots.txt\n')
        f.write('# SHEET NNN dx dy people stroll staymin staymax away: dx, dy from the centre of the ground diamond of hd\\SHEET\\NNN.png, in its pixels; times in game ticks\n')
        for k, line, *_ in out: f.write(f'{line}\n')
        # the industry buildings of AssetExport\industry (IndustryArt): workers by how full, from make_industry_kit.py
        ind = os.path.join(HERE, '..', 'industry', 'kit', 'spots')          # AssetExport\hd\gen\industry (public)
        if not os.path.isdir(ind): ind = os.path.join(HERE, '..', '..', '..', 'industry', 'kit', 'spots')
        nind = 0
        if os.path.isdir(ind):
            f.write('# industry buildings (hd\\INDUSTRY): IND_TT_F = type TT at fill F; more workers the fuller (industry\\make_industry_kit.py)\n')
            for fn in sorted(os.listdir(ind)):
                for line in open(os.path.join(ind, fn)):
                    if line.strip(): f.write(line.strip() + '\n'); nind += 1
    print(len(out), 'spots +', nind, 'industry ->', os.path.normpath(os.path.join(HD, 'crowds.txt')))
    write_rules(spots)
    # previews: people at the spots (spread like the game spreads them), then the tiles in front again
    os.makedirs(os.path.join(HERE, 'preview'), exist_ok=True)
    folk = [np.array(Image.open(os.path.join(HD, 'PEOPLE', f'{p * 24 + d * 3 + 1:03d}.png')).convert('RGBA')) for p in range(6) for d in (2, 4, 3)]
    by = {}
    for o in out: by.setdefault(o[0], []).append(o)
    for k, lst in by.items():
        im = np.array(Image.open(os.path.join(BUILT, k + '.png')).convert('RGBA')).astype(float)
        pad = 64; can = np.zeros((im.shape[0] + pad, im.shape[1], 4)); can[pad:] = im
        tiles = lst[0][7]; men = []
        for j, (_, _, x, y, n, r, dep, _, _) in enumerate(lst):
            for i in range(n):
                men.append((y + (i // 3 % 3 - 1) * 8, x + (i % 3 - 1) * 12 + ((i * 7 + j * 3) % 5 - 2) * r // 8, dep, folk[(i + j * 5) % len(folk)]))
        covers = {}
        for y, x, dep, f in sorted(men, key=lambda m: m[0]):
            t = can[pad + y - 63:pad + y + 1, x - 32:x + 32]
            if t.shape[:2] != (64, 64): continue
            a = f[..., 3:] / 255.
            if dep not in covers:
                c = np.zeros((can.shape[0], can.shape[1]), 'uint8'); c[pad:] = cover_map(tiles, dep, im.shape[:2]); covers[dep] = c
            cov = covers[dep][pad + y - 63:pad + y + 1, x - 32:x + 32] / 255.
            a = a * (1 - cov[..., None])
            t[..., :3] = t[..., :3] * (1 - a) + f[..., :3] * a; t[..., 3:] = np.maximum(t[..., 3:], a * 255)
        Image.fromarray(can[pad:].clip(0, 255).astype('uint8')).save(os.path.join(HERE, 'preview', k + '.png'))
    print('previews in', os.path.join(HERE, 'preview'))

RULES_HEAD = r"""THE CROWD RULES of c2hd.dll (people drawn by the HD layer only; the game never knows them)
Written by make_spots.py from spots.txt and the code (tools\hd\crowd.c, hdsprites.c).  Change spots.txt and
run make_spots.py again; this file is rewritten.  Times are game ticks: the game's walker clock.  A walker
crosses one map square in 30 ticks.  The clock ran {tps} ticks a second in a test copy (tick_speed.txt);
another game speed changes the seconds, not the ticks.
Paused game = the clock stops, everyone stands still.  Faster game = everything faster.

1. People in the streets  ([Style] Crowd=2: as many again as the game's own walkers; 1 = none, up to 5)
   * How many: the game's walkers (not barbarians or rioters) x (Crowd - 1), at most 800.  Checked every tick.
   * Coming: one new person every 4 ticks while there are too few, at a road square next to a house (a
     "door"), fading in as he steps out.  When a city is opened, the streets are filled at once.
   * Walking: road squares only, straight on more often than turning (5 : 2), back only at a dead end; more
     than 10 squares from any house he turns round.  His own lane on the road.
   * Going: after 20..69 squares he goes into the next door he passes and fades out.  So no one stays:
     people are always coming and going.  Too many (the game's walkers went home): one in 8 ticks is
     sent home early.
   * Road taken away, or another city opened: they vanish at once.
2. The game's own walkers  ([Style] WalkerPeople=50)
   * That share (%) of market traders, businessmen and tax collectors is drawn as one of our persons.
     Fixed per walker while he lives.  Where he goes and what he does is the game's.
3. People on buildings  ([Style] Bustle=1; 0 = none, 2 or 3 = more at each spot, at most 12 a spot)
   * Only at the spots below, on the buildings named; nowhere else.  Plazas and gardens: none, by choice.
   * Each spot has people places (people x Bustle).  Each place is a cycle of  stay max + away  ticks;
     once in each cycle someone comes, at a random moment: walks in from outside the spot's ring and fades
     in, stays  stay min..stay max  ticks, walks off the other way and fades out.  Then the place is empty
     until the next visit.  Each visit is another person (another look).  So no one stays for good, and a
     building is fullest only now and then.
   * While there: stands; one in five only stands and talks; the others stroll to another place within
     the stroll ring every 90..230 ticks and turn to each other.
   * Walls and roofs in front hide them, as the game hides its walkers.
   * Not tied to the game's state: an empty temple gets visitors too (the market's spots move with its
     stall pictures).  The exception is industry (below).
   * Industry buildings (IndustryArt=1): workers stand in the hall and the yard, more the fuller the building
     is: 1 when idle or empty, then 4, 7, 10 when full (fill 0..3, as the goods outside).  Each comes
     for a shift of 1500..4000 ticks and is away about 400; the spots avoid every piece the building shows
     (industry\make_industry_kit.py, previews in industry\art\TT_Name\spots.png).
4. Look  ([Style] PeopleShadow=1, PeopleSize=75)
   * Each person: a soft shadow and a little of the ground's colour; drawn at 75% height.

SPOTS ({nspot} lines of spots.txt; on screen: average people at Bustle=1, if the building is in view)
{table}
"""

def write_rules(spots):
    tps = 'unknown'
    try:
        for line in open(os.path.join(HERE, 'tick_speed.txt')): tps = line.strip() or tps
    except OSError: pass
    groups = {}
    for name, x, y, n, r, ln, every, visit in spots:
        g = groups.setdefault(name.split('__')[0], [0, 0, set(), 0.])
        g[0] += 1; g[1] += n; g[2].add(visit)
        s0, s1, aw = visit
        g[3] += n * (1. if s0 <= 0 else (s0 + s1) / 2 / (s1 + aw))
    try: tn = float(tps.split()[0])
    except ValueError: tn = 0
    sec = lambda t: f'{t / tn:.0f}' if tn else '?'
    rows = [f'   {"building":32s} {"spots":>5s} {"people":>6s} {"stay (ticks)":>13s} {"away":>6s} {"= seconds: stay, away":>22s} {"avg there":>9s}']
    for k, (ns, npl, vis, avg) in sorted(groups.items()):
        v = '; '.join('for good' if a <= 0 else f'{a}..{b}' for a, b, c in sorted(vis))
        aw = '; '.join('-' if a <= 0 else str(c) for a, b, c in sorted(vis))
        sv = '; '.join('-' if a <= 0 else f'{sec(a)}..{sec(b)} s, {sec(c)} s' for a, b, c in sorted(vis))
        rows.append(f'   {k:32s} {ns:5d} {npl:6d} {v:>13s} {aw:>6s} {sv:>22s} {avg:9.1f}')
    txt = RULES_HEAD.format(tps=tps, nspot=len(spots), table='\n'.join(rows))
    open(os.path.join(HERE, 'crowd_rules.txt'), 'w', newline='\r\n').write(txt)
    print('rules ->', os.path.join(HERE, 'crowd_rules.txt'))

if __name__ == '__main__':
    main()
