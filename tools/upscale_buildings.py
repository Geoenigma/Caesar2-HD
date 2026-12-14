"""Upscale BuildingExport/zoom0 sprites 4x into BuildingExport/zoom0_upscale.

Pure Python + numpy (no Pillow needed): minimal PNG reader/writer included.
Method: Scale2x (EPX/AdvMAME2x) applied twice on packed RGBA values. Because
every output pixel is a copy of an existing source pixel, no new colours are
invented, hard 1-bit alpha is kept, and there are no halos/fringes.

Run:  python -I tools/upscale_buildings.py
"""
import os, struct, sys, zlib
import numpy as np

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "BuildingExport")
ROOT = os.path.normpath(ROOT)
SRC = os.path.join(ROOT, "zoom0")
DST = os.path.join(ROOT, "zoom0_upscale")


def read_png(path):
    d = open(path, "rb").read()
    assert d[:8] == b"\x89PNG\r\n\x1a\n"
    pos, idat, plte, trns = 8, [], None, None
    while pos < len(d):
        n, t = struct.unpack(">I4s", d[pos:pos + 8])
        c = d[pos + 8:pos + 8 + n]
        pos += 12 + n
        if t == b"IHDR":
            w, h, bd, ct, _, _, il = struct.unpack(">IIBBBBB", c)
        elif t == b"PLTE":
            plte = np.frombuffer(c, np.uint8).reshape(-1, 3)
        elif t == b"tRNS":
            trns = np.frombuffer(c, np.uint8)
        elif t == b"IDAT":
            idat.append(c)
    assert bd == 8 and il == 0 and ct in (3, 6, 2), (bd, ct, il)
    ch = {3: 1, 6: 4, 2: 3}[ct]
    raw = np.frombuffer(zlib.decompress(b"".join(idat)), np.uint8)
    stride = w * ch
    out = np.zeros((h, stride), np.uint8)
    prev = np.zeros(stride, np.int32)
    p = 0
    for y in range(h):
        f = raw[p]; line = raw[p + 1:p + 1 + stride].astype(np.int32); p += 1 + stride
        if f == 0:
            cur = line
        elif f == 2:
            cur = (line + prev) & 255
        else:
            cur = line.copy()
            for i in range(stride):
                a = cur[i - ch] if i >= ch else 0
                b = prev[i]
                c_ = prev[i - ch] if i >= ch else 0
                if f == 1: pr = a
                elif f == 3: pr = (a + b) >> 1
                else:
                    pa, pb, pc = abs(b - c_), abs(a - c_), abs(a + b - 2 * c_)
                    pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c_)
                cur[i] = (cur[i] + pr) & 255
        out[y] = cur
        prev = cur
    if ct == 3:
        idx = out.reshape(h, w)
        pal = np.zeros((256, 4), np.uint8)
        pal[:len(plte), :3] = plte
        pal[:, 3] = 255
        if trns is not None:
            pal[:len(trns), 3] = trns
        return pal[idx]
    if ct == 6:
        return out.reshape(h, w, 4)
    rgb = out.reshape(h, w, 3)
    return np.dstack([rgb, np.full((h, w, 1), 255, np.uint8)])


def write_png(path, rgba):
    h, w, _ = rgba.shape
    raw = np.concatenate([np.zeros((h, 1), np.uint8), rgba.reshape(h, w * 4)], axis=1).tobytes()

    def chunk(t, c):
        x = struct.pack(">I", len(c)) + t + c
        return x + struct.pack(">I", zlib.crc32(t + c) & 0xffffffff)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def scale2x(a):
    """a: 2D uint32 array. Classic Scale2x/EPX."""
    p = np.pad(a, 1, mode="edge")
    P = a
    A = p[:-2, 1:-1]; D = p[2:, 1:-1]; C = p[1:-1, :-2]; B = p[1:-1, 2:]
    ne = (A != D) & (C != B)
    e0 = np.where(ne & (C == A), A, P)
    e1 = np.where(ne & (A == B), B, P)
    e2 = np.where(ne & (D == C), C, P)
    e3 = np.where(ne & (B == D), D, P)
    h, w = a.shape
    o = np.empty((h * 2, w * 2), a.dtype)
    o[0::2, 0::2] = e0; o[0::2, 1::2] = e1; o[1::2, 0::2] = e2; o[1::2, 1::2] = e3
    return o


def upscale4(rgba):
    rgba = rgba.copy()
    rgba[rgba[..., 3] == 0] = 0          # canonical transparent value -> no bleed
    rgba[rgba[..., 3] > 0, 3] = 255      # enforce hard alpha
    packed = np.ascontiguousarray(rgba).view(np.uint32)[..., 0]
    packed = scale2x(scale2x(packed))
    return np.ascontiguousarray(packed).view(np.uint8).reshape(packed.shape[0], packed.shape[1], 4)


def main():
    n = fail = 0
    for dp, _, fs in os.walk(SRC):
        for fn in fs:
            if not fn.lower().endswith(".png"):
                continue
            s = os.path.join(dp, fn)
            d = os.path.join(DST, os.path.relpath(s, SRC))
            try:
                os.makedirs(os.path.dirname(d), exist_ok=True)
                write_png(d, upscale4(read_png(s)))
                n += 1
            except Exception as e:
                fail += 1
                print("FAILED", s, e)
    print("done", n, "failed", fail)


if __name__ == "__main__":
    main()
