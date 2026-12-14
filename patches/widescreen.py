"""Widescreen (bigger city view) patches for Caesar II Win95 v1.01.

widescreen_patches(data, va_to_off) returns [(name, va, old_hex, new_hex), ...] for patch_exe.apply().
add_cave_section(pe) must be applied to the exe image first (adds a small RWX section for our code).

Approach: the four WinG back buffers (and the stride global `screen_width`, 0x509180) go from
640x480 to WIDTH x HEIGHT.  WIDTH must be 640 * 2^k so the "y*640" idioms (shl 7 + shl 9, or
lea x5 + shl 7) just get their shift counts bumped by k.  Everything that hard-codes 640/480 as
stride/clip/bitmap size is rewritten (table in _sites_table.py); the unrolled tile blitters, whose
row displacements are baked in as row*640+x, are rewritten (table in _unroll_table.py); pictures that
are decoded/loaded contiguously at 640 pixels per row are spread out to WIDTH per row (caves).
Finally the window-size limits (600x476 client) and the visible-tile-count clamps are raised.
"""
import struct

from _cave_table import CAVE_VA, CAVES
from _sites_table import SITES
from _skip_table import SKIPS
from _unroll_table import UNROLLED

WIDTH = 1280          # 640 * 2**k
HEIGHT = 1024
K = {640: 0, 1280: 1, 2560: 2}[WIDTH]

# Window-size policy: the city window's maximum client size was 600x476 (fits 640x480); now WIN_W x WIN_H.
WIN_W = 1194          # -> 1200px city client = 20 zoom-0 tiles of 60px (see PM_CLAMPS: the view draws no wider)
WIN_H = 1000
FILL_BOTTOM = -14   # reserve 3px (the 17px gray strips the game paints are hidden under the status bar)
FILL_RIGHT = 0x80   # same for the right strip (hidden under the Toolbox)

# sites added by hand after the generated table (kind W2: two rows = 0x500 -> 2*WIDTH)
EXTRA_SITES = [(va, 10, 'W2') for va in (0x47E1A6, 0x47E515, 0x47E983, 0x47ECEE, 0x47F054, 0x47F1D8)]
EXTRA_SITES += [(va, 5, 'CW') for va in (0x40D5DC, 0x40D766, 0x40DB8F, 0x40DD16, 0x40E05C,
                                         0x41F1ED, 0x41F28B, 0x41F5C1, 0x41F629, 0x41FF00, 0x41FF5C)]
EXTRA_SITES += [(va, 5, 'CH') for va in (0x40D5BE, 0x40D748, 0x40DB71, 0x40DCF8, 0x40E03E, 0x41EDF2)]
EXTRA_SITES += [(0x41EDAA, 10, 'CH')]

# resize_pm_screen (0x46928A) clamps on the visible tile counts: (va, len, old, new); len 7 = cmp r/m32,imm8
# (last byte, signed: max 127), len 10 = cmp/mov r/m32,imm32.  Zoom 0: 60x15 px tiles, zoom 1: 28x7, zoom 2: 12x3.
# The tile blitters do no clipping: cols*tile_w must stay <= WIDTH and rows*tile_h <= HEIGHT (the originals:
# 10*60=600, 32*15=480 in 640x480).  Zoom 0 rows were 70 (1050 px > 1024): a full-size city view wrote past
# the end of the back buffer and crashed (0x48D6F2) when a new game started.
PM_CLAMPS = [(0x469324, 7, 0x0A, 0x14), (0x469331, 10, 0x0A, 0x14),     # zoom 0 columns (20*60 = 1200)
             (0x469365, 7, 0x20, 0x44), (0x469372, 10, 0x20, 0x44),     # zoom 0 rows    (68*15 = 1020)
             (0x4693BB, 7, 0x16, 0x2C), (0x4693C8, 10, 0x16, 0x2C),     # zoom 1 columns (44*28 = 1232)
             (0x4693FC, 7, 0x44, 0x7E), (0x469409, 10, 0x44, 0x7E),     # zoom 1 rows
             (0x469452, 7, 0x32, 0x50), (0x46945F, 10, 0x32, 0x50)]     # zoom 2 columns (whole map width)


