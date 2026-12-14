"""Apply byte patches to Caesar II for Win95 v1.01 (CAESAR2.EXE, sha256 af6401...dd01).

usage: python -I patch_exe.py <original CAESAR2.EXE> <output CAESAR2.EXE> [--widescreen]

Every patch states the bytes it expects; the script refuses to write anything if one
doesn't match, so it can only ever produce the intended file from the intended input.
"""
import hashlib
import sys

ORIGINAL_SHA256 = "af6401537c103290bf5cdbd205621f01c4d88f0a25c28584fd7c70e19f84dd01"

# (name, virtual address, expected original bytes, replacement bytes)
PATCHES_BASE = [
    # 0x41E6F0 checks GetDeviceCaps(BITSPIXEL). Above 8 bpp it asks "continue in the current
    # display mode?" with MessageBoxA(0, text, caption, MB_YESNO|MB_ICONQUESTION) and goes on
    # only on IDYES.  Replace the call with: add esp,16 (drop the 4 stdcall args); push 6; pop eax.
    ("skip 256-colour prompt", 0x41E7F3, "ff1564e65600", "83c4106a0658"),
    # Ratings screen: once any rating is above 0 the screen manager (0x49FB1F, mode 0x0A)
    # calls 0x49EA71, which loads the DOS-era data\rating.pal into the palette buffer 523CB0
    # and applies it.  Every Win95 picture on that screen (rat_fron.pl8 and the column
    # sprites in rat_back.pl8) is drawn in rat_back.256 colours, so the city turned to
    # garbage and the columns magenta.  Load rat_back.256 (also 768 raw bytes) instead.
    ("ratings palette", 0x4DE51C, "646174615c726174696e672e70616c00", "7261745f6261636b2e32353600000000"),
]


def va_to_off(pe: bytes, va: int) -> int:
    e_lfanew = int.from_bytes(pe[0x3C:0x40], "little")
    nsec = int.from_bytes(pe[e_lfanew + 6:e_lfanew + 8], "little")
    opt_size = int.from_bytes(pe[e_lfanew + 20:e_lfanew + 22], "little")
    base = int.from_bytes(pe[e_lfanew + 24 + 28:e_lfanew + 24 + 32], "little")
    sec = e_lfanew + 24 + opt_size
    rva = va - base
    for i in range(nsec):
        s = sec + 40 * i
        vaddr = int.from_bytes(pe[s + 12:s + 16], "little")
        vsize = int.from_bytes(pe[s + 8:s + 12], "little")
        raw = int.from_bytes(pe[s + 20:s + 24], "little")
        rawsize = int.from_bytes(pe[s + 16:s + 20], "little")
        if vaddr <= rva < vaddr + max(vsize, rawsize):
            if rva - vaddr >= rawsize:
                raise ValueError(f"VA {va:#x} is not backed by file data")
            return raw + rva - vaddr
    raise ValueError(f"VA {va:#x} is outside every section")


def apply(pe: bytearray, patches) -> None:
    for name, va, old, new in patches:
        old_b, new_b = bytes.fromhex(old), bytes.fromhex(new)
        assert len(old_b) == len(new_b), name
        off = va_to_off(pe, va)
        have = bytes(pe[off:off + len(old_b)])
        if have != old_b:
            raise SystemExit(f"refusing: {name} at {va:#x}: expected {old}, found {have.hex()}")
        pe[off:off + len(new_b)] = new_b
        print(f"  {va:#010x}  {name}")


def main() -> None:
    src, dst = sys.argv[1], sys.argv[2]
    data = bytearray(open(src, "rb").read())
    if hashlib.sha256(data).hexdigest() != ORIGINAL_SHA256:
        raise SystemExit("input is not the original CAESAR2.EXE v1.01")
    patches = list(PATCHES_BASE)
    import os
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # -I drops the script dir
    import widescreen
    # every build gets the ".wide" code section (WASD/arrow scrolling lives there); --widescreen adds the rest
    data = bytearray(widescreen.add_cave_section(bytes(data)))
    patches += widescreen.keyboard_patches(bytes(data), va_to_off)
    if "--widescreen" in sys.argv[3:]:
        patches += widescreen.widescreen_patches(bytes(data), va_to_off)
        patches += widescreen.fill_patches(bytes(data), va_to_off)
    apply(data, patches)
    open(dst, "wb").write(data)
    print(f"wrote {dst}  sha256 {hashlib.sha256(data).hexdigest()}  ({len(patches)} patches)")


if __name__ == "__main__":
    main()
