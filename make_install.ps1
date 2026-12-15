# Builds a no-CD, Windows 10/11-ready Caesar II (Win95 v1.01) install from the CD image.
# Usage:  powershell -ExecutionPolicy Bypass -File make_install.ps1 [-Iso <path>] [-Dest <folder>]
# The ISO is mounted read-only and never modified.
param(
    [string]$Iso  = $(foreach ($p in "$PSScriptRoot\CAESAR2.ISO", "$PSScriptRoot\..\CAESAR2.ISO") { if (Test-Path $p) { (Resolve-Path $p).Path; break } }),
    [string]$Dest = "$PSScriptRoot\Game"
)
$ErrorActionPreference = 'Stop'
if (-not $Iso -or -not (Test-Path $Iso)) { throw "Put an image of your own Caesar II CD next to this script as CAESAR2.ISO, or pass -Iso <path>." }
$Iso = (Resolve-Path $Iso).Path

$img = Mount-DiskImage -ImagePath $Iso -Access ReadOnly -PassThru
try {
    $cd = (($img | Get-Volume).DriveLetter) + ':'

    $exe = Get-FileHash "$cd\C2WIN95\HD\CAESAR2.EXE" -Algorithm SHA256
    if ($exe.Hash -ne 'AF6401537C103290BF5CDBD205621F01C4D88F0A25C28584FD7C70E19F84DD01') {
        throw "Unexpected CAESAR2.EXE ($($exe.Hash)); this script was written for Win95 v1.01 (1997-02-28)."
    }

    # 1. Game folder = the CD's HD tree. With no caesar2.ini the game's CD drive stays
    #    empty, so its CD test opens plain "cd.dat" and media paths resolve to
    #    "C2Win95\<Pl8|Raw|Smk|data>\..." relative to the game folder.
    New-Item -ItemType Directory -Force "$Dest\C2Win95", "$Dest\data" | Out-Null
    Copy-Item "$cd\C2WIN95\HD\*" $Dest -Recurse -Force
    foreach ($d in 'DATA', 'PL8', 'RAW', 'SMK') { Copy-Item "$cd\C2WIN95\$d" "$Dest\C2Win95\$d" -Recurse -Force }
    Copy-Item "$cd\C2WIN95\SAVE" "$Dest\SAVE" -Recurse -Force
    Copy-Item "$cd\CD.DAT" "$Dest\CD.DAT" -Force

    # 2. The installer put these in data\; the exe fopen()s them there with no fallback
    #    (gError 8 = data\c2_start.dat missing; a missing data\ntexts.txt crashes at 0x426E86).
    Copy-Item "$Dest\C2_START.DAT", "$Dest\NTEXTS.TXT" "$Dest\data\" -Force
    #    The Toolbox art (data\parts_%d.lbm, sprintf'd at 0x408114, no CD fallback) and the
    #    Forum / Rating / Empire screens (data\forum.lbm, rating.lbm, empire2.lbm, ...) are also
    #    opened from data\; without them the Toolbox is a black, unclickable panel.
    Copy-Item "$Dest\C2Win95\DATA\*.LBM", "$Dest\C2Win95\DATA\*.PAL" "$Dest\data\" -Force
    (Get-Item "$Dest\data\C2_START.DAT").IsReadOnly = $false
    #    data\c2_start.dat also holds the speed tables (ms per simulation/scroll step). The
    #    shipped 0 ms at 100% runs a game year in ~0.3 s on a modern CPU; retune them.
    python -I "$PSScriptRoot\tools\tune_speed.py" "$Dest\data\C2_START.DAT" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "tune_speed.py failed" }

    # 3. WinG 1.0 WING32.DLL, with its "must live in the system directory" check removed:
    #    file offset 0xA55 (VA 0x20001655) jne -> nop nop after lstrcmpA(sysdir, own dir).
    $tmp = Join-Path ([IO.Path]::GetTempPath()) ("wing_" + [guid]::NewGuid())
    New-Item -ItemType Directory $tmp | Out-Null
    & "$env:SystemRoot\System32\expand.exe" "$cd\System\WING\WING32.DL_" "$tmp\WING32.DLL" | Out-Null
    $b = [IO.File]::ReadAllBytes("$tmp\WING32.DLL")
    if ($b[0xA55] -ne 0x75 -or $b[0xA56] -ne 0x11) { throw "WING32.DLL is not the expected WinG 1.0 build" }
    $b[0xA55] = 0x90; $b[0xA56] = 0x90
    [IO.File]::WriteAllBytes("$Dest\WING32.DLL", $b)
    Remove-Item $tmp -Recurse -Force

    Get-ChildItem $Dest -Recurse -File | ForEach-Object { $_.IsReadOnly = $false }

    # 4. CAESAR2.EXE patches (patches\patch_exe.py verifies every original byte first):
    #    skip the "more than 256 colours, continue?" prompt.
    python -I "$PSScriptRoot\patches\patch_exe.py" "$cd\C2WIN95\HD\CAESAR2.EXE" "$Dest\CAESAR2.EXE"
    if ($LASTEXITCODE -ne 0) { throw "patch_exe.py failed" }
    # Experimental bigger-city-view build (see README): CAESAR2_WIDE.EXE next to the normal exe.
    python -I "$PSScriptRoot\patches\patch_exe.py" "$cd\C2WIN95\HD\CAESAR2.EXE" "$Dest\CAESAR2_WIDE.EXE" --widescreen
    if ($LASTEXITCODE -ne 0) { throw "patch_exe.py --widescreen failed" }

    # 5. Launcher: starts CAESAR2_WIDE.EXE; changes the display mode only without c2hd.dll (or if Caesar2HD.ini asks).
    Copy-Item "$PSScriptRoot\tools\launcher\Caesar2HD.exe" $Dest -Force

    # 6. Modern display layer (tools\hd\c2hd.c): both exes load c2hd.dll if it is present.  It
    #    runs the game on a virtual screen enlarged to the desktop in 32-bit colour, puts modern full-colour backgrounds
    #    behind them (HD\Backgrounds\*.jpg -> backgrounds\), and gives every window a modern frame;
    #    the .manifest files switch the dialogs to themed Windows controls.  Delete c2hd.dll and
    #    the two .manifest files to get the original look back.
    Copy-Item "$PSScriptRoot\tools\hd\c2hd.dll" $Dest -Force
    foreach ($exe in 'CAESAR2.EXE', 'CAESAR2_WIDE.EXE') {
        Copy-Item "$PSScriptRoot\tools\hd\c2hd.manifest" "$Dest\$exe.manifest" -Force
    }
    New-Item -ItemType Directory -Force "$Dest\backgrounds" | Out-Null
    if (Test-Path "$PSScriptRoot\HD\Backgrounds") {
        Copy-Item "$PSScriptRoot\HD\Backgrounds\*" "$Dest\backgrounds\" -Force
    }
    # the Forum: the picture, and the map of who in it stands for which page (README 27)
    foreach ($f in 'forum_Background.jpg', 'forum_Map.png') {
        if (Test-Path "$PSScriptRoot\AssetExport\hd\FORUM\$f") { Copy-Item "$PSScriptRoot\AssetExport\hd\FORUM\$f" "$Dest\backgrounds\" -Force }
    }
    if (-not (Test-Path "$Dest\c2hd.ini")) { Copy-Item "$PSScriptRoot\tools\hd\c2hd.ini" "$Dest\c2hd.ini" }
    # HD city sprites ([Style] HDSprites=1 in c2hd.ini): terrain, house, public building and people pictures, one per
    # sprite number, drawn at every zoom level (design\city_hd_sprites.md).
    foreach ($s in 'CITYFIXT', 'HOUSES1', 'BUILD1A', 'BUILD1B', 'BUILD1C', 'BUILD1D', 'BUILD1F', 'CITYTOP1', 'LTLMEN1B', 'PEOPLE') {
        if (Test-Path "$PSScriptRoot\AssetExport\hd\$s") {
            New-Item -ItemType Directory -Force "$Dest\hd\$s" | Out-Null
            Copy-Item "$PSScriptRoot\AssetExport\hd\$s\*.png" "$Dest\hd\$s\" -Force
        }
    }

    # people standing about on buildings (c2hd [Style] Bustle; AssetExport\hd\gen\crowds\make_spots.py) and the
    # industry buildings, one per type and fill ([Style] IndustryArt; AssetExport\hd\gen\industry)
    if (Test-Path "$PSScriptRoot\AssetExport\hd\crowds.txt") { Copy-Item "$PSScriptRoot\AssetExport\hd\crowds.txt" "$Dest\hd\" -Force }
    if (Test-Path "$PSScriptRoot\AssetExport\hd\INDUSTRY") { Copy-Item "$PSScriptRoot\AssetExport\hd\INDUSTRY" "$Dest\hd\" -Recurse -Force }

    #    The marble and gold interface pictures (imperial.cpp): art\ui, and art\toolbox for single tiles.
    if (Test-Path "$PSScriptRoot\AssetExport\hd\ui") {
        New-Item -ItemType Directory -Force "$Dest\art\ui" | Out-Null
        Copy-Item "$PSScriptRoot\AssetExport\hd\ui\*.png" "$Dest\art\ui\" -Force
    }
    if (Test-Path "$PSScriptRoot\art\toolbox") {
        New-Item -ItemType Directory -Force "$Dest\art\toolbox" | Out-Null
        Copy-Item "$PSScriptRoot\art\toolbox\*.png" "$Dest\art\toolbox\" -Force
    }

    # 7. The HTML manual (Manual\, built by tools\build_manual.py) and c2info.txt for c2hd.dll's
    #    help panel: the Query window's Help / Tips / History buttons show the building's manual
    #    entry and the game's own C2.HLP text there, since Windows 11 has no WinHelp.
    #    Its pictures are the game's own, so a fresh copy of this project does not hold them: they
    #    are exported here from the game files installed above.
    if (-not (Test-Path "$PSScriptRoot\Manual\img\illus")) {
        $work = Join-Path ([IO.Path]::GetTempPath()) ("c2man_" + [guid]::NewGuid())
        python -I "$PSScriptRoot\tools\export_buildings.py" $Dest "$work\BuildingExport" --zooms 0 | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "export_buildings.py failed" }
        python -I "$PSScriptRoot\tools\export_manual_assets.py" $Dest "$work\AssetExport" | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "export_manual_assets.py failed" }
        python -I "$PSScriptRoot\tools\make_manual_images.py" $work | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "make_manual_images.py failed" }
        Copy-Item "$work\Manual\img\*" "$PSScriptRoot\Manual\img\" -Recurse -Force
        Remove-Item $work -Recurse -Force
    }
    New-Item -ItemType Directory -Force "$Dest\Manual" | Out-Null
    Copy-Item "$PSScriptRoot\Manual\*" "$Dest\Manual\" -Recurse -Force -Exclude 'src'
    python -I "$PSScriptRoot\tools\hd\make_info.py" "$Dest\C2Win95\DATA\C2.HLP" "$PSScriptRoot\Manual" "$Dest\c2info.txt"
    if ($LASTEXITCODE -ne 0) { throw "make_info.py failed" }

    "Installed to $Dest  ->  run $Dest\Caesar2HD.exe (or CAESAR2.EXE at desktop resolution)"
}
finally {
    Dismount-DiskImage -ImagePath $Iso | Out-Null
}
