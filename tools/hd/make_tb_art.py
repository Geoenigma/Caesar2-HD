"""Build tb_art.h: the imperial Toolbox's pictures, taken from the game's own INT_CITY sprites.

    python make_tb_art.py [sprite folder] [preview.png]

Dev-time only (numpy).  The sprites are AssetExport\\sprites\\INT_CITY\\NNN.png, exported from the
game with its palette.  002.png is the whole Toolbox art (162 x 160): its buttons are cut out here.
The Toolbox's teal marble (palette entries 17-26, 99, 119, 120) is made transparent so each icon can
stand on a marble tile; the icons are enlarged 4x with EPX (Scale2x twice), which rounds pixel
steps without blurring.  The three wide view pictures keep their backgrounds.  003.png, the green
relief, is relit as warm marble.  Everything is stored as PNG bytes in tb_art.h, which imperial.cpp
decodes with GDI+.  Order: 6 top buttons, 3 view pictures, 15 build icons (rows of 5), the relief.
"""
import os, struct, sys, zlib
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', '..', 'AssetExport', 'sprites', 'INT_CITY')
PREVIEW = sys.argv[2] if len(sys.argv) > 2 else None

TEAL = {(84, 160, 124), (124, 192, 152), (64, 144, 112), (56, 140, 120), (4, 56, 48), (104, 176, 140), (24, 96, 80),
        (56, 120, 104), (36, 112, 92), (48, 128, 104), (16, 84, 72), (32, 64, 56), (8, 68, 60), (0, 46, 38),
        (0, 30, 23), (10, 72, 63)}


def read_png(path):
    d = open(path, 'rb').read()
    i, idat, plte, trns = 8, b'', None, None
    while i < len(d):
        n, t = struct.unpack('>I4s', d[i:i + 8]); b = d[i + 8:i + 8 + n]; i += 12 + n
        if t == b'IHDR': w, h, bd, ct = struct.unpack('>IIBB', b[:10])
        elif t == b'IDAT': idat += b
        elif t == b'PLTE': plte = np.frombuffer(b, np.uint8).reshape(-1, 3)
    bpp = {2: 3, 6: 4, 3: 1, 0: 1}[ct]
    raw = zlib.decompress(idat); st = w * bpp
    out = np.zeros((h, st), np.uint8); prev = np.zeros(st, np.int32); p = 0
    for y in range(h):
        f = raw[p]; line = np.frombuffer(raw[p + 1:p + 1 + st], np.uint8).astype(np.int32); p += 1 + st
        cur = np.zeros(st, np.int32)
        for x in range(st):
            a = cur[x - bpp] if x >= bpp else 0; b = prev[x]; c = prev[x - bpp] if x >= bpp else 0
            v = line[x]
            if f == 1: v += a
            elif f == 2: v += b
            elif f == 3: v += (a + b) >> 1
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                v += a if pa <= pb and pa <= pc else b if pb <= pc else c
            cur[x] = v & 255
        out[y] = cur; prev = cur
    a = out.reshape(h, w, bpp)
    if ct == 3: a = plte[a[:, :, 0]]
    elif ct == 0: a = np.repeat(a, 3, 2)
    return a[:, :, :3].copy()


def write_png(a):
    h, w, c = a.shape
    raw = b''.join(b'\0' + a[y].tobytes() for y in range(h))
    def ch(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    return (b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6 if c == 4 else 2, 0, 0, 0)) +
            ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b''))


def epx(a):
    """Scale2x on an RGBA image (alpha compared with colour)."""
    h, w, c = a.shape
    k = a.view(np.uint32).reshape(h, w) if c == 4 else None
    P = np.pad(k, 1, mode='edge')
    A, B, C, D = P[:-2, 1:-1], P[1:-1, 2:], P[1:-1, :-2], P[2:, 1:-1]   # up, right, left, down
    E = k
    o = np.empty((h * 2, w * 2), np.uint32)
    o[0::2, 0::2] = np.where((C == A) & (C != D) & (A != B), A, E)
    o[0::2, 1::2] = np.where((A == B) & (A != C) & (B != D), B, E)
    o[1::2, 0::2] = np.where((D == C) & (D != B) & (C != A), C, E)
    o[1::2, 1::2] = np.where((B == D) & (B != A) & (D != C), D, E)
    return o.view(np.uint8).reshape(h * 2, w * 2, 4)


