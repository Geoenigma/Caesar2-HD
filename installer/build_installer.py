#!/usr/bin/env python
"""Build dist\\Caesar2-HD-Setup.exe, the one-file installer.

    python installer\\build_installer.py ["1.4 alpha - the Forum and women in the streets"]

Needs only Windows (its .NET Framework 4 has the C# compiler) and a normal 64-bit Python 3: a small
copy of that Python goes into the installer to run this project's own scripts on the player's PC.
The installer holds no part of the original game.
"""
import glob
import io
import os
import py_compile
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
CSC = os.path.join(os.environ["WINDIR"], "Microsoft.NET", "Framework64", "v4.0.30319", "csc.exe")
SHEETS = ["CITYFIXT", "HOUSES1", "BUILD1A", "BUILD1B", "BUILD1C", "BUILD1D", "BUILD1F", "CITYTOP1", "LTLMEN1B", "PEOPLE"]
SCRIPTS = ["patches/patch_exe.py", "patches/widescreen.py", "patches/_cave_table.py", "patches/_sites_table.py",
           "patches/_skip_table.py", "patches/_unroll_table.py", "tools/tune_speed.py", "tools/export_buildings.py",
           "tools/export_manual_assets.py", "tools/make_manual_images.py", "tools/hd/make_info.py"]
NO_LIB = {"test", "tkinter", "idlelib", "turtledemo", "ensurepip", "lib2to3", "venv", "pydoc_data", "site-packages",
          "__pycache__", "unittest", "asyncio", "multiprocessing", "sqlite3", "ctypes", "curses", "dbm", "xml", "xmlrpc",
          "wsgiref", "http", "email", "concurrent", "_pyrepl", "compression", "turtle.py", "sysconfig", "pathlib", "json",
          "tomllib", "zoneinfo", "urllib", "logging", "profiling", "pydoc.py", "doctest.py", "msilib"}


def python_lib():
    """The standard library as a zip of compiled files."""
    lib, buf = os.path.join(sys.base_prefix, "Lib"), io.BytesIO()
    with zipfile.ZipFile(buf, "w", zipfile.ZIP_STORED) as z, tempfile.TemporaryDirectory() as t:
        pyc = os.path.join(t, "m.pyc")
        for top in sorted(os.listdir(lib)):
            if top in NO_LIB or not (top.endswith(".py") or os.path.isdir(os.path.join(lib, top))):
                continue
            files = [os.path.join(lib, top)] if top.endswith(".py") else sorted(glob.glob(os.path.join(lib, top, "**", "*.py"), recursive=True))
            for f in files:
                rel = os.path.relpath(f, lib).replace("\\", "/")
                py_compile.compile(f, pyc, dfile=rel, doraise=True, invalidation_mode=py_compile.PycInvalidationMode.UNCHECKED_HASH)
                z.writestr(zipfile.ZipInfo(rel + "c"), open(pyc, "rb").read())
    return buf.getvalue()


