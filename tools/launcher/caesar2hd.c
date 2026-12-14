/* Caesar2HD.exe - runs CAESAR2.EXE with the primary display temporarily switched to a
 * resolution that suits a 1995 game, then puts the desktop back the way it was.
 *
 * The mode change uses CDS_FULLSCREEN, so Windows treats it as temporary: it is never
 * written to the registry and Windows restores the normal mode when this process ends,
 * even if the game crashes.
 *
 * Settings (optional) in Caesar2HD.ini next to this exe:
 *   [Display]
 *   Width=1280        ; 0 = don't change the display mode at all
 *   Height=720
 *   [Game]
 *   Wide=1            ; default: run CAESAR2_WIDE.EXE (city view fills the window, WASD scrolls)
 *                     ; Wide=0 runs the standard-size CAESAR2.EXE instead
 * With no ini, the launcher keeps the desktop resolution when c2hd.dll (which enlarges the game
 * to the desktop itself) is installed; otherwise it picks 1280x720 on a 16:9 screen, else
 * 1024x768, keeping the current refresh rate where the display supports it.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

static BOOL find_mode(DWORD w, DWORD h, DWORD hz, DEVMODEA *out)
{
    DEVMODEA dm;
    BOOL found = FALSE;
    DWORD i;
    for (i = 0;; i++) {
        ZeroMemory(&dm, sizeof dm);
        dm.dmSize = sizeof dm;
        if (!EnumDisplaySettingsA(NULL, i, &dm)) break;
        if (dm.dmPelsWidth != w || dm.dmPelsHeight != h || dm.dmBitsPerPel != 32) continue;
        if (!found || dm.dmDisplayFrequency == hz ||
            (out->dmDisplayFrequency != hz && dm.dmDisplayFrequency > out->dmDisplayFrequency)) {
            *out = dm;
            found = TRUE;
        }
    }
    return found;
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    char dir[MAX_PATH], exe[MAX_PATH], ini[MAX_PATH], msg[512];
    char *slash;
    DEVMODEA cur, want;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD w, h;
    BOOL changed = FALSE;

    (void)inst; (void)prev; (void)cmd; (void)show;

    GetModuleFileNameA(NULL, dir, MAX_PATH);
    slash = strrchr(dir, '\\');
    if (slash) *slash = 0;
    _snprintf(ini, MAX_PATH, "%s\\Caesar2HD.ini", dir);
    _snprintf(exe, MAX_PATH, "%s\\%s", dir,
              GetPrivateProfileIntA("Game", "Wide", 1, ini) ? "CAESAR2_WIDE.EXE" : "CAESAR2.EXE");
    if (GetFileAttributesA(exe) == INVALID_FILE_ATTRIBUTES)   /* no wide build installed: fall back */
        _snprintf(exe, MAX_PATH, "%s\\CAESAR2.EXE", dir);

    ZeroMemory(&cur, sizeof cur);
    cur.dmSize = sizeof cur;
    EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &cur);

    /* default: with the display layer (c2hd.dll) the game itself enlarges everything to the
     * desktop resolution, so leave the display alone; without it 1280x720 on wide screens,
     * 1024x768 otherwise */
    _snprintf(msg, sizeof msg, "%s\\c2hd.dll", dir);
    if (GetFileAttributesA(msg) != INVALID_FILE_ATTRIBUTES) { w = 0; h = 0; }
    else if (cur.dmPelsWidth * 3 > cur.dmPelsHeight * 4 + cur.dmPelsHeight / 10) { w = 1280; h = 720; }
    else { w = 1024; h = 768; }
    w = GetPrivateProfileIntA("Display", "Width", (INT)w, ini);
    h = GetPrivateProfileIntA("Display", "Height", (INT)h, ini);

    if (w && h && (w != cur.dmPelsWidth || h != cur.dmPelsHeight)) {
        if (find_mode(w, h, cur.dmDisplayFrequency, &want)) {
            want.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFREQUENCY;
            changed = ChangeDisplaySettingsA(&want, CDS_FULLSCREEN) == DISP_CHANGE_SUCCESSFUL;
        }
        if (!changed) {
            _snprintf(msg, sizeof msg,
                      "Your display doesn't offer %lux%lu, so Caesar II will run at the current "
                      "desktop resolution. Set Width/Height in Caesar2HD.ini to another mode.", w, h);
            MessageBoxA(NULL, msg, "Caesar II", MB_OK | MB_ICONINFORMATION);
        }
    }

    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(exe, NULL, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
        if (changed) ChangeDisplaySettingsA(NULL, 0);
        _snprintf(msg, sizeof msg, "Couldn't start %s (error %lu).", exe, GetLastError());
        MessageBoxA(NULL, msg, "Caesar II", MB_OK | MB_ICONERROR);
        return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (changed) ChangeDisplaySettingsA(NULL, 0);
    return 0;
}