def rgba(rgb, key):
    h, w, _ = rgb.shape
    a = np.full((h, w, 1), 255, np.uint8)
    if key:
        m = np.zeros((h, w), bool)
        for t in TEAL: m |= (np.abs(rgb.astype(int) - t) <= 3).all(2)   # the export rounds 6-bit values differently
        a[m] = 0
    out = np.concatenate([rgb, a], 2)
    out[out[:, :, 3] == 0] = 0
    return np.ascontiguousarray(out)


def trim(a, pad=1):
    ys, xs = np.nonzero(a[:, :, 3])
    if not len(ys): return a
    y0, y1, x0, x1 = max(ys.min() - pad, 0), min(ys.max() + 1 + pad, a.shape[0]), max(xs.min() - pad, 0), min(xs.max() + 1 + pad, a.shape[1])
    return np.ascontiguousarray(a[y0:y1, x0:x1])


def relief(rgb):
    """green stone -> warm marble: luminance through a cream ramp, a little more contrast"""
    L = rgb.astype(float) @ [0.299, 0.587, 0.114]
    lo, hi = np.percentile(L, 2), np.percentile(L, 98)
    t = np.clip((L - lo) / (hi - lo), 0, 1) ** 0.85
    dark = np.array([86, 66, 46], float); mid = np.array([196, 176, 146], float); light = np.array([246, 238, 222], float)
    t3 = t[:, :, None]
    c = np.where(t3 < 0.55, dark + (mid - dark) * (t3 / 0.55), mid + (light - mid) * ((t3 - 0.55) / 0.45))
    return np.clip(c, 0, 255).astype(np.uint8)


def main():
    base = read_png(os.path.join(SRC, '002.png'))
    tiles = []
    for i in range(6): tiles.append(('top', base[3:29, 4 + 26 * i:30 + 26 * i]))
    for i in range(3): tiles.append(('pic', base[30:56, 4 + 52 * i:56 + 52 * i]))
    gx, gw, gy = [5, 37, 68, 99, 130], [27, 30, 30, 30, 30], [79, 107, 135]
    for r in range(3):
        for c in range(5): tiles.append(('icon', base[gy[r]:gy[r] + 25, gx[c]:gx[c] + gw[c]]))
    imgs = []
    for kind, t in tiles:
        if kind == 'pic':
            a = rgba(t[2:-2, 2:-2], False)
        else:
            a = trim(rgba(t[2:-2, 2:-2], True))
        imgs.append(epx(epx(a)))
    imgs.append(np.ascontiguousarray(np.concatenate([relief(read_png(os.path.join(SRC, '003.png'))),
                                                     np.full((112, 162, 1), 255, np.uint8)], 2)))
    out = ['/* generated by make_tb_art.py from AssetExport\\sprites\\INT_CITY (the game\'s own Toolbox art) */',
           '#define TB_ART_N %d' % len(imgs)]
    names = []
    for k, a in enumerate(imgs):
        p = write_png(a)
        out.append('static const unsigned char tb_png_%d[%d] = {' % (k, len(p)))
        for i in range(0, len(p), 24): out.append('    ' + ','.join(str(b) for b in p[i:i + 24]) + ',')
        out.append('};')
        names.append('tb_png_%d' % k)
    out.append('static const unsigned char *const tb_png[TB_ART_N] = { %s };' % ', '.join(names))
    out.append('static const unsigned tb_png_len[TB_ART_N] = { %s };' % ', '.join('sizeof tb_png_%d' % k for k in range(len(imgs))))
    open(os.path.join(HERE, 'tb_art.h'), 'w', newline='\n').write('\n'.join(out) + '\n')
    print('tb_art.h: %d pictures, %d bytes of PNG' % (len(imgs), sum(len(write_png(a)) for a in imgs)))
    if PREVIEW:   # everything on a cream sheet, for checking the cut-outs
        W = 900; x = y = rowh = 0; pos = []
        for a in imgs:
            h, w = a.shape[:2]
            if x + w > W: x = 0; y += rowh + 8; rowh = 0
            pos.append((x, y)); x += w + 8; rowh = max(rowh, h)
        sheet = np.zeros((y + rowh, W, 3), np.uint8); sheet[:] = (240, 232, 214)
        for (px, py), a in zip(pos, imgs):
            h, w = a.shape[:2]; al = a[:, :, 3:4] / 255.0
            sheet[py:py + h, px:px + w] = (a[:, :, :3] * al + sheet[py:py + h, px:px + w] * (1 - al)).astype(np.uint8)
        open(PREVIEW, 'wb').write(write_png(np.ascontiguousarray(sheet)))


main()