def payload(path):
    names = set()
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        def add(src, dst):
            names.add(dst)
            z.write(os.path.join(ROOT, src), dst)

        def tree(src, dst, skip=()):
            base = os.path.join(ROOT, src)
            for d, dirs, files in os.walk(base):
                if d == base:
                    dirs[:] = [x for x in dirs if x not in skip]
                for f in sorted(files):
                    rel = os.path.relpath(os.path.join(d, f), base).replace("\\", "/")
                    add(os.path.join(src, rel), dst + "/" + rel)

        # goes into the game folder
        add("tools/hd/c2hd.dll", "game/c2hd.dll")
        add("tools/hd/c2hd.ini", "game/c2hd.ini")
        add("tools/launcher/Caesar2HD.exe", "game/Caesar2HD.exe")
        for exe in ("CAESAR2.EXE", "CAESAR2_WIDE.EXE"):
            add("tools/hd/c2hd.manifest", "game/%s.manifest" % exe)
        tree("HD/Backgrounds", "game/backgrounds")
        for f in ("forum_Background.jpg", "forum_Map.png"):      # the Forum's picture and who in it opens which page
            add("AssetExport/hd/FORUM/" + f, "game/backgrounds/" + f)
        for s in SHEETS + ["ui"]:
            for f in sorted(glob.glob(os.path.join(ROOT, "AssetExport", "hd", s, "*.png"))):
                add(f, "game/%s/%s" % ("art/ui" if s == "ui" else "hd/" + s, os.path.basename(f)))
        add("AssetExport/hd/crowds.txt", "game/hd/crowds.txt")          # people standing about on buildings
        tree("AssetExport/hd/INDUSTRY", "game/hd/INDUSTRY")            # a building of its own per industry type
        for f in sorted(glob.glob(os.path.join(ROOT, "art", "toolbox", "*.png"))):
            add(f, "game/art/toolbox/" + os.path.basename(f))
        for f in sorted(glob.glob(os.path.join(ROOT, "Manual", "*.*"))):
            add(f, "game/Manual/" + os.path.basename(f))
        tree("Manual/img/shots", "game/Manual/img/shots")
        add("LICENSE", "game/LICENSE.txt")
        # used while installing, then deleted
        for s in SCRIPTS:
            add(s, s)
        tree("Manual/src", "Manual/src")
        py = sys.base_prefix
        dll = "python%d%d" % sys.version_info[:2]
        for f in ("python.exe", dll + ".dll", "vcruntime140.dll", "LICENSE.txt"):
            z.write(os.path.join(py, f), "python/" + f)
        z.writestr("python/%s.zip" % dll, python_lib())
        z.writestr("python/%s._pth" % dll, "%s.zip\n.\n" % dll)
    return names


def csc(out, kind, sources, resources, info):
    cmd = [CSC, "/nologo", "/target:winexe", "/platform:anycpu", "/optimize+", "/utf8output", "/codepage:65001", "/out:" + out,
           "/win32icon:" + os.path.join(HERE, "c2hd.ico"), "/win32manifest:" + os.path.join(HERE, "app.manifest"),
           "/r:System.IO.Compression.dll"] + (["/define:" + kind] if kind else [])
    cmd += ["/resource:%s,%s" % (p, n) for n, p in resources.items()] + [os.path.join(HERE, s) for s in sources] + [info]
    r = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8")
    if r.returncode:
        sys.exit(r.stdout + r.stderr)


def main():
    version = sys.argv[1] if len(sys.argv) > 1 else "1.4 alpha - the Forum and women in the streets"
    number = version.split()[0]
    dist = os.path.join(ROOT, "dist")
    os.makedirs(dist, exist_ok=True)
    out = os.path.join(dist, "Caesar2-HD-Setup.exe")
    with tempfile.TemporaryDirectory() as t:
        info = os.path.join(t, "info.cs")
        with open(info, "w", encoding="utf-8") as f:
            f.write("using System.Reflection;\n[assembly: AssemblyTitle(\"Caesar II HD Setup\")]\n[assembly: AssemblyProduct(\"Caesar II HD\")]\n"
                    "[assembly: AssemblyVersion(\"%s.0.0\")]\n[assembly: AssemblyInformationalVersion(\"%s\")]\n" % (number, version))
        pay = os.path.join(t, "payload.zip")
        names = payload(pay)
        un = os.path.join(t, "Uninstall.exe")
        csc(un, "", ["Uninstall.cs", "Disc.cs", "Engine.cs"], {}, info)
        csc(out, "", ["Setup.cs", "Disc.cs", "Engine.cs"],
            {"payload.zip": pay, "Uninstall.exe": un, "banner.jpg": os.path.join(HERE, "banner.jpg"), "eagle.png": os.path.join(ROOT, "AssetExport/hd/ui/eagle_spqr.png")}, info)
    print("%s  %.1f MB, %d project files" % (out, os.path.getsize(out) / 1e6, len(names)))


if __name__ == "__main__":
    main()
