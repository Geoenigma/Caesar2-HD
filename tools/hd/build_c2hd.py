"""Build tools/hd/c2hd.dll (32-bit, static CRT) from c2hd.c with Visual Studio 2022.
Dev-time only; the built DLL is kept next to the source so installing needs just Python/PowerShell."""
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
VCVARS = r"C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat"

d = tempfile.mkdtemp()
bat = os.path.join(d, "b.bat")
src = os.path.join(HERE, "c2hd.c")
src2 = os.path.join(HERE, "imperial.cpp")
src3 = os.path.join(HERE, "hdsprites.c")
src4 = os.path.join(HERE, "zoom.c")
src5 = os.path.join(HERE, "crowd.c")
src6 = os.path.join(HERE, "water.c")
# extra arguments are cl defines for a test build, e.g. /DC2HD_TEST -> c2hd_test.dll (never installed)
defs = " ".join(sys.argv[1:])
out = os.path.join(HERE, "c2hd_test.dll" if defs else "c2hd.dll")
open(bat, "w").write("\r\n".join([
    f'@call "{VCVARS}" >nul',
    f'@cd /d "{d}"',
    f'cl /nologo /O2 /MT /W3 /LD /EHsc /D_CRT_SECURE_NO_WARNINGS {defs} "{src}" "{src2}" "{src3}" "{src4}" "{src5}" "{src6}" /Fe:c2hd.dll /link /nologo /DYNAMICBASE /NXCOMPAT || exit /b 1',
    f'copy /y c2hd.dll "{out}" >nul',
]) + "\r\n")
r = subprocess.run(["cmd", "/c", bat], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
print(r.stdout)
sys.exit(r.returncode)