def add_cave_section(pe: bytes) -> bytes:
    """Append a 4 KiB RWX section ('.wide') at CAVE_VA to hold our code."""
    pe = bytearray(pe)
    e = struct.unpack_from("<I", pe, 0x3C)[0]
    nsec = struct.unpack_from("<H", pe, e + 6)[0]
    opt = struct.unpack_from("<H", pe, e + 20)[0]
    sec = e + 24 + opt
    hdr_end = sec + 40 * nsec
    size_of_headers = struct.unpack_from("<I", pe, e + 24 + 60)[0]
    if hdr_end + 40 > size_of_headers or any(pe[hdr_end:hdr_end + 40]):
        raise SystemExit("no room for another section header")
    raw = (len(pe) + 0x1FF) & ~0x1FF
    pe += b"\0" * (raw - len(pe))
    code = CAVES[WIDTH]
    pe += code + b"\0" * (0x200 * ((len(code) + 0x1FF) // 0x200) - len(code))
    rawsize = len(pe) - raw
    image_size = struct.unpack_from("<I", pe, e + 24 + 56)[0]
    assert CAVE_VA - 0x400000 >= image_size - 0x1000 and CAVE_VA % 0x1000 == 0
    struct.pack_into("<8sIIIIIIHHI", pe, hdr_end, b".wide", 0x1000, CAVE_VA - 0x400000, rawsize, raw,
                     0, 0, 0, 0, 0xE0000020)
    struct.pack_into("<H", pe, e + 6, nsec + 1)
    struct.pack_into("<I", pe, e + 24 + 56, CAVE_VA - 0x400000 + 0x1000)
    return bytes(pe)


def _le32(v):
    return (v & 0xFFFFFFFF).to_bytes(4, "little")


def _replace_imm(ins: bytes, old: int, new: int, name: str) -> bytes:
    o = _le32(old)
    n = ins.count(o)
    if n != 1:
        raise SystemExit(f"{name}: expected exactly one imm {old:#x} in {ins.hex()}, found {n}")
    return ins.replace(o, _le32(new))


def _unrolled_patches(data, va_to_off):
    """Unrolled tile blitters write rows at [edi + row*640 + x]; rebuild the displacement for WIDTH."""
    out = []
    for va, ln in UNROLLED:
        off = va_to_off(data, va)
        ins = bytes(data[off:off + ln])
        i = 1 if ins[0] == 0x66 else 0                  # operand-size prefix
        i += 2 if ins[i] == 0x0F else 1                 # opcode (movzx = 0F xx)
        modrm = ins[i]
        if modrm >> 6 != 2 or (modrm & 7) != 7:
            raise SystemExit(f"{va:#x}: not a [edi+disp32] operand: {ins.hex()}")
        d = int.from_bytes(ins[i + 1:i + 5], "little", signed=True)
        r = round(d / 640)
        x = d - r * 640
        if not (-64 <= x <= 96):
            raise SystemExit(f"{va:#x}: displacement {d:#x} is not row*640+x")
        nd = r * WIDTH + x
        new = ins[:i + 1] + nd.to_bytes(4, "little", signed=True) + ins[i + 5:]
        out.append(("wide:tile row", va, ins.hex(), new.hex()))
    return out


def _skip_patches(data, va_to_off):
    """Fixed-width sprite blitters step rows with `add edi/esi, 640-n`; make it WIDTH-n."""
    out = []
    for va, imm in SKIPS:
        off = va_to_off(data, va)
        ins = bytes(data[off:off + 6])
        if ins[0] != 0x81 or ins[1] not in (0xC7, 0xC6) or int.from_bytes(ins[2:], "little") != imm:
            raise SystemExit(f"{va:#x}: not add edi/esi,{imm:#x}: {ins.hex()}")
        out.append(("wide:row skip", va, ins.hex(), (ins[:2] + _le32(imm + WIDTH - 640)).hex()))
    return out


def _rel32(va_end, target):
    return (target - va_end).to_bytes(4, "little", signed=True)


def keyboard_patches(data, va_to_off):
    """WASD / arrow-key scrolling (cave code msg_hook at CAVE_VA+0x100, cursor_hook at CAVE_VA+0x200)."""
    out = []
    # message pump 0x42548B: "mov eax,[51B9BCh]" (right after PeekMessage succeeded) -> jmp msg_hook
    va = 0x4254B2
    ins = bytes(data[va_to_off(data, va):va_to_off(data, va) + 5])
    out.append(("keys: pump hook", va, ins.hex(), (b"\xe9" + _rel32(va + 5, CAVE_VA + 0x100)).hex()))
    # edge-scroll function 0x463A1E: "call [GetCursorPos]" -> call cursor_hook ; nop
    va = 0x463ABE
    ins = bytes(data[va_to_off(data, va):va_to_off(data, va) + 6])
    out.append(("keys: cursor hook", va, ins.hex(), (b"\xe8" + _rel32(va + 5, CAVE_VA + 0x200) + b"\x90").hex()))
    # main window WM_SIZE (0x41EAEB "call 0040E183", status bar placement) -> relayout_hook, which re-runs the
    # game's own window layout first, so the city/toolbox follow the frame size
    va = 0x41EAEB
    ins = bytes(data[va_to_off(data, va):va_to_off(data, va) + 5])
    assert ins[0] == 0xE8
    out.append(("layout: relayout on WM_SIZE", va, ins.hex(), (b"\xe8" + _rel32(va + 5, CAVE_VA + 0x300)).hex()))
    # epilogue of the window layout 0x40D324 (pop edi, pop esi, pop ebx, leave, ret) -> layout_tail (stretches the Toolbox)
    va = 0x40D8E7
    ins = bytes(data[va_to_off(data, va):va_to_off(data, va) + 5])
    assert ins == bytes.fromhex("5f5e5bc9c3"), ins.hex()
    out.append(("layout: stretch toolbox after layout", va, ins.hex(), (b"\xe9" + _rel32(va + 5, CAVE_VA + 0x400)).hex()))
    # Ratings screen (screen manager mode 0x0A at 0x49FB29):
    #   draw 0x4A06FD(0Ah, dlg, 523FB0) ; mov [4DE37C],0Ah ; call 0x49EA71 (load palette)
    # The palette is applied only after the first draw, so that frame showed in the Forum's colours.
    # ratings_enter (CAVE_VA+0x600) puts rat_back.256 on screen first, then runs the same sequence.
    va = 0x49FB29
    ins = bytes(data[va_to_off(data, va):va_to_off(data, va) + 34])
    assert ins == bytes.fromhex("68b03f52008b4508506a0ae8" + _rel32(va + 16, 0x4A06FD).hex()
                                + "83c40cc7057ce34d000a000000e8" + _rel32(va + 34, 0x49EA71).hex()), ins.hex()
    new = b"\xe8" + _rel32(va + 5, CAVE_VA + 0x600) + b"\xeb\x1b" + b"\x90" * 27
    assert len(new) == 34
    out.append(("ratings: palette before first draw", va, ins.hex(), new.hex()))
    # Back to the Forum (from Ratings at 0x4A02E5, from the Empire map at 0x4A03A2):
    #   mov [4DE37C],0 ; call 0x49EA71  ->  call forum_return (CAVE_VA+0x680, also applies the palette)
    for va in (0x4A02E5, 0x4A03A2):
        ins = bytes(data[va_to_off(data, va):va_to_off(data, va) + 15])
        assert ins == bytes.fromhex("c7057ce34d0000000000e8") + _rel32(va + 15, 0x49EA71), ins.hex()
        new = b"\xe8" + _rel32(va + 5, CAVE_VA + 0x680) + b"\xeb\x08" + b"\x90" * 8
        out.append(("forum: palette as soon as it is loaded", va, ins.hex(), new.hex()))
    # Screen metrics 0x41EF1A "push 0 ; call 0041ECEB ; add esp,4" (reads GetSystemMetrics into [51B920..]) ->
    # call c2hd_early (CAVE_VA+0x6C0): load c2hd.dll first (if present) so its display layer sees every call.
    va = 0x41EF1A
    ins = bytes(data[va_to_off(data, va):va_to_off(data, va) + 10])
    assert ins == b"\x6a\x00\xe8" + _rel32(va + 7, 0x41ECEB) + b"\x83\xc4\x04", ins.hex()
    out.append(("load c2hd.dll before the screen size is read", va, ins.hex(),
                (b"\xe8" + _rel32(va + 5, CAVE_VA + 0x6C0) + b"\x90" * 5).hex()))
    # Campaign start: 0x46342E falls off its end with SendMessageA's TRUE still in eax, which the
    # caller reads as "cancelled" -> back to Game Options after naming the city.  Return 0 there.
    va = 0x4638C8
    ins = bytes(data[va_to_off(data, va):va_to_off(data, va) + 5])
    assert ins == b"\xe8" + _rel32(va + 5, 0x40C527), ins.hex()
    out.append(("campaign: province start returns 0", va, ins.hex(),
                (b"\xe8" + _rel32(va + 5, CAVE_VA + 0x700)).hex()))
    return out


def fill_patches(data, va_to_off):
    """Trim the layout margins so the city window reaches the Toolbox and the status bar (wide exe only)."""
    out = []
    for name, va, n, new in (
        ("layout: bottom margin 0x20 -> %d" % FILL_BOTTOM, 0x40D564, 1, bytes([FILL_BOTTOM & 0xFF])),
        ("layout: right margin 0xAC -> %d" % FILL_RIGHT, 0x40D587, 4, FILL_RIGHT.to_bytes(4, "little")),
    ):
        off = va_to_off(data, va)
        out.append((name, va, bytes(data[off:off + n]).hex(), new.hex()))
    # city window (class Child1) style: no caption / frame / system menu, no scroll bars
    va = 0x41F227
    off = va_to_off(data, va)
    out.append(("layout: city child style 44FC0000 -> 44000000", va, bytes(data[off:off + 4]).hex(), "00000044"))
    return out


def _cave_patches(data, va_to_off):
    out = []
    # RLE picture decoder 0x4078D0: when decoding is complete (jbe 0x407B18) go through the row spreader first.
    va = 0x407A57
    off = va_to_off(data, va)
    ins = bytes(data[off:off + 6])
    assert ins[:2] == b"\x0f\x86"
    out.append(("pic decoder: spread rows", va, ins.hex(), (b"\x0f\x86" + _rel32(va + 6, CAVE_VA)).hex()))
    # 0x4080B6: malloc(0x25D00) picture buffer (640x242) -> bigger
    va = 0x4080B6
    off = va_to_off(data, va)
    ins = bytes(data[off:off + 5])
    assert ins == b"\x68\x00\x5d\x02\x00"
    out.append(("pic buffer size", va, ins.hex(), (b"\x68" + _le32(WIDTH * HEIGHT)).hex()))
    # Raw 640x480 screens (.pl8: empire, forum, backgrnd, rat_fron, logo1/2) are read contiguously into a
    # back buffer by read_file 0x4241D8; route those reads through read_spread (CAVE_VA+0x500).
    for va in (0x46269C, 0x47B23C, 0x47B277):
        off = va_to_off(data, va)
        ins = bytes(data[off:off + 5])
        assert ins[0] == 0xE8 and va + 5 + struct.unpack("<i", ins[1:])[0] == 0x4241D8, hex(va)
        out.append(("raw screen read: spread rows", va, ins.hex(), (b"\xe8" + _rel32(va + 5, CAVE_VA + 0x500)).hex()))
    # 0x47B220 reads rows * screen_width bytes: the file has 640 per row whatever the buffer stride is.
    va = 0x47B228
    off = va_to_off(data, va)
    ins = bytes(data[off:off + 5])
    assert ins == b"\xa1\x80\x91\x50\x00"
    out.append(("raw screen read: 640 bytes per file row", va, ins.hex(), (b"\xb8" + _le32(640)).hex()))
    return out


def _pm_clamp_patches(data, va_to_off):
    out = []
    for va, ln, old, new in PM_CLAMPS:
        off = va_to_off(data, va)
        ins = bytes(data[off:off + ln])
        if ln == 7:
            if ins[:2] != b"\x83\x3d" or ins[6] != old:
                raise SystemExit(f"{va:#x}: unexpected pm clamp {ins.hex()}")
            n = ins[:6] + bytes([new])
        else:
            if ins[:2] not in (b"\x81\x3d", b"\xc7\x05") or int.from_bytes(ins[6:], "little") != old:
                raise SystemExit(f"{va:#x}: unexpected pm clamp {ins.hex()}")
            n = ins[:6] + _le32(new)
        out.append(("wide:pm clamp", va, ins.hex(), n.hex()))
    return out


def widescreen_patches(data, va_to_off):
    out = []
    for va, ln, kind in list(SITES) + EXTRA_SITES:
        off = va_to_off(data, va)
        ins = bytes(data[off:off + ln])
        if kind == 'W':
            new = _replace_imm(ins, 0x280, WIDTH, hex(va))
        elif kind == 'H':
            new = _replace_imm(ins, 0x1E0, HEIGHT, hex(va))
        elif kind == 'W2':
            new = _replace_imm(ins, 0x500, 2 * WIDTH, hex(va))
        elif kind == 'CW':
            new = _replace_imm(ins, 0x258, WIN_W, hex(va))
        elif kind == 'CH':
            new = _replace_imm(ins, 0x1DC, WIN_H, hex(va))
        elif kind == 'W1':
            new = _replace_imm(ins, 0x27F, WIDTH - 1, hex(va))
        elif kind == 'H1':
            new = _replace_imm(ins, 0x1DF, HEIGHT - 1, hex(va))
        elif kind == 'WH':
            new = _replace_imm(ins, 0x4B000, WIDTH * HEIGHT, hex(va))
        elif kind in ('S7', 'S9'):
            base = 7 if kind == 'S7' else 9
            if ln != 3 or ins[0] != 0xC1 or ins[2] != base:
                raise SystemExit(f"{va:#x}: not shl r,{base}: {ins.hex()}")
            new = ins[:2] + bytes([base + K])
        else:
            raise SystemExit(kind)
        out.append((f"wide:{kind}", va, ins.hex(), new.hex()))
    out += _unrolled_patches(data, va_to_off)
    out += _skip_patches(data, va_to_off)
    out += _cave_patches(data, va_to_off)
    out += _pm_clamp_patches(data, va_to_off)
    # bitmap header: biHeight = -480 (top-down) -> -HEIGHT
    va = 0x406144
    off = va_to_off(data, va)
    ins = bytes(data[off:off + 10])
    out.append(("wide:bmp height", va, ins.hex(), _replace_imm(ins, -480, -HEIGHT, "bmp height").hex()))
    return out
