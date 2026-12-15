/* c2hd.dll - modern display layer for Caesar II Win95 v1.01 (CAESAR2.EXE / CAESAR2_WIDE.EXE).
 *
 * Loaded by the patched exe at start-up, before it reads the screen size (cave routine c2hd_early,
 * see tools/wide/cave.asm).  Without this DLL the game runs exactly as before.
 *
 *  1. Modern resolution.  The game is given a smaller "logical" screen (by default the largest
 *     that is still at least 1280x720 for CAESAR2_WIDE.EXE, 800x600 for CAESAR2.EXE) and every
 *     window is made Scale times larger on the real screen: 1.5x on 1920x1080, 2x on 2560x1440,
 *     3x on 3840x2160.  All coordinates the game sees (window and client rectangles, mouse
 *     positions, system metrics) are logical; c2hd converts them at the API boundary.  The game
 *     draws its pictures into 8-bit WinG buffers at logical size; c2hd enlarges every copy to the
 *     screen in 32-bit colour with a sharp-bilinear filter (crisp pixels, no shimmer at
 *     fractional factors).  Windows' own dialogs, menus and text stay native and sharp.
 *  2. Full-screen-art dialogs (the Forum and the screens shown inside it: Ratings, advisers ...)
 *     are 620x380 pictures; the dialog is enlarged by the same factor (or, with the layer off, by
 *     an integer factor that fits the monitor).
 *  3. Replacement backgrounds in full colour and full resolution: on the Ratings screen every
 *     pixel that still shows the original background (data\rating.lbm) is taken from a modern
 *     picture (JPG/PNG/BMP via WIC) instead, scaled straight from its native size.
 *  4. Modern window frames (DWM: rounded corners, coloured title bar) and Segoe UI in dialogs.
 *  5. Water overlay on the city view: O toggles a translucent tint over every tile (Water Supply,
 *     Pipe Access, Both, and houses with no water), read live from the game's city map, with
 *     buildings and people still shown and the game fully playable underneath.
 *  6. Coverage overlay: while a building is being placed in the city, the tiles it will reach are
 *     shaded in gold under the pointer (in bands where its effect weakens with distance), the
 *     same reach of the buildings already standing in blue, and tiles where it holds houses back
 *     hatched in red.  The rules are the game's own (evolver.c flag_range / flag_range3).
 *  7. Help panel: the Query panel's Help, Tips and History buttons (and every other WinHelp call)
 *     open an in-game panel instead of WinHelp, which Windows 11 no longer has: the building's
 *     entry from the HTML manual (picture, cost, size, jobs, reach, the house levels that need it)
 *     and the original help, tips and history text of C2.HLP, from c2info.txt (make_info.py).
 *  8. HD city sprites ([Style] HDSprites=1): the city's terrain (CITYFIXT) and people (LTLMEN1B)
 *     re-drawn at screen resolution from the HD art in hd\, for every zoom level, in the game's
 *     own drawing order (hdsprites.c, design\city_hd_sprites.md).
 *
 * Settings: c2hd.ini next to the exe (all optional)
 *   [Display]   Scale=auto           ; auto | 1 (off) | any factor >= 1, e.g. 1.5, 2
 *               MinWidth=1280 MinHeight=720   ; auto: smallest logical screen (wide exe;
 *                                             ; 800 x 600 for CAESAR2.EXE)
 *               Filter=sharp         ; sharp | smooth | nearest
 *   [Backgrounds] Ratings=backgrounds\ratings_Background.jpg   ; empty = keep the original
 *                 RatingsAlignX=50   RatingsAlignY=50            ; crop anchor in percent
 *                 Forum=backgrounds\forum_Background.jpg         ; the Forum's hall, buttons drawn on it (forum.inc);
 *                                                                ; empty = the game's own Forum
 *                 ForumMap=backgrounds\forum_Map.png             ; which figure is which page
 *   [Window]    Theme=imperial       ; imperial | dark | off
 *   [Overlay]   Key=O                ; water overlay toggle key (letter or digit; empty = none)
 *               Water=0              ; 1 = start with the overlay on
 *               Coverage=1           ; coverage overlay while placing (0 = off)
 *               CoverKey=V           ; toggles it
 *   [Help]      Panel=1              ; 0 = hand Help to WinHelp as before
 *   [Debug]    LogFiles=0           ; 1 failed file opens, 2 + dialogs, 3 + drawing census
 *               Break=               ; int3 probes (hex addresses) that log registers
 *
 * Addresses are fixed: the exe has no relocations and is always mapped at 0x400000.
 */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <intrin.h>
#include <wincodec.h>
#include <dwmapi.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <commctrl.h>
#include "imperial.h"
#include "hdsprites.h"
#include "zoom.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")

/* ---- game addresses (CAESAR2.EXE v1.01) ------------------------------------------------------ */
#define IAT_PatBlt            0x56E4A8
#define IAT_GetDeviceCaps     0x56E4AC
#define IAT_TextOutA          0x56E4CC
#define IAT_FindFirstFileA    0x56E51C
#define IAT_CreateFileA       0x56E520
#define IAT_GetWindowRect     0x56E650
#define IAT_SetWindowPos      0x56E658
#define IAT_GetClientRect     0x56E660
#define IAT_ClientToScreen    0x56E684
#define IAT_ScreenToClient    0x56E694
#define IAT_WinHelpA          0x56E6A4
#define IAT_TrackPopupMenu    0x56E6B0
#define IAT_GetCursorPos      0x56E6D0
#define IAT_SetScrollRange    0x56E6BC
#define IAT_DrawTextA         0x56E6D4
#define IAT_GetOpenFileNameA  0x56E770
#define IAT_GetSaveFileNameA  0x56E774
#define IAT_DialogBoxParamA   0x56E6D8
#define IAT_SetCursorPos      0x56E6F8
#define IAT_FillRect          0x56E718
#define IAT_CreateWindowExA   0x56E71C
#define IAT_InvalidateRect    0x56E734
#define IAT_GetSystemMetrics  0x56E738
#define IAT_BeginPaint        0x56E744
#define IAT_DefWindowProcA    0x56E754
#define IAT_PeekMessageA      0x56E758
#define IAT_WinGStretchBlt    0x56E83C
#define IAT_WinGBitBlt        0x56E840
#define IAT_SmackBufferBlit   0x56E798     /* SMACKW32 ordinal 1, cdecl */
#define GAME_RGBQUADS         0x5243E0   /* 256 RGBQUADs, kept by 0x4066C3 / 0x406866 */

#define PIC_W   620         /* Forum dialog picture: 620 x 380 */
#define PIC_H   380
#define RAT_BG_H 257        /* Ratings: rows 0..256 are the city picture, panels below */

static HINSTANCE g_inst;
static HMODULE g_game;
static char g_dir[MAX_PATH];            /* game directory, with trailing backslash */
static char g_ini[MAX_PATH];
static double g_s = 1.0;                /* real pixels per logical pixel (1 = layer off) */
static int  g_filter = 1;               /* 0 nearest, 1 sharp bilinear, 2 bilinear */
static int  g_theme;                    /* 0 off, 1 dark, 2 imperial */
static int  g_log_files;
static HHOOK g_hook, g_hook2, g_hook_cbt;
static HWND g_info_wnd;                 /* the help panel (help panel section) */

static void log_line(const char *fmt, ...)
{
    char p[MAX_PATH], buf[512];
    va_list ap;
    FILE *f;
    va_start(ap, fmt);
    _vsnprintf(buf, sizeof buf - 1, fmt, ap);
    buf[sizeof buf - 1] = 0;
    va_end(ap);
    _snprintf(p, sizeof p, "%sc2hd.log", g_dir);
    f = fopen(p, "a");
    if (f) { fprintf(f, "%s\n", buf); fclose(f); }
}

static void census(const char *api, HDC dc);

/* ---- real APIs ----------------------------------------------------------------------------------- */
typedef BOOL (WINAPI *WinGBitBlt_t)(HDC, int, int, int, int, HDC, int, int);
typedef BOOL (WINAPI *WinGStretchBlt_t)(HDC, int, int, int, int, HDC, int, int, int, int);
typedef BOOL (WINAPI *ScreenToClient_t)(HWND, LPPOINT);
typedef BOOL (WINAPI *GetClientRect_t)(HWND, LPRECT);
static WinGBitBlt_t     real_WinGBitBlt;
static WinGStretchBlt_t real_WinGStretchBlt;
static ScreenToClient_t real_ScreenToClient;
static GetClientRect_t  real_GetClientRect;
static BOOL (WINAPI *real_GetWindowRect)(HWND, LPRECT);
static BOOL (WINAPI *real_SetWindowPos)(HWND, HWND, int, int, int, int, UINT);
static BOOL (WINAPI *real_ClientToScreen)(HWND, LPPOINT);
static BOOL (WINAPI *real_GetCursorPos)(LPPOINT);
static BOOL (WINAPI *real_SetScrollRange)(HWND, int, int, int, BOOL);
static BOOL (WINAPI *real_SetCursorPos)(int, int);
static BOOL (WINAPI *real_TrackPopupMenu)(HMENU, UINT, int, int, int, HWND, const RECT *);
static BOOL (WINAPI *real_InvalidateRect)(HWND, const RECT *, BOOL);
static HDC  (WINAPI *real_BeginPaint)(HWND, LPPAINTSTRUCT);
static int  (WINAPI *real_GetSystemMetrics)(int);
static HWND (WINAPI *real_CreateWindowExA)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
static INT_PTR (WINAPI *real_DialogBoxParamA)(HINSTANCE, LPCSTR, HWND, DLGPROC, LPARAM);
static LRESULT (WINAPI *real_DefWindowProcA)(HWND, UINT, WPARAM, LPARAM);
static BOOL (WINAPI *real_PeekMessageA)(LPMSG, HWND, UINT, UINT, UINT);
static int  (WINAPI *real_FillRect)(HDC, const RECT *, HBRUSH);
static int  (WINAPI *real_DrawTextA)(HDC, LPCSTR, int, LPRECT, UINT);
static BOOL (WINAPI *real_PatBlt)(HDC, int, int, int, int, DWORD);
static BOOL (WINAPI *real_TextOutA)(HDC, int, int, LPCSTR, int);
static int  (WINAPI *real_GetDeviceCaps)(HDC, int);

/* ---- scaled picture dialogs -------------------------------------------------------------------- */
#define MAXDLG 8
typedef struct { HWND hwnd; WNDPROC old; double f; int sw, sh; DWORD *store; int have, forum, page; } Scaled;  /* store: sw x sh; forum: see forum.inc */
static Scaled g_dlg[MAXDLG];

static Scaled *find_scaled(HWND h)
{
    int i;
    if (!h) return NULL;
    for (i = 0; i < MAXDLG; i++) if (g_dlg[i].hwnd == h) return &g_dlg[i];
    return NULL;
}

/* ---- logical <-> real --------------------------------------------------------------------------
 * real = ceil(logical * f), logical = floor(real / f): exact inverses on the pixel grid, so a
 * point the game got from us maps back to the same real pixel, and adjacent rectangles tile. */
static int L2R(int v, double f) { return f == 1.0 ? v : (int)ceil(v * f - 1e-9); }
static int R2L(int v, double f) { return f == 1.0 ? v : (int)floor(v / f + 1e-9); }

/* ---- dialogs in the imperial skin: enlarged by k on top of g_s (see skin_attach) ---------------- */
#define MAXSKIN 8
typedef struct {
    HWND hwnd; WNDPROC old; double k; float u;
    int top, side, bottom;               /* the drawn frame */
    int ncw, nch;                        /* the Windows frame it replaced (real) */
    int has_close, close_state, sizing;
    HDC bg_dc; HBITMAP bg_bmp, bg_old; HBRUSH bg_brush; int bw, bh; unsigned sig;
    struct ImpTableTag *tab;             /* a ruled table drawn under the controls (Merchant), or NULL */
} Skin;
static Skin g_skin[MAXSKIN];
static void merch_rows(Skin *s);
#define WM_C2HD_MERCH (WM_APP + 0x2C2)   /* the Merchant: lay the rows out again */
static int g_nskin;   /* skins in use */

static Skin *find_skin(HWND h)
{
    int i;
    if (!h) return NULL;
    for (i = 0; i < MAXSKIN; i++) if (g_skin[i].hwnd == h) return &g_skin[i];
    return NULL;
}

/* factor for a window's client area */
static double cf(HWND h)
{
    Scaled *sd = find_scaled(h);
    Skin *sk;
    if (sd) return sd->f;
    /* the dialog and its controls (the game draws charts into some of them, sized by their logical
       client: that stays what it was) */
    if (g_nskin && (GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) {   /* an icon cell with a scale of its own (Merchant) */
        INT_PTR cell = (INT_PTR)GetPropA(h, "c2hd.f");
        if (cell > 0) return cell / 100.0;
    }
    if (g_nskin && ((sk = find_skin(h)) != NULL ||
                    ((GetWindowLongA(h, GWL_STYLE) & WS_CHILD) && (sk = find_skin(GetParent(h))) != NULL)))
        return g_s * sk->k;
    return g_s;
}
/* factor for a window's position and outer size: its parent's client, or the screen */
static double pf(HWND h)
{
    if (h && (GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) return cf(GetParent(h));
    return g_s;
}

/* ---- Ratings background ----------------------------------------------------------------------- */
static unsigned char *g_rat_ref;        /* 640 x 466 indices of data\rating.lbm (NULL = not available) */
static int g_rat_tried;
static DWORD *g_rat_img;                /* replacement picture scaled to g_rat_w x g_rat_h */
static int g_rat_w, g_rat_h;
static int g_rat_failed;

/* data\rating.lbm: IFF "PBM " with ByteRun1 BODY, 640 x 466 */
static unsigned char *load_lbm(const char *rel, int *w, int *h)
{
    char p[MAX_PATH];
    FILE *f;
    long n;
    unsigned char *d, *out = NULL, *body = NULL;
    long i, blen = 0;
    int comp = 0;
    _snprintf(p, sizeof p, "%s%s", g_dir, rel);
    f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    d = (unsigned char *)malloc(n);
    if (!d || fread(d, 1, n, f) != (size_t)n) { fclose(f); free(d); return NULL; }
    fclose(f);
    *w = *h = 0;
    for (i = 12; i + 8 <= n;) {
        long len = ((long)d[i + 4] << 24) | (d[i + 5] << 16) | (d[i + 6] << 8) | d[i + 7];
        if (!memcmp(d + i, "BMHD", 4)) {
            *w = (d[i + 8] << 8) | d[i + 9]; *h = (d[i + 10] << 8) | d[i + 11]; comp = d[i + 8 + 10];
        } else if (!memcmp(d + i, "BODY", 4)) { body = d + i + 8; blen = len; }
        i += 8 + len + (len & 1);
    }
    if (body && *w > 0 && *h > 0) {
        long need = (long)*w * *h, o = 0, j = 0;
        out = (unsigned char *)calloc(need, 1);
        if (!comp) memcpy(out, body, blen < need ? blen : need);
        else while (out && o < need && j < blen) {
            int c = body[j++];
            if (c < 128) { int k = c + 1; while (k-- && o < need && j < blen) out[o++] = body[j++]; }
            else if (c > 128) { int k = 257 - c; unsigned char v = body[j++]; while (k-- && o < need) out[o++] = v; }
        }
    }
    free(d);
    return out;
}

/* Load the replacement picture with WIC, crop it to the target aspect around the anchor and scale it
 * (high-quality cubic) straight to tw x th, 32-bit BGRX. */
static DWORD *load_picture(const char *path, int tw, int th, int ax, int ay)
{
    WCHAR wp[MAX_PATH];
    IWICImagingFactory *fac = NULL;
    IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *frm = NULL;
    IWICBitmapClipper *clip = NULL;
    IWICBitmapScaler *scl = NULL;
    IWICFormatConverter *cnv = NULL;
    DWORD *px = NULL;
    UINT w, h;
    WICRect rc;
    HRESULT hr;

    MultiByteToWideChar(CP_ACP, 0, path, -1, wp, MAX_PATH);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&fac);
    if (FAILED(hr)) { log_line("WIC factory failed %08lx", hr); return NULL; }
    hr = IWICImagingFactory_CreateDecoderFromFilename(fac, wp, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec);
    if (FAILED(hr)) { log_line("cannot open %s (%08lx)", path, hr); goto done; }
    if (FAILED(IWICBitmapDecoder_GetFrame(dec, 0, &frm))) goto done;
    IWICBitmapFrameDecode_GetSize(frm, &w, &h);
    /* cover: largest rectangle of the target aspect inside the picture */
    if ((double)w / h > (double)tw / th) { rc.Height = h; rc.Width = (INT)((double)h * tw / th + 0.5); }
    else { rc.Width = w; rc.Height = (INT)((double)w * th / tw + 0.5); }
    if (rc.Width > (INT)w) rc.Width = w;
    if (rc.Height > (INT)h) rc.Height = h;
    rc.X = (INT)((w - rc.Width) * ax / 100);
    rc.Y = (INT)((h - rc.Height) * ay / 100);
    if (FAILED(IWICImagingFactory_CreateBitmapClipper(fac, &clip))) goto done;
    if (FAILED(IWICBitmapClipper_Initialize(clip, (IWICBitmapSource *)frm, &rc))) goto done;
    if (FAILED(IWICImagingFactory_CreateBitmapScaler(fac, &scl))) goto done;
    if (FAILED(IWICBitmapScaler_Initialize(scl, (IWICBitmapSource *)clip, tw, th, WICBitmapInterpolationModeHighQualityCubic)) &&
        FAILED(IWICBitmapScaler_Initialize(scl, (IWICBitmapSource *)clip, tw, th, WICBitmapInterpolationModeFant))) goto done;
    if (FAILED(IWICImagingFactory_CreateFormatConverter(fac, &cnv))) goto done;
    if (FAILED(IWICFormatConverter_Initialize(cnv, (IWICBitmapSource *)scl, &GUID_WICPixelFormat32bppBGR,
                                              WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom))) goto done;
    px = (DWORD *)malloc((size_t)tw * th * 4);
    if (px && FAILED(IWICFormatConverter_CopyPixels(cnv, NULL, tw * 4, tw * th * 4, (BYTE *)px))) { free(px); px = NULL; }
    if (px) log_line("picture %s: %ux%u, crop %d,%d %dx%d -> %dx%d", path, w, h, rc.X, rc.Y, rc.Width, rc.Height, tw, th);
done:
    if (cnv) IWICFormatConverter_Release(cnv);
    if (scl) IWICBitmapScaler_Release(scl);
    if (clip) IWICBitmapClipper_Release(clip);
    if (frm) IWICBitmapFrameDecode_Release(frm);
    if (dec) IWICBitmapDecoder_Release(dec);
    if (fac) IWICImagingFactory_Release(fac);
    return px;
}

/* the replacement picture at tw x th (the enlarged picture area of the dialog) */
static int ratings_ready(int tw, int th)
{
    char rel[MAX_PATH], path[MAX_PATH];
    int w, h, ax, ay;
    if (!g_rat_tried) {
        g_rat_tried = 1;
        g_rat_ref = load_lbm("data\\rating.lbm", &w, &h);
        if (g_rat_ref && (w != 640 || h < RAT_BG_H)) { free(g_rat_ref); g_rat_ref = NULL; }
        if (!g_rat_ref) log_line("data\\rating.lbm not usable; ratings background stays original");
    }
    if (!g_rat_ref || g_rat_failed) return 0;
    if (g_rat_img && g_rat_w == tw && g_rat_h == th) return 1;
    free(g_rat_img); g_rat_img = NULL; g_rat_w = g_rat_h = 0;
    GetPrivateProfileStringA("Backgrounds", "Ratings", "backgrounds\\ratings_Background.jpg", rel, sizeof rel, g_ini);
    if (!rel[0]) { g_rat_failed = 1; return 0; }
    if (rel[1] == ':' || rel[0] == '\\') lstrcpynA(path, rel, sizeof path);
    else _snprintf(path, sizeof path, "%s%s", g_dir, rel);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) { log_line("no ratings background at %s", path); g_rat_failed = 1; return 0; }
    ax = GetPrivateProfileIntA("Backgrounds", "RatingsAlignX", 50, g_ini);
    ay = GetPrivateProfileIntA("Backgrounds", "RatingsAlignY", 50, g_ini);
    g_rat_img = load_picture(path, tw, th, ax < 0 ? 0 : ax > 100 ? 100 : ax, ay < 0 ? 0 : ay > 100 ? 100 : ay);
    if (!g_rat_img) { g_rat_failed = 1; return 0; }
    g_rat_w = tw; g_rat_h = th;
    return 1;
}

/* Is this buffer showing the Ratings screen?  Its city picture is data\rating.lbm verbatim apart
 * from the columns, so sample the picture area. */
static int is_ratings(const unsigned char *bits, int stride, int bh)
{
    int y, x, hit = 0, tot = 0;
    if (!g_rat_ref || bh < RAT_BG_H + 8) return 0;
    for (y = 2; y < RAT_BG_H; y += 9)
        for (x = 3; x < PIC_W; x += 11) { tot++; hit += bits[y * stride + x] == g_rat_ref[y * 640 + x]; }
    /* the panel strip below the picture must match too */
    for (x = 3; x < PIC_W; x += 7) { tot++; hit += bits[262 * stride + x] == g_rat_ref[262 * 640 + x]; }
    return hit * 100 >= tot * 55;
}

/* ---- the scaled blit ---------------------------------------------------------------------------- */
static DWORD *g_out;
static size_t g_out_cap;
static int *g_tab;                      /* per output column / row: i0, i1, weight */
static size_t g_tab_cap;

/* last full-picture blit to a not-yet-scaled window, to redraw it once it is enlarged */
static HWND g_last_hwnd;
static HDC g_last_src;
static int g_last_sx, g_last_sy;

/* For output pixels o0 .. o0+n-1 (real) of a copy whose logical destination starts at d0 and
 * whose source starts at s0 (sn pixels): the two source taps and the weight (0..256) of the second. */
static void axis_at(int *t, int o0, int n, double f, double off, int s0, int sn);
static void axis(int *t, int o0, int n, double f, int d0, int s0, int sn) { axis_at(t, o0, n, f, s0 - d0, s0, sn); }
/* output position o0 + k shows source position (o0 + k + 1/2) / f + off */
static void axis_at(int *t, int o0, int n, double f, double off, int s0, int sn)
{
    int k, lo = s0, hi = s0 + sn - 1;
    int pres = f < 1.0 ? 1 : (int)floor(f + 1e-9);
    double region = 0.5 - 0.5 / pres;
    for (k = 0; k < n; k++) {
        double texel = (o0 + k + 0.5) / f + off, fl = floor(texel), fr = texel - fl, p, wt;
        int i0, i1, w;
        if (g_filter == 0) {
            i0 = (int)fl;
            if (i0 < lo) i0 = lo; if (i0 > hi) i0 = hi;
            t[3 * k] = t[3 * k + 1] = i0; t[3 * k + 2] = 0;
            continue;
        }
        if (g_filter == 1) {                 /* sharp: bilinear over an integer-prescaled image */
            double cd = fr - 0.5, c = cd < -region ? -region : cd > region ? region : cd;
            fr = (cd - c) * pres + 0.5;
        }
        p = fl + fr - 0.5;
        i0 = (int)floor(p); wt = p - i0; i1 = i0 + 1;
        w = (int)(wt * 256 + 0.5);
        if (i0 < lo) i0 = lo; if (i0 > hi) i0 = hi;
        if (i1 < lo) i1 = lo; if (i1 > hi) i1 = hi;
        if (w >= 256) { i0 = i1; w = 0; }
        if (w <= 0 || i0 == i1) { i1 = i0; w = 0; }
        t[3 * k] = i0; t[3 * k + 1] = i1; t[3 * k + 2] = w;
    }
}

static DWORD lerp(DWORD a, DWORD b, int w)
{
    DWORD rb, g;
    if (!w) return a;
    rb = (((a & 0xFF00FF) * (256 - w) + (b & 0xFF00FF) * w) >> 8) & 0xFF00FF;
    g = (((a & 0x00FF00) * (256 - w) + (b & 0x00FF00) * w) >> 8) & 0x00FF00;
    return rb | g;
}

/* ---- Toolbox: the art is 162 x 418, the window is stretched to the status bar ----------------------
 * Fill the space under the art with an empty carved panel in the Toolbox's own marble colours, so
 * the column ends like the relief panel above it instead of in black. */
static HWND g_tb_wnd;
static int g_dock_l, g_dock_t;          /* the strips kept free at the main window's left and top now (real pixels) */
static void dock_toggle(void);

static int is_toolbox(HWND w)
{
    char cls[16];
    if (w == g_tb_wnd) return 1;
    if (!GetClassNameA(w, cls, sizeof cls) || strcmp(cls, "Child3")) return 0;
    g_tb_wnd = w;
    return 1;
}

/* The panel is designed in the Toolbox's teal; the game recolours everything through the palette
 * (grey while the Forum is open), so follow what its bottom edge (designed 48,128,104) shows now. */
static int g_tint_grey;                 /* 1: the palette is grey now */
static double g_tint[3] = { 1, 1, 1 };  /* per channel factor (r, g, b) */

static void set_tint(DWORD edge)
{
    int r = (edge >> 16) & 255, g = (edge >> 8) & 255, b = edge & 255;
    int mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    g_tint_grey = mx - mn < 16;
    if (g_tint_grey) g_tint[0] = g_tint[1] = g_tint[2] = (0.299 * r + 0.587 * g + 0.114 * b) / (0.299 * 48 + 0.587 * 128 + 0.114 * 104);
    else { g_tint[0] = r / 48.0; g_tint[1] = g / 128.0; g_tint[2] = b / 104.0; }
}

static DWORD rgbx(int r, int g, int b, int n)
{
    if (g_tint_grey) r = g = b = (int)((0.299 * r + 0.587 * g + 0.114 * b) * g_tint[0] + 0.5);
    else { r = (int)(r * g_tint[0] + 0.5); g = (int)(g * g_tint[1] + 0.5); b = (int)(b * g_tint[2] + 0.5); }
    r += n; g += n; b += n;
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    return ((DWORD)r << 16) | ((DWORD)g << 8) | (DWORD)b;
}

static int marble(int x, int y)          /* soft value noise, -6..+6 */
{
    int cx = x >> 3, cy = y >> 3, fx = x & 7, fy = y & 7, k[4], i;
    for (i = 0; i < 4; i++) {
        unsigned v = (unsigned)(cx + (i & 1)) * 73856093u ^ (unsigned)(cy + (i >> 1)) * 19349663u;
        v ^= v >> 13; v *= 0x5bd1e995u; v ^= v >> 15;
        k[i] = (int)(v % 13) - 6;
    }
    return ((k[0] * (8 - fx) + k[1] * fx) * (8 - fy) + (k[2] * (8 - fx) + k[3] * fx) * fy) / 64;
}

static void toolbox_fill(HDC dc, HWND wnd, double f, int art_h)
{
    RECT rc;
    int W, H, top, ph, x, y, m, b;
    DWORD *px;
    BITMAPINFO bi;
    if (!real_GetClientRect(wnd, &rc)) return;
    W = rc.right; H = rc.bottom; top = L2R(art_h, f); ph = H - top;
    if (W <= 0 || ph < 4) return;
    px = (DWORD *)malloc((size_t)W * ph * 4);
    if (!px) return;
    m = L2R(4, f);                         /* marble frame around the recess */
    b = f < 1.5 ? 1 : (int)(f + 0.5);      /* bevel width */
    for (y = 0; y < ph; y++)
        for (x = 0; x < W; x++) {
            int n = marble(x, y + top), in = x >= m && x < W - m && y >= m && y < ph - m;
            DWORD c;
            if (x < b) c = rgbx(48, 128, 104, 0);                           /* outer light edge, as above */
            else if (x < 2 * b) c = rgbx(24, 84, 68, n);
            else if (x >= W - b || y >= ph - b) c = rgbx(0, 30, 23, 0);     /* outer shadow */
            else if (!in) c = rgbx(10, 72, 63, n);                          /* marble frame */
            else if (y < m + b || x < m + b) c = rgbx(0, 30, 23, n / 2);    /* recess: dark top / left */
            else if (y >= ph - m - b || x >= W - m - b) c = rgbx(48, 128, 104, n / 2);   /* light bottom / right */
            else c = rgbx(0, 46 - (y * 14) / ph, 38 - (y * 12) / ph, n);     /* recess floor, darker downwards */
            px[(size_t)y * W + x] = c;
        }
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = W;
    bi.bmiHeader.biHeight = -ph;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    SetDIBitsToDevice(dc, 0, top, W, ph, 0, 0, 0, ph, px, &bi, DIB_RGB_COLORS);
    free(px);
}

static BOOL WINAPI scaled_blit(HDC dst, int dx, int dy, int w, int h, HDC src, int sx, int sy);
static int cell_hd(HWND c, HDC dst, HDC src, int sx, int sy, int w, int h);

/* ---- water overlay on the city view ----------------------------------------------------------- */
/* The city view is drawn into the main back buffer as a staggered grid of diamonds (show_citymap_base,
 * 0x476C14): row r of the visible pseudo-map lies at y = start_y + r*half_h, its cells at
 * x = start_x + i*w (even rows) or start_x - w/2 + i*w (odd rows, which begin with a half cell), each
 * cell a diamond w wide and 2*half_h high.  pseudo_map[pm_y + r][pm_x + i] is the cell's byte offset
 * into city_map (20-byte cells) or >= 0x0FFF0000 off the map.  The colours follow the game's own Water
 * report (get_water_ov_image, 0x47D5C5): cell byte +0x0D bits 0-1 = water supply (fountains, wells),
 * bit 2 = pipe access (reservoirs); aqueducts, reservoirs and terrain water are left alone. */
#define G_MAP_MODE      0x4D3030   /* byte: 0 city, 1 province, 2 battle */
#define G_OVERLAYS_ON   0x55106C   /* int: 1 while the game's own report overlay is held */
#define G_BACKBUF       0x4F2F44   /* unsigned char *: the back buffer the map is drawn into */
#define G_PM_X          0x52C244
#define G_PM_Y          0x52C24C
#define G_PM_START_X    0x52C1AC
#define G_PM_START_Y    0x52C294
#define G_PM_COLS       0x558390   /* visible columns */
#define G_PM_ROWS       0x54CC30   /* visible rows */
#define G_PM_W          0x52C128   /* diamond width: 60 / 28 / 12 */
#define G_PM_HALF_H     0x54B6F8   /* half the diamond height: 15 / 7 / 3 */
#define G_PSEUDO_MAP    0x55B3E0   /* int [161][81] */
#define G_CITY_MAP      0x52C2E0
#define PM_ROWS_ALL     161
#define PM_COLS_ALL     81

static int g_water;                     /* overlay on (toggled with g_water_key) */
static int g_water_key = 'O';
static HWND g_city_wnd;                 /* window the map was last copied to */
static DWORD g_water_tick;

typedef struct {
    double x0, y0, w, hh;               /* centre of cell (0, 0) and the diamond size, buffer pixels */
    double vx0, vy0, vx1, vy1;          /* the part of the buffer that shows the map */
    int px, py;
    const int *pm;
    const unsigned char *city;
} WaterView;

static const DWORD g_water_rgb[5] = { 0, 0x2F7BFF, 0x14D2B4, 0x9B5CFF, 0xF0442E };
static const int g_water_alpha[5] = { 0, 120, 120, 135, 95 };   /* of 256 */
static const char *const g_water_name[5] = { "", "Water Supply", "Pipe Access", "Both", "House, no water" };

/* the visible part of the city map in the back buffer (0 = this copy is not the city view) */
static int map_view(WaterView *v, const unsigned char *bits)
{
    int cols, rows, w, hh;
    if (*(volatile BYTE *)G_MAP_MODE != 0 || *(volatile int *)G_OVERLAYS_ON == 1) return 0;
    if (!bits || bits != *(unsigned char *const volatile *)G_BACKBUF) return 0;
    w = *(volatile int *)G_PM_W; hh = *(volatile int *)G_PM_HALF_H;
    cols = *(volatile int *)G_PM_COLS; rows = *(volatile int *)G_PM_ROWS;
    if (w < 4 || w > 128 || hh < 1 || hh > 64 || cols < 1 || cols > PM_COLS_ALL || rows < 1 || rows > 400) return 0;
    v->w = w; v->hh = hh;
    v->vx0 = *(volatile int *)G_PM_START_X;
    v->vy0 = *(volatile int *)G_PM_START_Y + hh;
    v->vx1 = v->vx0 + (double)cols * w;
    v->vy1 = v->vy0 + (double)rows * hh;
    v->x0 = v->vx0 + w / 2.0;
    v->y0 = v->vy0;
    v->px = *(volatile int *)G_PM_X; v->py = *(volatile int *)G_PM_Y;
    v->pm = (const int *)G_PSEUDO_MAP;
    v->city = (const unsigned char *)G_CITY_MAP;
    return 1;
}
#define water_view(v, bits) (g_water && map_view(v, bits))

/* A buffer point (x, y) with a = (x - x0) / w, b = (y - y0) / (2 half_h) lies in the diamond
 * S = floor(b + a + 1/2), T = floor(b - a + 1/2): pseudo-map row S + T, column (S - T) / 2 (odd rows
 * start half a cell to the left).  Class of that cell: 0 none, 1..4 = g_water_rgb. */
static int water_cell(const WaterView *v, int S, int T)
{
    int r = S + T, d = S - T, i = (r & 1) ? (d + 1) / 2 : d / 2, row = v->py + r, col = v->px + i;
    unsigned int ptr;
    const unsigned char *c;
    if (row < 0 || row >= PM_ROWS_ALL || col < 0 || col >= PM_COLS_ALL) return 0;
    ptr = (unsigned int)v->pm[row * PM_COLS_ALL + col];
    if (ptr >= 0x0FFF0000u || ptr > 80u * 80u * 20u - 20u) return 0;
    c = v->city + ptr;
    if ((c[1] & 0xC0) || (c[0] >= 0xD7 && c[0] <= 0xDE)) return 0;     /* aqueduct, reservoir, water */
    if ((c[13] & 3) && (c[13] & 4)) return 3;
    if (c[13] & 3) return 1;
    if (c[13] & 4) return 2;
    if (c[0] >= 0x82 && c[0] <= 0xA1) return 4;                     /* a house (act_house1 .. ) */
    return 0;
}

/* tint one output row: o[0..ow) shows buffer x = bx0 + X * step at buffer row by.  Along a row the
 * cell only changes where S steps up (a = S + 1/2 - b) or T steps down (a = b + 1/2 - T), so the row
 * is walked in runs of one cell each. */
static void water_row(const WaterView *v, DWORD *o, int ow, double bx0, double step, double by)
{
    int X = 0, X1, S, T, cls;
    double b, a, nxt;
    if (by < v->vy0 || by >= v->vy1) return;
    b = (by - v->y0) / (2 * v->hh);
    if (bx0 < v->vx0) X = (int)ceil((v->vx0 - bx0) / step);
    while (X < ow) {
        double bx = bx0 + X * step;
        if (bx >= v->vx1) break;
        a = (bx - v->x0) / v->w;
        S = (int)floor(b + a + 0.5); T = (int)floor(b - a + 0.5);
        nxt = S + 0.5 - b;
        if (b + 0.5 - T < nxt) nxt = b + 0.5 - T;
        nxt = v->x0 + nxt * v->w;
        if (nxt > v->vx1) nxt = v->vx1;
        X1 = (int)ceil((nxt - bx0) / step);
        if (X1 <= X) X1 = X + 1;
        if (X1 > ow) X1 = ow;
        if ((cls = water_cell(v, S, T)) != 0) {
            DWORD t = g_water_rgb[cls];
            int al = g_water_alpha[cls], na = 256 - al;
            int tr = (t >> 16 & 255) * al, tg = (t >> 8 & 255) * al, tb = (t & 255) * al;
            for (; X < X1; X++) {
                DWORD c = o[X];
                o[X] = (((c >> 16 & 255) * na + tr) >> 8 << 16) | (((c >> 8 & 255) * na + tg) >> 8 << 8) |
                       (((c & 255) * na + tb) >> 8);
            }
        }
        X = X1;
    }
}

/* the key, in real pixels at the top left of the city window */
static void water_legend(HDC dc, double f)
{
    HFONT font, old;
    HBRUSH br;
    RECT r, box;
    int i, lh, sw, pad, x, y, wmax = 0;
    SIZE sz;
    lh = (int)(15 * f + 0.5); sw = (int)(10 * f + 0.5); pad = (int)(5 * f + 0.5);
    font = CreateFontA(-(int)(11 * f + 0.5), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                       CLEARTYPE_QUALITY, 0, "Segoe UI");
    old = (HFONT)SelectObject(dc, font);
    for (i = 1; i < 5; i++) {
        GetTextExtentPoint32A(dc, g_water_name[i], (int)strlen(g_water_name[i]), &sz);
        if (sz.cx > wmax) wmax = sz.cx;
    }
    GetTextExtentPoint32A(dc, "Water (O)", 9, &sz);
    if (sz.cx > wmax) wmax = sz.cx;
    x = pad * 2; y = pad * 2;
    SetRect(&box, x, y, x + pad * 3 + sw + wmax + pad, y + pad * 2 + lh * 5);
    br = CreateSolidBrush(RGB(24, 22, 18));
    FillRect(dc, &box, br);
    DeleteObject(br);
    br = CreateSolidBrush(RGB(176, 150, 96));
    FrameRect(dc, &box, br);
    DeleteObject(br);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(236, 220, 180));
    real_TextOutA(dc, x + pad, y + pad, "Water (O)", 9);
    SetTextColor(dc, RGB(224, 224, 224));
    for (i = 1; i < 5; i++) {
        int ty = y + pad + lh * i;
        DWORD t = g_water_rgb[i];
        SetRect(&r, x + pad, ty + (lh - sw) / 2, x + pad + sw, ty + (lh - sw) / 2 + sw);
        br = CreateSolidBrush(RGB(t >> 16 & 255, t >> 8 & 255, t & 255));
        FillRect(dc, &r, br);
        DeleteObject(br);
        real_TextOutA(dc, x + pad * 2 + sw, ty, g_water_name[i], (int)strlen(g_water_name[i]));
    }
    SelectObject(dc, old);
    DeleteObject(font);
}

static void water_redraw(void)
{
    if (g_city_wnd && IsWindow(g_city_wnd)) real_InvalidateRect(g_city_wnd, NULL, FALSE);
}

/* ---- coverage overlay: the reach of the building being placed -------------------------------- */
/* While a Toolbox building is being placed, every 80 x 80 city tile it would reach is shaded (gold),
 * the same reach of the buildings of its family already standing is shaded blue, and the tiles where
 * the new building would hold houses back are hatched red.  The reach follows the game exactly
 * (evolver.c): flag_range / flag_range3 mark a square of tiles x-r .. x+r+extra around each tile of a
 * building (or only its first tile, activity_a & 15 == 0, with extra = size-1, where the game skips
 * the others), so the reach is always the building's footprint widened by r on every side. */
#define G_PLACING_TYPE  0x550FD4   /* int: Toolbox item being placed (act_prefecture: 0x0E ...) */
#define G_BUILD_SHAPE   0x5510A8   /* int: footprint 0 1x1, 1 2x2, 2 3x3, 3 4x4, 4 two 3x3, 5 two 4x4 */
#define G_PTR_X         0x52C15C   /* int: pointer cell, column of the visible pseudo-map */
#define G_PTR_Y         0x52C1A0   /* int: pointer cell, row of the visible pseudo-map */
#define G_POINTER_MODE  0x519301   /* byte: 4 = Query mode */

enum { CV_NONE, CV_PATROL, CV_TAX, CV_MARKET, CV_NOISE, CV_SCHOOL, CV_THEATRE, CV_ARENA, CV_CIRCUS,
       CV_BATHS, CV_WATER, CV_TEMPLE, CV_WALL };
enum { SP_NONE, SP_BATHS, SP_FOUNTAIN, SP_RESERVOIR, SP_TEMPLE };

/* buildings already standing: kinds lo..hi give bands 3 / 2 / 1 within r[0] / r[1] / r[2] tiles */
typedef struct { BYTE cat, lo, hi, r[3], extra, anchor, special; } CovSrc;
static const CovSrc g_cov_src[] = {
    { CV_PATROL,  0xE3, 0xE3, { 3, 0, 0 }, 0, 0, 0 },            /* praefecture: range_flag 0x30 */
    { CV_PATROL,  0xE4, 0xE4, { 3, 0, 0 }, 0, 0, 0 },            /* barracks */
    { CV_TAX,     0xAE, 0xB1, { 3, 0, 0 }, 0, 0, 0 },            /* forums: range_flag 0x0C */
    { CV_TAX,     0xB2, 0xB5, { 4, 0, 0 }, 0, 0, 0 },
    { CV_TAX,     0xB6, 0xB9, { 5, 0, 0 }, 0, 0, 0 },
    { CV_MARKET,  0xFC, 0xFF, { 3, 0, 0 }, 0, 0, 0 },            /* markets: range_flag 0xC0 */
    { CV_NOISE,   0xFA, 0xFA, { 4, 0, 0 }, 0, 0, 0 },            /* businesses: health 0x20 */
    { CV_SCHOOL,  0xF3, 0xF3, { 0, 6, 0 }, 1, 1, 0 },            /* grammaticus: education 0x10 */
    { CV_SCHOOL,  0xF4, 0xF4, { 8, 0, 0 }, 2, 1, 0 },            /* rhetor: education 0x20 */
    { CV_THEATRE, 0xE5, 0xE5, { 5, 7, 9 }, 1, 1, 0 },            /* entertainment bands */
    { CV_THEATRE, 0xE6, 0xE6, { 7, 9, 11 }, 1, 1, 0 },
    { CV_ARENA,   0xE7, 0xE7, { 5, 7, 9 }, 2, 1, 0 },
    { CV_ARENA,   0xE8, 0xE8, { 7, 9, 11 }, 2, 1, 0 },
    { CV_CIRCUS,  0xE9, 0xEC, { 6, 8, 10 }, 2, 1, 0 },
    { CV_CIRCUS,  0xED, 0xF0, { 8, 10, 12 }, 3, 1, 0 },
    { CV_BATHS,   0xDF, 0xE2, { 0, 0, 0 }, 1, 1, SP_BATHS },     /* reach 5..8 by grade */
    { CV_WATER,   0x1E, 0x51, { 0, 0, 3 }, 0, 0, 0 },            /* rivers: simple water */
    { CV_WATER,   0xD7, 0xDA, { 0, 0, 2 }, 0, 0, 0 },            /* wells: simple water */
    { CV_WATER,   0xDB, 0xDE, { 6, 0, 0 }, 0, 0, SP_FOUNTAIN },  /* fountains: real water if supplied */
    { CV_WATER,   0xBE, 0xBE, { 0, 0, 0 }, 0, 0, SP_RESERVOIR }, /* reservoirs: by pressure */
    { CV_TEMPLE,  0xA2, 0xAD, { 0, 0, 0 }, 0, 0, SP_TEMPLE },    /* land value, by grade */
    { CV_WALL,    0xBF, 0xCA, { 2, 0, 0 }, 0, 0, 0 },            /* walls, towers, gates: health 0x08 */
};
static const BYTE g_temple_r[12] = { 2, 2, 3, 3, 2, 3, 3, 4, 3, 3, 4, 4 };   /* temple_lv_effect */

/* the building under the pointer: reach bands 3 / 2 / 1, and how far it holds houses back */
typedef struct { int placing; BYTE cat, r[3], bad; const char *name, *what, *bad_text; } CovPlace;
static const CovPlace g_cov_place[] = {
    { 0x0E, CV_PATROL,  { 3, 0, 0 }, 2, "Praefecture", "Patrol cover", "Holds back houses of level 17+" },
    { 0x0D, CV_PATROL,  { 3, 0, 0 }, 3, "Barracks", "Patrol cover", "Holds back houses of level 12+" },
    { 0xAE, CV_TAX,     { 3, 0, 0 }, 0, "Aventine forum", "Tax collection", NULL },
    { 0xB2, CV_TAX,     { 4, 0, 0 }, 0, "Janiculan forum", "Tax collection", NULL },
    { 0xB6, CV_TAX,     { 5, 0, 0 }, 0, "Palatine forum", "Tax collection", NULL },
    { 0x0B, CV_TAX,     { 0, 0, 0 }, 0, "Hospital", "Whole city; needs a road in forum reach", NULL },
    { 0x13, CV_TAX,     { 0, 0, 0 }, 0, "Library", "Whole city; needs a road in forum reach", NULL },
    { 0x0F, CV_MARKET,  { 3, 0, 0 }, 2, "Market", "Market access", "Holds back houses of level 20+" },
    { 0x10, CV_NOISE,   { 0, 0, 0 }, 4, "Business", NULL, "Holds back houses of level 13+ within 2, 8+ within 4" },
    { 0x11, CV_SCHOOL,  { 0, 6, 0 }, 0, "Grammaticus", "Grammaticus", NULL },
    { 0x12, CV_SCHOOL,  { 8, 0, 0 }, 0, "Rhetor", "Rhetor", NULL },
    { 0x14, CV_TEMPLE,  { 2, 0, 0 }, 0, "Shrine", "Land value", NULL },
    { 0x15, CV_TEMPLE,  { 2, 0, 0 }, 0, "Temple", "Land value", NULL },
    { 0x16, CV_TEMPLE,  { 3, 0, 0 }, 0, "Basilica", "Land value", NULL },
    { 0x17, CV_THEATRE, { 5, 7, 9 }, 0, "Theater", "Entertainment", NULL },
    { 0x18, CV_THEATRE, { 7, 9, 11 }, 0, "Odeum", "Entertainment", NULL },
    { 0x19, CV_ARENA,   { 5, 7, 9 }, 0, "Arena", "Entertainment", NULL },
    { 0x1A, CV_ARENA,   { 7, 9, 11 }, 0, "Colosseum", "Entertainment", NULL },
    { 0x1B, CV_CIRCUS,  { 6, 8, 10 }, 0, "Circus", "Entertainment", NULL },
    { 0x1C, CV_CIRCUS,  { 8, 10, 12 }, 0, "Circus Maximus", "Entertainment", NULL },
    { 0x0A, CV_BATHS,   { 5, 0, 0 }, 0, "Baths", "Bath cover", NULL },
    { 0x08, CV_WATER,   { 0, 0, 2 }, 0, "Well", "Water", NULL },
    { 0x0C, CV_WATER,   { 6, 0, 0 }, 0, "Fountain", "Water", NULL },
    { 0xBE, CV_WATER,   { 3, 6, 0 }, 0, "Reservoir", "Water (full pressure)", NULL },
    { 0xBF, CV_WALL,    { 0, 0, 0 }, 2, "Tower", NULL, "Holds back houses of level 13+" },
};
/* what bands 3 / 2 / 1 mean, by family (NULL: one band, named by CovPlace.what) */
static const char *cov_band_name(int cat, int band)
{
    static const char *ent[3] = { "1 point", "2 points", "3 points" };
    static const char *water[3] = { "Simple water", "Pipe access", "Real water" };
    static const char *school[3] = { "", "Grammaticus", "Rhetor" };
    if (band < 1 || band > 3) return "";
    if (cat == CV_THEATRE || cat == CV_ARENA || cat == CV_CIRCUS) return ent[band - 1];
    if (cat == CV_WATER) return water[band - 1];
    if (cat == CV_SCHOOL) return school[band - 1];
    return NULL;
}

static int g_cover = 1;                 /* overlay wanted ([Overlay] Coverage, toggled with g_cover_key) */
static int g_cover_key = 'V';
static const CovPlace *g_cov_cur;       /* what the grid shows, NULL = nothing */
static BYTE g_cov[80 * 80];             /* bits 0-1 standing band, 2-3 new band, 4 holds back, 5 footprint */
static DWORD g_cov_sig[10], g_cov_tick;

static void cov_square(int x0, int y0, int x1, int y1, int r, BYTE shift, BYTE band)
{
    int x, y;
    x0 -= r; y0 -= r; x1 += r; y1 += r;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > 79) x1 = 79;
    if (y1 > 79) y1 = 79;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            BYTE *c = &g_cov[y * 80 + x];
            if (shift == 4) *c |= 0x10;
            else if (((*c >> shift) & 3) < band) *c = (BYTE)((*c & ~(3 << shift)) | (band << shift));
        }
}

/* the bands of one reach (r[0] strongest ... r[2] weakest) around a footprint */
static void cov_reach(int x0, int y0, int x1, int y1, const BYTE r[3], BYTE shift)
{
    int b;
    for (b = 2; b >= 0; b--) if (r[b]) cov_square(x0, y0, x1, y1, r[b], shift, (BYTE)(3 - b));
}

static void cov_standing(int cat)
{
    const unsigned char *city = (const unsigned char *)G_CITY_MAP;
    int x, y, i;
    for (y = 0; y < 80; y++)
        for (x = 0; x < 80; x++) {
            const unsigned char *c = city + (y * 80 + x) * 20;
            for (i = 0; i < (int)(sizeof g_cov_src / sizeof *g_cov_src); i++) {
                const CovSrc *s = &g_cov_src[i];
                BYTE r[3];
                if (s->cat != cat || c[0] < s->lo || c[0] > s->hi) continue;
                if (s->anchor && (c[5] & 15)) break;            /* not the first tile, or idle */
                memcpy(r, s->r, 3);
                if (s->special == SP_BATHS) r[0] = (BYTE)(c[0] - 0xDA);
                else if (s->special == SP_FOUNTAIN && !(c[13] & 4)) break;     /* no pipe access */
                else if (s->special == SP_RESERVOIR) {
                    int p = c[10] & 3;
                    if (!p) break;
                    r[0] = (BYTE)p; r[1] = (BYTE)(p + 3);
                } else if (s->special == SP_TEMPLE) r[0] = g_temple_r[c[0] - 0xA2];
                if (s->cat == CV_NOISE) {                                       /* held back, not served */
                    cov_square(x, y, x + s->extra, y + s->extra, r[0], 4, 1);
                    break;
                }
                cov_reach(x, y, x + s->extra, y + s->extra, r, 0);
                break;
            }
        }
}

/* the tiles of the pointer footprint (show_diamond_ptr's pattern) -> city bounding box */
typedef struct { int x0, y0, x1, y1, n; } Box;
static void fp_cell(Box *b, int sx, int sy)
{
    int row = *(volatile int *)G_PM_Y + sy, col = *(volatile int *)G_PM_X + sx, x, y;
    unsigned int ptr;
    if (row < 0 || row >= PM_ROWS_ALL || col < 0 || col >= PM_COLS_ALL) return;
    ptr = (unsigned int)((const int *)G_PSEUDO_MAP)[row * PM_COLS_ALL + col];
    if (ptr >= 0x0FFF0000u || ptr > 80u * 80u * 20u - 20u) return;
    x = (int)(ptr / 20 % 80); y = (int)(ptr / 20 / 80);
    g_cov[y * 80 + x] |= 0x20;
    if (!b->n++) { b->x0 = b->x1 = x; b->y0 = b->y1 = y; return; }
    if (x < b->x0) b->x0 = x;
    if (x > b->x1) b->x1 = x;
    if (y < b->y0) b->y0 = y;
    if (y > b->y1) b->y1 = y;
}
static void fp_square(Box *b, int cx, int cy, int n)
{
    int o = cy & 1;
    fp_cell(b, cx, cy);
    if (n < 2) return;
    fp_cell(b, cx - o, cy + 1); fp_cell(b, cx - o + 1, cy + 1);
    if (n == 2) { fp_cell(b, cx, cy + 2); return; }
    fp_cell(b, cx - 1, cy + 2); fp_cell(b, cx, cy + 2); fp_cell(b, cx + 1, cy + 2);
    if (n == 3) {
        fp_cell(b, cx - o, cy + 3); fp_cell(b, cx - o + 1, cy + 3); fp_cell(b, cx, cy + 4);
        return;
    }
    fp_cell(b, cx - o - 1, cy + 3); fp_cell(b, cx - o, cy + 3); fp_cell(b, cx - o + 1, cy + 3); fp_cell(b, cx - o + 2, cy + 3);
    fp_cell(b, cx - 1, cy + 4); fp_cell(b, cx, cy + 4); fp_cell(b, cx + 1, cy + 4);
    fp_cell(b, cx - o, cy + 5); fp_cell(b, cx - o + 1, cy + 5); fp_cell(b, cx, cy + 6);
}

static void cov_new(const CovPlace *p)
{
    int shape = *(volatile int *)G_BUILD_SHAPE, cx = *(volatile int *)G_PTR_X, cy = *(volatile int *)G_PTR_Y, k;
    Box part[2];
    memset(part, 0, sizeof part);
    if (shape <= 3) fp_square(&part[0], cx, cy, shape + 1);
    else if (shape == 4) { fp_square(&part[0], cx, cy, 3); fp_square(&part[1], cx - ((cy & 1) ? 2 : 1), cy + 3, 3); }
    else { fp_square(&part[0], cx, cy, 4); fp_square(&part[1], cx - 2, cy + 4, 4); }
    for (k = 0; k < 2; k++) {
        Box *b = &part[k];
        if (!b->n) continue;
        cov_reach(b->x0, b->y0, b->x1, b->y1, p->r, 2);
        if (p->bad) cov_square(b->x0, b->y0, b->x1, b->y1, p->bad, 4, 1);
    }
}

/* the building being placed, if the overlay should show now (pointer over the city view) */
static const CovPlace *cov_active(void)
{
    int pt = *(volatile int *)G_PLACING_TYPE, i;
    POINT cur;
    HWND w;
    if (!g_cover || *(volatile BYTE *)G_MAP_MODE != 0 || *(volatile int *)G_OVERLAYS_ON == 1) return NULL;
    if (*(volatile BYTE *)G_POINTER_MODE != 0 || !g_city_wnd || !IsWindowVisible(g_city_wnd)) return NULL;
    for (i = 0; i < (int)(sizeof g_cov_place / sizeof *g_cov_place); i++) if (g_cov_place[i].placing == pt) break;
    if (i == (int)(sizeof g_cov_place / sizeof *g_cov_place)) return NULL;
#ifdef C2HD_TEST
    (void)cur; (void)w;                 /* tests drive the pointer with posted messages */
    return &g_cov_place[i];
#endif
    if (!real_GetCursorPos(&cur) || (w = WindowFromPoint(cur)) == NULL || (w != g_city_wnd && !IsChild(g_city_wnd, w))) return NULL;
    return &g_cov_place[i];
}

/* recompute when anything it depends on changes (and twice a second for the buildings); 1 = redraw */
static int cov_update(void)
{
    const CovPlace *p = cov_active();
    DWORD sig[10], now = GetTickCount();
    sig[0] = (DWORD)(ULONG_PTR)p; sig[1] = *(volatile int *)G_PTR_X; sig[2] = *(volatile int *)G_PTR_Y;
    sig[3] = *(volatile int *)G_PM_X; sig[4] = *(volatile int *)G_PM_Y; sig[5] = *(volatile int *)G_BUILD_SHAPE;
    sig[6] = *(volatile int *)G_PM_W; sig[7] = *(volatile int *)G_PM_COLS; sig[8] = *(volatile int *)G_PM_ROWS;
    sig[9] = p ? ((const int *)G_PSEUDO_MAP)[*(volatile int *)G_PM_Y * PM_COLS_ALL + *(volatile int *)G_PM_X] : 0;
    if (!memcmp(sig, g_cov_sig, sizeof sig) && (!p || now - g_cov_tick < 500)) return 0;
    {
        int changed = memcmp(sig, g_cov_sig, sizeof sig) != 0;
        memcpy(g_cov_sig, sig, sizeof sig);
        g_cov_tick = now;
        if (!p) { if (g_cov_cur) { g_cov_cur = NULL; return 1; } return 0; }
        {
            static BYTE old[80 * 80];
            memcpy(old, g_cov, sizeof old);
            memset(g_cov, 0, sizeof g_cov);
            cov_standing(p->cat);
            cov_new(p);
            changed |= g_cov_cur != p || memcmp(old, g_cov, sizeof old) != 0;
        }
        g_cov_cur = p;
        return changed;
    }
}

static const DWORD g_cov_old_rgb = 0x2F86FF, g_cov_new_rgb = 0xFFC233, g_cov_bad_rgb = 0xE8392B;
static const int g_cov_old_a[4] = { 0, 60, 85, 110 }, g_cov_new_a[4] = { 0, 80, 115, 150 };

static DWORD tint(DWORD c, DWORD t, int al)
{
    int na = 256 - al;
    return (((c >> 16 & 255) * na + (t >> 16 & 255) * al) >> 8 << 16) |
           (((c >> 8 & 255) * na + (t >> 8 & 255) * al) >> 8 << 8) | (((c & 255) * na + (t & 255) * al) >> 8);
}

/* shade one output row (see water_row); yo = the row's y on the window, for the hatching */
static void cover_row(const WaterView *v, DWORD *o, int ow, double bx0, double step, double by, int xo, int yo, double f)
{
    int X = 0, X1, S, T, hw = (int)(3 * f + 0.5), hp = (int)(9 * f + 0.5);
    double b, a, nxt;
    if (by < v->vy0 || by >= v->vy1) return;
    b = (by - v->y0) / (2 * v->hh);
    if (bx0 < v->vx0) X = (int)ceil((v->vx0 - bx0) / step);
    while (X < ow) {
        double bx = bx0 + X * step;
        int r, d, i, row, col;
        unsigned int ptr;
        BYTE g = 0;
        if (bx >= v->vx1) break;
        a = (bx - v->x0) / v->w;
        S = (int)floor(b + a + 0.5); T = (int)floor(b - a + 0.5);
        nxt = S + 0.5 - b;
        if (b + 0.5 - T < nxt) nxt = b + 0.5 - T;
        nxt = v->x0 + nxt * v->w;
        if (nxt > v->vx1) nxt = v->vx1;
        X1 = (int)ceil((nxt - bx0) / step);
        if (X1 <= X) X1 = X + 1;
        if (X1 > ow) X1 = ow;
        r = S + T; d = S - T; i = (r & 1) ? (d + 1) / 2 : d / 2; row = v->py + r; col = v->px + i;
        if (row >= 0 && row < PM_ROWS_ALL && col >= 0 && col < PM_COLS_ALL) {
            ptr = (unsigned int)v->pm[row * PM_COLS_ALL + col];
            if (ptr < 0x0FFF0000u && ptr <= 80u * 80u * 20u - 20u) g = g_cov[ptr / 20];
        }
        if (g) {
            int ob = g & 3, nb = (g >> 2) & 3;
            for (; X < X1; X++) {
                DWORD c = o[X];
                if (ob) c = tint(c, g_cov_old_rgb, g_cov_old_a[ob]);
                if (nb) c = tint(c, g_cov_new_rgb, g_cov_new_a[nb]);
                if ((g & 0x10) && (xo + X + yo) % hp < hw) c = tint(c, g_cov_bad_rgb, (g & 0x20) ? 90 : 150);
                o[X] = c;
            }
        }
        X = X1;
    }
}

/* the key, in real pixels at the top left of the city window (below the water key) */
static void cover_legend(HDC dc, double f, int y, RECT *out)
{
    const CovPlace *p = g_cov_cur;
    char line[8][96];
    int kind[8], band[8], n = 0, i, lh, sw, pad, x, wmax = 0, multi = 0;
    HFONT font, bold, old;
    HBRUSH br;
    RECT r, box;
    SIZE sz;
    if (!p) return;
    for (i = 0; i < 3; i++) if (p->r[i] && cov_band_name(p->cat, 3 - i)) multi = 1;
    _snprintf(line[n], 96, "%s (%c hides)", p->name, g_cover_key ? g_cover_key : ' '); kind[n] = 0; band[n++] = 0;
    for (i = 0; i < 3; i++) {
        if (!p->r[i]) continue;
        if (multi) _snprintf(line[n], 96, "%s within %d tiles", cov_band_name(p->cat, 3 - i), p->r[i]);
        else _snprintf(line[n], 96, "%s within %d tiles", p->what, p->r[i]);
        kind[n] = 1; band[n++] = 3 - i;
    }
    if (!p->r[0] && !p->r[1] && !p->r[2] && p->what) { _snprintf(line[n], 96, "%s", p->what); kind[n] = 3; band[n++] = 0; }
    if (p->cat != CV_NOISE && p->cat != CV_WALL) { _snprintf(line[n], 96, "Already covered"); kind[n] = 2; band[n++] = 3; }
    if (p->bad) {                       /* a text that names its own distances is shown as it is */
        if (strstr(p->bad_text, "within")) _snprintf(line[n], 96, "%s", p->bad_text);
        else _snprintf(line[n], 96, "%s within %d", p->bad_text, p->bad);
        kind[n] = 4; band[n++] = 0;
    }
    for (i = 0; i < n; i++) line[i][95] = 0;
    lh = (int)(15 * f + 0.5); sw = (int)(10 * f + 0.5); pad = (int)(5 * f + 0.5);
    font = CreateFontA(-(int)(11 * f + 0.5), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
    bold = CreateFontA(-(int)(11.5 * f + 0.5), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
    old = (HFONT)SelectObject(dc, bold);
    for (i = 0; i < n; i++) {
        SelectObject(dc, i ? font : bold);
        GetTextExtentPoint32A(dc, line[i], (int)strlen(line[i]), &sz);
        if (sz.cx + (i ? sw + pad : 0) > wmax) wmax = sz.cx + (i ? sw + pad : 0);
    }
    x = pad * 2;
    SetRect(&box, x, y, x + pad * 3 + wmax, y + pad * 2 + lh * n);
    if (out) *out = box;
    br = CreateSolidBrush(RGB(24, 22, 18)); FillRect(dc, &box, br); DeleteObject(br);
    br = CreateSolidBrush(RGB(176, 150, 96)); FrameRect(dc, &box, br); DeleteObject(br);
    SetBkMode(dc, TRANSPARENT);
    for (i = 0; i < n; i++) {
        int ty = y + pad + lh * i, tx = x + pad;
        SelectObject(dc, i ? font : bold);
        if (i) {
            DWORD c = 0x181612;
            int k, j;
            SetRect(&r, tx, ty + (lh - sw) / 2, tx + sw, ty + (lh - sw) / 2 + sw);
            if (kind[i] == 1) c = tint(c, g_cov_new_rgb, g_cov_new_a[band[i]] + 60);
            else if (kind[i] == 2) c = tint(c, g_cov_old_rgb, g_cov_old_a[band[i]] + 80);
            if (kind[i] != 3) {
                br = CreateSolidBrush(RGB(c >> 16 & 255, c >> 8 & 255, c & 255)); FillRect(dc, &r, br); DeleteObject(br);
            }
            if (kind[i] == 4)                                   /* hatch swatch */
                for (k = 0; k < sw; k++) for (j = 0; j < sw; j++)
                    if ((j + k) % (int)(9 * f + 0.5) < (int)(3 * f + 0.5)) SetPixel(dc, r.left + j, r.top + k, RGB(232, 57, 43));
            tx += sw + pad;
        }
        SetTextColor(dc, i ? RGB(224, 224, 224) : RGB(236, 220, 180));
        real_TextOutA(dc, tx, ty, line[i], (int)strlen(line[i]));
    }
    SelectObject(dc, old);
    DeleteObject(font); DeleteObject(bold);
}

/* The key is drawn once into a bitmap and copied into every frame before it reaches the window, so
 * the game repainting the view under it never shows a frame without it. */
static HDC g_leg_dc;
static HBITMAP g_leg_bm;
static DWORD *g_leg_px;
static int g_leg_w, g_leg_h, g_leg_y;
static RECT g_leg_box;
static const CovPlace *g_leg_for;
static double g_leg_f;

static int legend_cache(double f, int y)
{
    int w = (int)(520 * f), h = (int)(320 * f);
    if (g_leg_px && g_leg_for == g_cov_cur && g_leg_f == f && g_leg_y == y) return 1;
    if (!g_leg_px || w != g_leg_w || h != g_leg_h) {
        BITMAPINFO bi;
        void *bits = NULL;
        if (g_leg_bm) { DeleteObject(g_leg_bm); g_leg_bm = NULL; g_leg_px = NULL; }
        if (!g_leg_dc && (g_leg_dc = CreateCompatibleDC(NULL)) == NULL) return 0;
        ZeroMemory(&bi, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        if ((g_leg_bm = CreateDIBSection(g_leg_dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0)) == NULL) return 0;
        SelectObject(g_leg_dc, g_leg_bm);
        g_leg_px = (DWORD *)bits; g_leg_w = w; g_leg_h = h;
    }
    SetRectEmpty(&g_leg_box);
    cover_legend(g_leg_dc, f, y, &g_leg_box);
    GdiFlush();
    if (g_leg_box.right > g_leg_w) g_leg_box.right = g_leg_w;
    if (g_leg_box.bottom > g_leg_h) g_leg_box.bottom = g_leg_h;
    g_leg_for = g_cov_cur; g_leg_f = f; g_leg_y = y;
    return 1;
}

/* copy the key over the part of a frame (ow x oh at X0,Y0 of the window) that it covers */
static void legend_into(DWORD *out, int X0, int Y0, int ow, int oh)
{
    int x0 = g_leg_box.left > X0 ? g_leg_box.left : X0, x1 = g_leg_box.right < X0 + ow ? g_leg_box.right : X0 + ow;
    int y0 = g_leg_box.top > Y0 ? g_leg_box.top : Y0, y1 = g_leg_box.bottom < Y0 + oh ? g_leg_box.bottom : Y0 + oh;
    int y;
    if (x1 <= x0 || y1 <= y0) return;
    for (y = y0; y < y1; y++)
        memcpy(out + (size_t)(y - Y0) * ow + (x0 - X0), g_leg_px + (size_t)y * g_leg_w + x0, (size_t)(x1 - x0) * 4);
}

/* ---- the city Toolbox in the imperial style -------------------------------------------------------
 * The game composes its Toolbox (162 x 418: report selector, minimap, buttons, relief) in a WinG
 * buffer and copies parts of it to the window.  In the city view those copies are taken here: the
 * picture is kept, and imperial.cpp draws a panel instead - the same buttons as tiles in the same
 * order, the selector and minimap scaled into a frame.  Which buttons the game shows pressed is read
 * from the picture (a pressed button is about half as bright).  The pointer is mapped back: over a
 * tile the game sees the middle of its own button, over the minimap the matching point of its
 * minimap, elsewhere a point on its relief (which does nothing); the same holds for MSG.pt read
 * through ScreenToClient.  The province's Toolbox (same size, fewer buttons, the name of the province
 * in place of the selector) is done the same way; the battle's stays as it is. */
static int g_tb_style = 1;              /* [Style] Toolbox: 1 imperial, 0 classic */
static int g_imp_ready;                 /* GDI+ kit: 0 not tried, 1 ready, -1 unavailable */
#define G_MAPWND(i) (*(HWND *)(0x51B4F0 + 4 * (i)))    /* the city's window, the province's */
#define TB_W 162
#define TB_H 418
#define TB_DENARII 0x55B348
#define GI(a) (*(volatile int *)(a))
#define G_DENARII     0x55B348
#define G_MONTH       0x5510E4
#define G_YEAR        0x5510F8
#define G_POPULATION  0x558358
#define TB_REPORT 0x56C58C       /* byte: the map report the Toolbox shows, 0 Geography .. 9 Markets (found by
                                  * picking each from the list and comparing memory) */
typedef struct { short x, y, w, h, mid; } TbEl;   /* a button in the game's picture; mid: luminance between up and down */
static const TbEl g_tb_el[24] = {
    {3,188,26,26,66},{29,188,26,26,63},{55,188,26,26,66},{81,188,26,26,75},{107,188,26,26,86},{133,188,26,26,67},
    {3,215,52,26,95},{55,215,52,26,106},{107,215,52,26,91},
    {4,246,27,25,89},{36,246,30,25,85},{67,246,30,25,77},{98,246,30,25,89},{129,246,30,25,94},
    {4,274,27,25,83},{36,274,30,25,88},{67,274,30,25,88},{98,274,30,25,66},{129,274,30,25,88},
    {4,302,27,25,90},{36,302,30,25,85},{67,302,30,25,93},{98,302,30,25,98},{129,302,30,25,83}
};
/* the province's, on the tiles of imperial.cpp: Trading Post on Forums, Port on Water, Order Cohort on
 * Sanitation (0x464DA6 has the rectangles, group 0x33 of C2.ENG the names) */
static const TbEl g_tb_pel[24] = {
    {3,188,26,26,66},{29,188,26,26,63},{55,188,26,26,66},{81,188,26,26,75},{107,188,26,26,86},{133,188,26,26,67},
    {3,215,52,26,95},{55,215,52,26,106},{107,215,52,26,91},
    {4,246,27,25,0},{36,246,30,25,64},{0,0,0,0,0},{67,246,30,25,76},{129,246,30,25,75},
    {4,274,27,25,0},{129,274,30,25,70},{98,246,30,25,80},{67,274,30,25,52},{98,274,30,25,65},
    {36,274,30,25,70},{0,0,0,0,0},{0,0,0,0,0},{0,0,0,0,0},{0,0,0,0,0}
};
static int g_tb_prov;                   /* the province's panel is up */
#define TB_EL (g_tb_prov ? g_tb_pel : g_tb_el)
static unsigned char g_tb_idx[TB_H * TB_W];
static DWORD g_tb_rgb[TB_H * TB_W];
static int g_tb_full;                   /* the whole picture has been seen */
static int g_tb_on;                     /* the window shows the imperial panel now */
static ImpToolbox g_tbv;
static ImpTbLayout g_tbl;
static HDC g_tb_mdc;
static HBITMAP g_tb_mbm, g_tb_mold;
static int g_tb_mw, g_tb_mh, g_tb_track, g_tb_down = TBE_NONE;
static int g_tb_last = TBE_NONE;        /* ... on which element, and when */
static DWORD g_tb_last_t;

static int tb_teal(unsigned char i) { return (i >= 17 && i <= 26) || i == 99 || i == 119 || i == 120; }

/* the picture in colour; the selector's teal turns porphyry */
static void tb_convert(const RGBQUAD *ct)
{
    int i, y;
    for (y = 0; y < TB_H; y++)
        for (i = 0; i < TB_W; i++) {
            unsigned char k = g_tb_idx[y * TB_W + i];
            const RGBQUAD *c = &ct[k];
            DWORD v = ((DWORD)c->rgbRed << 16) | ((DWORD)c->rgbGreen << 8) | c->rgbBlue;
            if (y < 24 && !g_tint_grey && tb_teal(k)) {
                double t = (0.299 * c->rgbRed + 0.587 * c->rgbGreen + 0.114 * c->rgbBlue) / 190.0;
                int r, g, b;
                if (t > 1) t = 1;
                r = (int)(46 + 150 * t); g = (int)(10 + 40 * t); b = (int)(8 + 32 * t);
                v = ((DWORD)r << 16) | ((DWORD)g << 8) | (DWORD)b;
            }
            g_tb_rgb[y * TB_W + i] = v;
        }
}

static unsigned tb_pressed_bits(void)
{
    double lf = g_tint_grey ? g_tint[0]
              : (0.299 * 48 * g_tint[0] + 0.587 * 128 * g_tint[1] + 0.114 * 104 * g_tint[2]) / (0.299 * 48 + 0.587 * 128 + 0.114 * 104);
    unsigned bits = 0;
    int e, x, y;
    for (e = 0; e < 24; e++) {
        const TbEl *b = &TB_EL[e];
        double s = 0;
        if (!b->mid) continue;
        for (y = b->y; y < b->y + b->h; y++)
            for (x = b->x; x < b->x + b->w; x++) {
                DWORD v = g_tb_rgb[y * TB_W + x];
                s += 0.299 * (v >> 16 & 255) + 0.587 * (v >> 8 & 255) + 0.114 * (v & 255);
            }
        if (s / (b->w * b->h) < b->mid * lf) bits |= 1u << e;
#ifdef C2HD_TEST
        {
            static double was[2][24];
            s /= b->w * b->h * lf;
            if (s - was[g_tb_prov][e] > 4 || was[g_tb_prov][e] - s > 4) { was[g_tb_prov][e] = s; log_line("tb light %d/%d %.0f (mid %d)", g_tb_prov, e, s, b->mid); }
        }
#endif
    }
    return bits;
}

static void tb_render(HWND wnd, HDC dst, int part)
{
    RECT rc;
    int W, H;
    if (!real_GetClientRect(wnd, &rc) || (W = rc.right) < 40 || (H = rc.bottom) < 40) return;
    if (!g_tb_mdc || W != g_tb_mw || H != g_tb_mh) {
        BITMAPINFO bi;
        void *bits;
        HBITMAP b;
        if (!g_tb_mdc && (g_tb_mdc = CreateCompatibleDC(NULL)) == NULL) return;
        ZeroMemory(&bi, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        if ((b = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0)) == NULL) return;
        if (g_tb_mbm) { SelectObject(g_tb_mdc, g_tb_mold); DeleteObject(g_tb_mbm); }
        g_tb_mold = (HBITMAP)SelectObject(g_tb_mdc, b);
        g_tb_mbm = b; g_tb_mw = W; g_tb_mh = H;
        imp_tb_layout(W, H, &g_tbl);
        part = 0;
#ifdef C2HD_TEST
        {   /* for the test scripts: where each tile is */
            int e;
            for (e = 0; e < TBE_N; e++)
                log_line("tb el %d %ld %ld %ld %ld", e, g_tbl.r[e].left, g_tbl.r[e].top, g_tbl.r[e].right, g_tbl.r[e].bottom);
        }
#endif
    }
    if (!g_tb_on) part = 0;
    g_tbv.art = g_tb_rgb; g_tbv.art_w = TB_W; g_tbv.art_h = TB_H;
    g_tbv.treasury = *(volatile int *)TB_DENARII;
    g_tbv.report = *(volatile BYTE *)TB_REPORT < 10 ? *(volatile BYTE *)TB_REPORT : -1;
    g_tbv.grey = g_tint_grey;
    imp_tb_paint(g_tb_mdc, W, H, &g_tbv, part);
    GdiFlush();
    if (part == 1) {
        RECT m = g_tbl.r[TBE_MAP];
        BitBlt(dst, m.left, m.top, m.right - m.left, m.bottom - m.top, g_tb_mdc, m.left, m.top, SRCCOPY);
    } else BitBlt(dst, 0, 0, W, H, g_tb_mdc, 0, 0, SRCCOPY);
    g_tb_on = 1;
}

static void tb_present(void)
{
    HDC dc;
    if (!g_tb_on || !g_tb_wnd || !IsWindowVisible(g_tb_wnd)) return;
    if ((dc = GetDC(g_tb_wnd)) == NULL) return;
    tb_render(g_tb_wnd, dc, 0);
    ReleaseDC(g_tb_wnd, dc);
}

/* a copy of the game's Toolbox picture to the window: 1 if drawn here */
static int tb_blit(HDC dst, HWND wnd, int dx, int dy, int w, int h, HDC src, int sx, int sy)
{
    DIBSECTION ds;
    HBITMAP hb;
    RGBQUAD ct[256];
    const unsigned char *bits;
    int stride, bh, y;
    if (!g_tb_style || dx != 0 || dy < 0 || dy + h > TB_H || w < TB_W) return 0;
    if (*(volatile BYTE *)G_MAP_MODE > 1) {   /* the battle Toolbox: as it is */
        g_tb_on = 0; g_tbv.hot = g_tbv.pressed = g_tb_down = TBE_NONE;
        return 0;
    }
    if (!g_imp_ready) g_imp_ready = imp_init(g_dir, g_ini) ? 1 : -1;
    if (g_imp_ready < 0) return 0;
    if (g_tb_prov != (*(volatile BYTE *)G_MAP_MODE == 1)) {    /* the other map's buttons: its whole picture comes first */
        g_tb_prov = !g_tb_prov;
        g_tb_full = 0; g_tb_on = 0; g_tb_mw = 0;
        g_tbv.hot = g_tbv.pressed = g_tb_down = TBE_NONE;
        imp_tb_view(g_tb_prov);
    }
    if (g_tb_prov && G_MAPWND(1)) {
        char t[64];
        t[0] = 0;
        GetWindowTextA(G_MAPWND(1), t, sizeof t);
        MultiByteToWideChar(CP_ACP, 0, !_strnicmp(t, "Province of ", 12) ? t + 12 : t, -1, g_tbv.place, 64); g_tbv.place[63] = 0;
    }
    hb = (HBITMAP)GetCurrentObject(src, OBJ_BITMAP);
    if (!hb || GetObjectA(hb, sizeof ds, &ds) != sizeof ds || ds.dsBm.bmBitsPixel != 8 || !ds.dsBm.bmBits) return 0;
    bh = ds.dsBmih.biHeight < 0 ? -ds.dsBmih.biHeight : ds.dsBmih.biHeight;
    if (sx < 0 || sy < 0 || sx + TB_W > ds.dsBm.bmWidth || sy + h > bh) return 0;
    stride = (ds.dsBm.bmWidth + 3) & ~3;
    bits = (const unsigned char *)ds.dsBm.bmBits;
    for (y = 0; y < h; y++) {
        int row = sy + y;   /* WinG buffers are top-down even though GetObject reports a positive biHeight */
        memcpy(g_tb_idx + (size_t)(dy + y) * TB_W, bits + (size_t)row * stride + sx, TB_W);
    }
    if (dy == 0 && h >= 300) g_tb_full = 1;
    if (!g_tb_full) return 0;
    if (GetDIBColorTable(src, 0, 256, ct) < 256) memcpy(ct, (const void *)GAME_RGBQUADS, sizeof ct);
    {
        const RGBQUAD *e = &ct[g_tb_idx[(TB_H - 1) * TB_W + 2]];
        set_tint(((DWORD)e->rgbRed << 16) | ((DWORD)e->rgbGreen << 8) | e->rgbBlue);
    }
    tb_convert(ct);
    if (!g_tint_grey) g_tbv.sel = tb_pressed_bits();       /* greyed: as it was */
    tb_render(wnd, dst, !g_tb_prov && dy == 24 && h <= 162 ? 1 : 0);
    return 1;
}

static int tb_hit(int x, int y)
{
    POINT p;
    int e;
    p.x = x; p.y = y;
    for (e = 0; e < TBE_N; e++) if (PtInRect(&g_tbl.r[e], p)) return e;
    return TBE_NONE;
}

/* panel point (real) -> the game's point (logical) */
static void tb_to_game(int x, int y, int *gx, int *gy)
{
    int e = tb_hit(x, y);
    const RECT *r;
    if (g_tb_down == TBE_MAP && GetCapture() == g_tb_wnd) e = TBE_MAP;            /* dragging on the minimap */
    else if (g_tb_down != TBE_NONE && GetCapture() == g_tb_wnd && e != g_tb_down) e = TBE_NONE;
    if (e >= 0 && e < 24) { const TbEl *b = &TB_EL[e]; *gx = b->x + b->w / 2; *gy = b->y + b->h / 2; return; }
    r = e >= 0 ? &g_tbl.r[e] : NULL;
    if (e == TBE_MAP && g_tb_prov) {
        int w = r->right - r->left, h = r->bottom - r->top;
        int px = w > 0 ? (int)((long long)(x - r->left) * 120 / w) : 0, py = h > 0 ? (int)((long long)(y - r->top) * 120 / h) : 0;
        if (px < 0) px = 0;
        if (px > 119) px = 119;
        if (py < 0) py = 0;
        if (py > 119) py = 119;
        *gx = 21 + px; *gy = 45 + py;
        return;
    }
    if (e == TBE_MAP || (e == TBE_HEADER && !g_tb_prov)) {
        int w = r->right - r->left, h = r->bottom - r->top, hh = e == TBE_MAP ? 162 : 24, y0 = e == TBE_MAP ? 24 : 0;
        int px = w > 0 ? (int)((long long)(x - r->left) * TB_W / w) : 0, py = h > 0 ? (int)((long long)(y - r->top) * hh / h) : 0;
        if (px < 0) px = 0;
        if (px > TB_W - 1) px = TB_W - 1;
        if (py < 0) py = 0;
        if (py > hh - 1) py = hh - 1;
        *gx = px; *gy = y0 + py;
        return;
    }
    *gx = 80; *gy = 380;   /* the relief */
}

static int tb_mapping(HWND h)
{
    return h && h == g_tb_wnd && g_tb_on && *(volatile BYTE *)G_MAP_MODE == g_tb_prov;
}

/* a mouse message for the Toolbox: 1 = taken here, else *lp now in the game's real units */
static int tb_mouse(HWND h, UINT m, LPARAM *lp)
{
    int x = (short)LOWORD(*lp), y = (short)HIWORD(*lp), e = tb_hit(x, y), gx, gy;
    double f = cf(h);
    if (m == WM_MOUSEMOVE) {
        if (!g_tb_track) {
            TRACKMOUSEEVENT t;
            t.cbSize = sizeof t; t.dwFlags = TME_LEAVE; t.hwndTrack = h; t.dwHoverTime = 0;
#ifndef C2HD_TEST
            g_tb_track = TrackMouseEvent(&t);
#endif
        }
        if (e != g_tbv.hot) { g_tbv.hot = e; tb_present(); }
    }
    if (e == TBE_SEAL || g_tbv.pressed == TBE_SEAL) {
        if (m == WM_LBUTTONDOWN || m == WM_LBUTTONDBLCLK) { g_tbv.pressed = TBE_SEAL; SetCapture(h); tb_present(); }
        else if (m == WM_LBUTTONUP && g_tbv.pressed == TBE_SEAL) {
            g_tbv.pressed = TBE_NONE;
            if (GetCapture() == h) ReleaseCapture();
            tb_present();
            if (e == TBE_SEAL) { if (g_dock_t) dock_toggle(); else PostMessageA(h, WM_SYSCOMMAND, SC_CLOSE, 0); }
        }
        if (m != WM_MOUSEMOVE || g_tbv.pressed == TBE_SEAL) return 1;
    }
    if (m == WM_LBUTTONDOWN || m == WM_RBUTTONDOWN || m == WM_LBUTTONDBLCLK || m == WM_RBUTTONDBLCLK) {
        g_tb_down = e;
        g_tb_last = e; g_tb_last_t = GetTickCount();
        if (g_tbv.pressed != e) { g_tbv.pressed = e; tb_present(); }
    }
    tb_to_game(x, y, &gx, &gy);
    if (m == WM_LBUTTONUP || m == WM_RBUTTONUP) {
        g_tb_down = TBE_NONE;
        if (g_tbv.pressed != TBE_NONE) { g_tbv.pressed = TBE_NONE; tb_present(); }
    }
    *lp = MAKELPARAM(L2R(gx, f), L2R(gy, f));
    return 0;
}

static void tb_leave(void)
{
    g_tb_track = 0;
    if (g_tbv.hot != TBE_NONE) { g_tbv.hot = TBE_NONE; tb_present(); }
}

/* The game opens a button's pop-up list at a place of its own layout (by the Toolbox's left edge, at
 * the button's height in the game's layout; the report list under the selector).  It opens at the
 * tile's height instead, outside the panel (to its left, or to its right when there is no room),
 * never under the pointer: the game opens the list while the button is still down, and a list
 * under the pointer took the release as a choice (a random item, or none) before the player chose. */
static void tb_popup(POINT *p, UINT *fl)
{
    POINT c;
    const RECT *r;
    int e = g_tb_down != TBE_NONE ? g_tb_down : g_tb_last;
    if (!tb_mapping(g_tb_wnd) || !IsWindowVisible(g_tb_wnd) || e < 0 || e > TBE_HEADER || GetTickCount() - g_tb_last_t > 3000) return;
    c = *p;
    real_ScreenToClient(g_tb_wnd, &c);
    {
        RECT rc;
        real_GetClientRect(g_tb_wnd, &rc);
        if (!PtInRect(&rc, c)) return;                 /* not over the Toolbox: leave it */
    }
    r = &g_tbl.r[e];
    if (e == TBE_HEADER) {   /* below the selector: the pointer is on the selector */
        c.x = r->left; c.y = r->bottom;
        real_ClientToScreen(g_tb_wnd, &c);
        *p = c;
        return;
    }
    c.x = 0; c.y = r->top;
    real_ClientToScreen(g_tb_wnd, &c);
    {
        RECT wr;
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        real_GetWindowRect(g_tb_wnd, &wr);
        if (!GetMonitorInfoA(MonitorFromWindow(g_tb_wnd, MONITOR_DEFAULTTONEAREST), &mi)) mi.rcWork = wr;
        if (!g_dock_t && (wr.left - mi.rcWork.left >= 240 || mi.rcWork.right - wr.right < 240)) {
            c.x = wr.left - 2; *fl = (*fl & ~(TPM_CENTERALIGN | TPM_LEFTALIGN)) | TPM_RIGHTALIGN;
        } else {
            c.x = wr.right + 2; *fl &= ~(TPM_CENTERALIGN | TPM_RIGHTALIGN);
        }
    }
    *p = c;
}

/* now and then: the treasury in the banner */
static void tb_tick(void)
{
    static DWORD last;
    DWORD now = GetTickCount();
    if (now - last < 400) return;
    last = now;
    if (tb_mapping(g_tb_wnd) && IsWindowVisible(g_tb_wnd) &&
        (*(volatile int *)TB_DENARII != g_tbv.treasury || (*(volatile BYTE *)TB_REPORT < 10 ? *(volatile BYTE *)TB_REPORT : -1) != g_tbv.report))
        tb_present();
}

static int is_dialog(HWND w)
{
    char cls[16];
    return GetClassNameA(w, cls, sizeof cls) && !strcmp(cls, "#32770");
}

static BOOL WINAPI hook_WinGBitBlt(HDC dst, int dx, int dy, int w, int h, HDC src, int sx, int sy)
{
    BOOL r;
    HWND wnd;
    /* the city Toolbox in the imperial style */
    if (dx == 0 && g_tb_style && (wnd = WindowFromDC(dst)) != NULL && is_toolbox(wnd) && tb_blit(dst, wnd, dx, dy, w, h, src, sx, sy))
        return TRUE;
    r = scaled_blit(dst, dx, dy, w, h, src, sx, sy);
    /* the whole Toolbox art went to the window: paint the panel below it */
    if (dx == 0 && dy == 0 && h >= 300 && h < 600 && (wnd = WindowFromDC(dst)) != NULL && is_toolbox(wnd)) {
        DIBSECTION ds;
        HBITMAP hb = (HBITMAP)GetCurrentObject(src, OBJ_BITMAP);
        if (hb && GetObjectA(hb, sizeof ds, &ds) == sizeof ds && ds.dsBm.bmBitsPixel == 8 && ds.dsBm.bmBits &&
            sy + h <= (ds.dsBm.bmHeight < 0 ? -ds.dsBm.bmHeight : ds.dsBm.bmHeight) && sx + 2 < ds.dsBm.bmWidth) {
            RGBQUAD ct[256];
            unsigned char i = ((const unsigned char *)ds.dsBm.bmBits)[(size_t)(sy + h - 1) * ((ds.dsBm.bmWidth + 3) & ~3) + sx + 2];
            if (GetDIBColorTable(src, 0, 256, ct) < 256) memcpy(ct, (const void *)GAME_RGBQUADS, sizeof ct);
            set_tint(((DWORD)ct[i].rgbRed << 16) | ((DWORD)ct[i].rgbGreen << 8) | ct[i].rgbBlue);
        }
        toolbox_fill(dst, wnd, cf(wnd), h);
    }
    return r;
}

/* The city view with HD sprites: the whole window drawn anew from the recorded frame, at the smooth
 * zoom's scale and place (zoom.c), or enlarged by f as everything else.  0 = not a city frame. */
#ifdef C2HD_TEST
/* test builds only: WM_APP + 0x52 writes the next wParam city pictures to dump\\NNN.bmp */
static int g_dump, g_dump_n;
static void test_dump(int ow, int oh)
{
    char p[MAX_PATH];
    FILE *f;
    BITMAPFILEHEADER fh = { 0x4D42, 0, 0, 0, sizeof fh + sizeof(BITMAPINFOHEADER) };
    BITMAPINFOHEADER bh = { sizeof bh, 0, 0, 1, 32, 0 };
    static DWORD first;
    if (!first) first = GetTickCount();
    if (g_dump <= 0) return;
    g_dump--;
    bh.biWidth = ow; bh.biHeight = -oh;
    _snprintf(p, sizeof p, "%sdump\\%03d_%lu.bmp", g_dir, g_dump_n++, (unsigned long)(GetTickCount() - first));
    if ((f = fopen(p, "wb")) == NULL) return;
    fwrite(&fh, sizeof fh, 1, f); fwrite(&bh, sizeof bh, 1, f); fwrite(g_out, 4, (size_t)ow * oh, f); fclose(f);
}
#endif

static int city_blit(HDC dst, HWND wnd, double f, const unsigned char *bits, int stride, const DWORD *pal, WaterView *wv)
{
    int ow, oh, Sx, Sy, z, px, py, x0, y0, x1, y1, Y, smooth = zm_on() && zm_is_city(wnd), wov, cov;
    double F, P;
    int *cx, *cy;
    RECT rc;
    BITMAPINFO bi;
    if (!real_GetClientRect(wnd, &rc) || (ow = rc.right) <= 0 || (oh = rc.bottom) <= 0) return 0;
    hds_frame(&z, &px, &py, &x0, &y0, &x1, &y1);
    if (x0 >= x1 || y0 >= y1) return 0;
    if (smooth) zm_view(z, px, py, &P, &F, &Sx, &Sy);
    else { F = f; Sx = -(int)floor(F + 0.5); Sy = 0; }
    if ((size_t)ow * oh > g_out_cap) {
        free(g_out); g_out_cap = (size_t)ow * oh; g_out = (DWORD *)malloc(g_out_cap * 4);
        if (!g_out) { g_out_cap = 0; return 0; }
    }
    if ((size_t)(ow + oh) * 3 > g_tab_cap) {
        free(g_tab); g_tab_cap = (size_t)(ow + oh) * 3; g_tab = (int *)malloc(g_tab_cap * sizeof(int));
        if (!g_tab) { g_tab_cap = 0; return 0; }
    }
    cx = g_tab; cy = g_tab + 3 * ow;
    axis_at(cx, 0, ow, F, -Sx / F - 1, smooth ? x0 : 0, smooth ? x1 - x0 : stride);
    axis_at(cy, 0, oh, F, -Sy / F, smooth ? y0 : 0, smooth ? y1 - y0 : y1);
    if (!hds_composite(g_out, ow, oh, cx, cy, F, Sx, Sy, bits, stride, pal)) return 0;
#ifdef C2HD_TEST
    test_dump(ow, oh);
#endif
    wov = wv && g_water; cov = wv && g_cov_cur;
    if (wov || cov)
        for (Y = 0; Y < oh; Y++) {
            DWORD *o = g_out + (size_t)Y * ow;
            double bx = (0.5 - Sx) / F, by = (Y + 0.5 - Sy) / F;
            if (wov) water_row(wv, o, ow, bx, 1.0 / F, by);
            if (cov) cover_row(wv, o, ow, bx, 1.0 / F, by, 0, Y, f);
        }
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = ow; bi.bmiHeader.biHeight = -oh;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    if (cov && legend_cache(f, wov ? (int)(5 * f + 0.5) * 5 + (int)(15 * f + 0.5) * 5 : (int)(5 * f + 0.5) * 2))
        legend_into(g_out, 0, 0, ow, oh);
    SetDIBitsToDevice(dst, 0, 0, ow, oh, 0, 0, 0, oh, g_out, &bi, DIB_RGB_COLORS);
    if (wov) water_legend(dst, f);
    return 1;
}

static void fr_sync(HWND h, Scaled *sd);            /* forum.inc */
static int fr_show(HWND h, Scaled *sd);

static BOOL WINAPI scaled_blit(HDC dst, int dx, int dy, int w, int h, HDC src, int sx, int sy)
{
    HWND wnd;
    Scaled *sd;
    DIBSECTION ds;
    HBITMAP hb;
    RGBQUAD ct[256];
    DWORD pal[256];
    const unsigned char *bits;
    int stride, bh, n, i, X, Y, X0, Y0, ow, oh, rat, wov, cov, mv, hdv;
    int *cx, *cy;
    double f;
    BITMAPINFO bi;
    WaterView wv;
    LARGE_INTEGER t0, t1;

    if (g_log_files > 2) census("WinGBitBlt", dst);
    wnd = WindowFromDC(dst);
    if (g_log_files > 3) {
        char cls[32] = "";
        if (wnd) GetClassNameA(wnd, cls, sizeof cls);
        hb = (HBITMAP)GetCurrentObject(src, OBJ_BITMAP);
        if (hb && GetObjectA(hb, sizeof ds, &ds)) log_line("blit %s dst %d,%d %dx%d src %d,%d of %ldx%ld", cls, dx, dy, w, h, sx, sy, ds.dsBm.bmWidth, ds.dsBm.bmHeight);
    }
    if (!wnd) return real_WinGBitBlt(dst, dx, dy, w, h, src, sx, sy);
    if (g_nskin && cell_hd(wnd, dst, src, sx, sy, w, h)) return TRUE;   /* an HD picture instead (Merchant) */
    sd = find_scaled(wnd);
    if (!sd && dx == 0 && dy == 0 && w == PIC_W && h == PIC_H) { g_last_hwnd = wnd; g_last_src = src; g_last_sx = sx; g_last_sy = sy; }
    if (sd && sd->forum) {
        fr_sync(wnd, sd);
        if (sd->page == 0) {                                  /* the Forum's hall is ours */
            if (fr_show(wnd, sd)) return TRUE;
            sd->forum = 0;                                    /* no picture after all: the game's own page */
        }
    }
    f = sd ? sd->f : cf(wnd);
    if (f == 1.0 && !sd && !g_water && !g_cov_cur && !hds_on()) return real_WinGBitBlt(dst, dx, dy, w, h, src, sx, sy);

    hb = (HBITMAP)GetCurrentObject(src, OBJ_BITMAP);
    if (!hb || GetObjectA(hb, sizeof ds, &ds) != sizeof ds || ds.dsBm.bmBitsPixel != 8 || !ds.dsBm.bmBits) {
        static int once;
        if (!once++) log_line("source is not an 8-bit DIB section (%d); stretching with GDI", hb ? ds.dsBm.bmBitsPixel : -1);
        X0 = L2R(dx, f); Y0 = L2R(dy, f);
        return real_WinGStretchBlt(dst, X0, Y0, L2R(dx + w, f) - X0, L2R(dy + h, f) - Y0, src, sx, sy, w, h);
    }
    stride = (ds.dsBm.bmWidth + 3) & ~3;
    bh = ds.dsBm.bmHeight < 0 ? -ds.dsBm.bmHeight : ds.dsBm.bmHeight;
    /* WinG buffers are top-down (the game writes row y at bits + y*stride) even though GetObject
     * reports a positive biHeight for them */
    bits = (const unsigned char *)ds.dsBm.bmBits;
    mv = map_view(&wv, bits) && !is_dialog(wnd);     /* the Query box draws from the same buffer */
    if (mv) g_city_wnd = wnd;
    wov = mv && g_water;
    cov = mv && g_cov_cur;
    hdv = hds_ready(bits, stride) && !is_dialog(wnd);   /* the city with HD sprites: bits are the buffer the city passes drew (hdsprites.c) */
    if (g_log_files > 2) QueryPerformanceCounter(&t0);
    if (f == 1.0 && !sd && !wov && !cov && !hdv) return real_WinGBitBlt(dst, dx, dy, w, h, src, sx, sy);
    n = GetDIBColorTable(src, 0, 256, ct);
    if (n < 256) memcpy(ct, (const void *)GAME_RGBQUADS, sizeof ct);   /* WinG DCs don't report it */
    for (i = 0; i < 256; i++)
        pal[i] = ((DWORD)ct[i].rgbRed << 16) | ((DWORD)ct[i].rgbGreen << 8) | ct[i].rgbBlue;
    if (g_nskin && (GetWindowLongA(wnd, GWL_STYLE) & WS_CHILD) && find_skin(GetParent(wnd)))
        for (i = 0; i < 256; i++)   /* a chart in a skinned dialog: white paper becomes parchment */
            if ((pal[i] & 0xFF) >= 0xF4 && ((pal[i] >> 8) & 0xFF) >= 0xF4 && (pal[i] >> 16) >= 0xF4) pal[i] = 0xFBF6EA;

    if (hdv && !sd && dx == sx && dy == sy && city_blit(dst, wnd, f, bits, stride, pal, mv ? &wv : NULL)) return TRUE;

    /* clip to the source bitmap */
    if (sx < 0) { dx -= sx; w += sx; sx = 0; }
    if (sy < 0) { dy -= sy; h += sy; sy = 0; }
    if (sx + w > ds.dsBm.bmWidth) w = ds.dsBm.bmWidth - sx;
    if (sy + h > bh) h = bh - sy;
    if (w <= 0 || h <= 0) return TRUE;

    X0 = L2R(dx, f); Y0 = L2R(dy, f);
    ow = L2R(dx + w, f) - X0; oh = L2R(dy + h, f) - Y0;
    if (ow <= 0 || oh <= 0) return TRUE;
    if ((size_t)ow * oh > g_out_cap) {
        free(g_out); g_out_cap = (size_t)ow * oh; g_out = (DWORD *)malloc(g_out_cap * 4);
        if (!g_out) { g_out_cap = 0; return real_WinGBitBlt(dst, dx, dy, w, h, src, sx, sy); }
    }
    if ((size_t)(ow + oh) * 3 > g_tab_cap) {
        free(g_tab); g_tab_cap = (size_t)(ow + oh) * 3; g_tab = (int *)malloc(g_tab_cap * sizeof(int));
        if (!g_tab) { g_tab_cap = 0; return real_WinGBitBlt(dst, dx, dy, w, h, src, sx, sy); }
    }
    cx = g_tab; cy = g_tab + 3 * ow;
    axis(cx, X0, ow, f, dx, sx, w);
    axis(cy, Y0, oh, f, dy, sy, h);

    /* the Ratings test needs the whole picture; the Forum dialog always blits from 0,0 of the full
     * buffer (a picture dialog of ours when the layer is off, an ordinary dialog when it is on) */
    rat = dx == sx && dy == sy && (sd || is_dialog(wnd)) &&
          ratings_ready(L2R(PIC_W, f), L2R(RAT_BG_H, f)) && is_ratings(bits, stride, bh);
    for (Y = 0; Y < oh; Y++) {
        const int *ty = cy + 3 * Y;
        const unsigned char *r0 = bits + (ptrdiff_t)ty[0] * stride, *r1 = bits + (ptrdiff_t)ty[1] * stride;
        DWORD *o = g_out + (size_t)Y * ow;
        int wy = ty[2];
        int ny = wy < 128 ? ty[0] : ty[1];
        int bgrow = rat && ny < RAT_BG_H && Y0 + Y < g_rat_h;
        const unsigned char *ref = bgrow ? g_rat_ref + ny * 640 : NULL;
        const unsigned char *rn = wy < 128 ? r0 : r1;
        const DWORD *img = bgrow ? g_rat_img + (size_t)(Y0 + Y) * g_rat_w : NULL;
        for (X = 0; X < ow; X++) {
            const int *tx = cx + 3 * X;
            int wx = tx[2];
            DWORD c;
            if (bgrow) {
                int nx = wx < 128 ? tx[0] : tx[1];
                if (nx < PIC_W && X0 + X < g_rat_w && rn[nx] == ref[nx]) { o[X] = img[X0 + X]; continue; }
            }
            c = pal[r0[tx[0]]];
            if (wx) c = lerp(c, pal[r0[tx[1]]], wx);
            if (wy) {
                DWORD d = pal[r1[tx[0]]];
                if (wx) d = lerp(d, pal[r1[tx[1]]], wx);
                c = lerp(c, d, wy);
            }
            o[X] = c;
        }
        if (wov) water_row(&wv, o, ow, sx + (X0 + 0.5) / f - dx, 1.0 / f, sy + (Y0 + Y + 0.5) / f - dy);
        if (cov) cover_row(&wv, o, ow, sx + (X0 + 0.5) / f - dx, 1.0 / f, sy + (Y0 + Y + 0.5) / f - dy, X0, Y0 + Y, f);
    }
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = ow;
    bi.bmiHeader.biHeight = -oh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    if (cov && legend_cache(f, wov ? (int)(5 * f + 0.5) * 5 + (int)(15 * f + 0.5) * 5 : (int)(5 * f + 0.5) * 2))
        legend_into(g_out, X0, Y0, ow, oh);
    SetDIBitsToDevice(dst, X0, Y0, ow, oh, 0, 0, 0, oh, g_out, &bi, DIB_RGB_COLORS);
    if (g_log_files > 2) {
        static double sum[2]; static int cnt[2];
        LARGE_INTEGER fq;
        QueryPerformanceCounter(&t1); QueryPerformanceFrequency(&fq);
        sum[wov] += (double)(t1.QuadPart - t0.QuadPart) / fq.QuadPart * 1000; cnt[wov]++;
        if (cnt[wov] == 200) { log_line("blit %s: %.2f ms average (%dx%d)", wov ? "with water" : "plain", sum[wov] / 200, ow, oh); sum[wov] = 0; cnt[wov] = 0; }
    }
    if (wov && X0 < L2R(200, f) && Y0 < L2R(110, f)) water_legend(dst, f);
    if (sd && sd->store) {
        for (Y = 0; Y < oh; Y++) {
            int ry = Y0 + Y, x0 = X0 < 0 ? 0 : X0, x1 = X0 + ow > sd->sw ? sd->sw : X0 + ow;
            if (ry < 0 || ry >= sd->sh || x1 <= x0) continue;
            memcpy(sd->store + (size_t)ry * sd->sw + x0, g_out + (size_t)Y * ow + (x0 - X0), (size_t)(x1 - x0) * 4);
        }
        sd->have = 1;
    }
    return TRUE;
}

static BOOL WINAPI hook_WinGStretchBlt(HDC d, int x, int y, int w, int h, HDC s, int a, int b, int c, int e)
{
    HWND wnd;
    double f;
    if (g_log_files > 2) census("WinGStretchBlt", d);
    wnd = WindowFromDC(d);
    if (!wnd || (f = cf(wnd)) == 1.0) return real_WinGStretchBlt(d, x, y, w, h, s, a, b, c, e);
    return real_WinGStretchBlt(d, L2R(x, f), L2R(y, f), L2R(x + w, f) - L2R(x, f), L2R(y + h, f) - L2R(y, f), s, a, b, c, e);
}

/* ---- Smacker videos ------------------------------------------------------------------------------
 * The promotion, victory, defeat and battle videos (and the message videos) are drawn by
 * SMACKW32's SmackBufferBlit straight onto the video window's DC, at the video's own size. The
 * window itself has been enlarged by the SetWindowPos/CreateWindowExA hooks, so left alone the
 * frame sat small in the window's top-left corner with the rest blank. Here Smacker draws into a
 * memory bitmap the logical size of the window instead, and the frame's area of it is then
 * stretched (smoothly: these are photographic frames) onto the real window. The bitmap keeps the earlier
 * frames, so Smacker's dirty-rectangle updates still add up to the full picture. */
static unsigned (__cdecl *real_SmackBufferBlit)(void *, HDC, int, int, int, int, int, int);
static HDC g_smk_dc;
static HBITMAP g_smk_bmp, g_smk_old;
static int g_smk_w, g_smk_h;

static unsigned __cdecl hook_SmackBufferBlit(void *sb, HDC dc, int x, int y, int sx, int sy, int sw, int sh)
{
    HWND wnd = dc ? WindowFromDC(dc) : NULL;
    double f = wnd ? cf(wnd) : 1.0;
    RECT rc;
    int lw, lh, mode, fx0, fy0, fx1, fy1;
    unsigned r;
    POINT org;
    if (f == 1.0 || !real_GetClientRect(wnd, &rc) || rc.right <= 0 || rc.bottom <= 0)
        return real_SmackBufferBlit(sb, dc, x, y, sx, sy, sw, sh);
    lw = R2L(rc.right, f); lh = R2L(rc.bottom, f);
    if (lw < 1) lw = 1;
    if (lh < 1) lh = 1;
    if (!g_smk_dc || lw != g_smk_w || lh != g_smk_h) {
        BITMAPINFO bi;
        void *bits;
        HBITMAP b;
        if (!g_smk_dc) g_smk_dc = CreateCompatibleDC(NULL);
        ZeroMemory(&bi, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = lw;
        bi.bmiHeader.biHeight = -lh;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        b = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
        if (!g_smk_dc || !b) {
            if (b) DeleteObject(b);
            return real_SmackBufferBlit(sb, dc, x, y, sx, sy, sw, sh);
        }
        if (g_smk_bmp) { SelectObject(g_smk_dc, g_smk_old); DeleteObject(g_smk_bmp); }
        g_smk_old = (HBITMAP)SelectObject(g_smk_dc, b);
        g_smk_bmp = b; g_smk_w = lw; g_smk_h = lh;
        if (g_log_files) log_line("video: %dx%d drawn at %.2fx", lw, lh, f);
    }
    r = real_SmackBufferBlit(sb, g_smk_dc, x, y, sx, sy, sw, sh);
    GdiFlush();
    /* the frame occupies (x, y) + the buffer's size (SmackBuf Width/Height at +0x10/+0x14, as
       the game itself reads them); the message player puts it at an offset inside its window */
    fx0 = x < 0 ? 0 : x; fy0 = y < 0 ? 0 : y;
    fx1 = x + ((int *)sb)[4]; fy1 = y + ((int *)sb)[5];
    if (fx1 > lw) fx1 = lw;
    if (fy1 > lh) fy1 = lh;
    if (fx1 <= fx0 || fy1 <= fy0) return r;
    mode = SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, &org);
    StretchBlt(dc, L2R(fx0, f), L2R(fy0, f), L2R(fx1, f) - L2R(fx0, f), L2R(fy1, f) - L2R(fy0, f),
               g_smk_dc, fx0, fy0, fx1 - fx0, fy1 - fy0, SRCCOPY);
    SetStretchBltMode(dc, mode);
    SetBrushOrgEx(dc, org.x, org.y, NULL);
    return r;
}

/* ---- GDI drawing straight onto windows ---------------------------------------------------------- */
static double dc_factor(HDC dc)
{
    HWND w = dc ? WindowFromDC(dc) : NULL;
    return w ? cf(w) : 1.0;
}

static BOOL WINAPI hook_PatBlt(HDC d, int x, int y, int w, int h, DWORD op)
{
    double f;
    if (g_log_files > 2) census("PatBlt", d);
    f = dc_factor(d);
    if (f == 1.0) return real_PatBlt(d, x, y, w, h, op);
    return real_PatBlt(d, L2R(x, f), L2R(y, f), L2R(x + w, f) - L2R(x, f), L2R(y + h, f) - L2R(y, f), op);
}

static int WINAPI hook_FillRect(HDC d, const RECT *r, HBRUSH b)
{
    double f;
    RECT q;
    if (g_log_files > 2) census("FillRect", d);
    f = dc_factor(d);
    if (f == 1.0 || !r) return real_FillRect(d, r, b);
    q.left = L2R(r->left, f); q.top = L2R(r->top, f); q.right = L2R(r->right, f); q.bottom = L2R(r->bottom, f);
    return real_FillRect(d, &q, b);
}

/* text drawn on a window: let GDI scale it (world transform) */
static int xform_begin(HDC d, double f)
{
    int sv = SaveDC(d);
    XFORM x = { (FLOAT)f, 0, 0, (FLOAT)f, 0, 0 };
    SetGraphicsMode(d, GM_ADVANCED);
    SetWorldTransform(d, &x);
    return sv;
}

static BOOL WINAPI hook_TextOutA(HDC d, int x, int y, LPCSTR s, int n)
{
    double f;
    BOOL r;
    int sv;
    if (g_log_files > 2) census("TextOutA", d);
    f = dc_factor(d);
    if (f == 1.0) return real_TextOutA(d, x, y, s, n);
    sv = xform_begin(d, f);
    r = real_TextOutA(d, x, y, s, n);
    RestoreDC(d, sv);
    return r;
}

static int WINAPI hook_DrawTextA(HDC d, LPCSTR s, int n, LPRECT rc, UINT fl)
{
    double f;
    int r, sv;
    if (g_log_files > 2) census("DrawTextA", d);
    f = dc_factor(d);
    if (f == 1.0) return real_DrawTextA(d, s, n, rc, fl);
    sv = xform_begin(d, f);
    r = real_DrawTextA(d, s, n, rc, fl);
    RestoreDC(d, sv);
    return r;
}

static int WINAPI hook_GetDeviceCaps(HDC d, int i)
{
    int v = real_GetDeviceCaps(d, i);
    if (g_s != 1.0 && (i == HORZRES || i == VERTRES || i == DESKTOPHORZRES || i == DESKTOPVERTRES)) v = R2L(v, g_s);
    return v;
}

/* ---- coordinates the game asks for ------------------------------------------------------------ */
static int pixel_metric(int i)
{
    return (i >= 0 && i <= 18) || i == 20 || i == 21 || (i >= 30 && i <= 39) || (i >= 45 && i <= 59) ||
           i == 61 || i == 62 || (i >= 76 && i <= 79) || i == 83 || i == 84 || i == 92;
}

static int WINAPI hook_GetSystemMetrics(int i)
{
    int v = real_GetSystemMetrics(i);
    if (g_s != 1.0 && pixel_metric(i)) v = R2L(v, g_s);
    return v;
}

/* the last real <-> logical screen point handed out, so it maps back exactly */
static POINT g_pt_real, g_pt_log;
static int g_pt_have;

static POINT screen_to_log(POINT p)
{
    POINT q;
    q.x = R2L(p.x, g_s); q.y = R2L(p.y, g_s);
    g_pt_real = p; g_pt_log = q; g_pt_have = 1;
    return q;
}

static POINT screen_to_real(POINT p)
{
    POINT q;
    if (g_pt_have && p.x == g_pt_log.x && p.y == g_pt_log.y) return g_pt_real;
    q.x = L2R(p.x, g_s); q.y = L2R(p.y, g_s);
    return q;
}

/* the window shows the city through the smooth zoom (its frame is the one the game has now) */
static int zm_maps(HWND h) { return zm_on() && zm_is_city(h) && *(volatile BYTE *)G_MAP_MODE == 0; }

static BOOL WINAPI hook_ScreenToClient(HWND hwnd, LPPOINT pt)
{
    BOOL r;
    double f;
    if (!pt) return real_ScreenToClient(hwnd, pt);
    *pt = screen_to_real(*pt);
    r = real_ScreenToClient(hwnd, pt);
    if (tb_mapping(hwnd)) {                     /* the imperial Toolbox: the game's own layout */
        int gx, gy;
        tb_to_game(pt->x, pt->y, &gx, &gy);
        pt->x = gx; pt->y = gy;
        return r;
    }
    if (zm_maps(hwnd)) {                        /* the city at the smooth zoom: the buffer point shown there */
        int bx, by;
        zm_to_buf(pt->x, pt->y, &bx, &by);
        pt->x = bx; pt->y = by;
        return r;
    }
    f = cf(hwnd);
    pt->x = R2L(pt->x, f); pt->y = R2L(pt->y, f);
    return r;
}

static BOOL WINAPI hook_ClientToScreen(HWND hwnd, LPPOINT pt)
{
    BOOL r;
    double f;
    if (!pt) return real_ClientToScreen(hwnd, pt);
    f = cf(hwnd);
    if (zm_maps(hwnd)) { int x, y; zm_to_real(pt->x, pt->y, &x, &y); pt->x = x; pt->y = y; }
    else { pt->x = L2R(pt->x, f); pt->y = L2R(pt->y, f); }
    r = real_ClientToScreen(hwnd, pt);
    pt->x = R2L(pt->x, g_s); pt->y = R2L(pt->y, g_s);
    return r;
}

static BOOL WINAPI hook_GetClientRect(HWND hwnd, LPRECT rc)
{
    BOOL r = real_GetClientRect(hwnd, rc);
    double f;
    if (r && rc && (f = cf(hwnd)) != 1.0) { rc->right = R2L(rc->right, f); rc->bottom = R2L(rc->bottom, f); }
    return r;
}

static BOOL WINAPI hook_GetWindowRect(HWND hwnd, LPRECT rc)
{
    BOOL r = real_GetWindowRect(hwnd, rc);
    if (r && rc && g_s != 1.0) {
        rc->left = R2L(rc->left, g_s); rc->top = R2L(rc->top, g_s);
        rc->right = R2L(rc->right, g_s); rc->bottom = R2L(rc->bottom, g_s);
    }
    return r;
}

/* The game reads the cursor only for its screen-edge scrolling (0x463ABE): it scrolls while x or y
 * is within 4 of 0 or of its screen size (0x51B920 / 0x51B924), as if it filled the primary screen.
 * So the point is given relative to the monitor the game window is on, stretched to the game's
 * screen; a cursor on another monitor is reported at the centre, which scrolls nothing.  (On a
 * monitor left of the primary one every point was negative, so the map kept scrolling left.) */
#ifdef C2HD_TEST
static POINT g_test_pt; static int g_test_pt_on;     /* where the last posted mouse message was: the real pointer may be on another desktop */
#endif
static BOOL WINAPI hook_GetCursorPos(LPPOINT pt)
{
    BOOL r = real_GetCursorPos(pt);
#ifdef C2HD_TEST
    if (pt && g_test_pt_on) { *pt = g_test_pt; r = TRUE; }
#endif
    HWND main = *(HWND *)0x51B9B4;
    MONITORINFO mi;
    POINT p, q;
    int mw, mh, lw, lh, off;
    if (!r || !pt) return r;
    p = *pt;
    mi.cbSize = sizeof mi;
    if (!main || !GetMonitorInfoA(MonitorFromWindow(main, MONITOR_DEFAULTTONEAREST), &mi)) {
        *pt = screen_to_log(p);
        return r;
    }
    mw = mi.rcMonitor.right - mi.rcMonitor.left; mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
    lw = R2L(real_GetSystemMetrics(SM_CXSCREEN), g_s); lh = R2L(real_GetSystemMetrics(SM_CYSCREEN), g_s);
    off = !PtInRect(&mi.rcMonitor, p);
    if (mw < 1 || mh < 1) { *pt = screen_to_log(p); return r; }
    if (off) { q.x = lw / 2; q.y = lh / 2; }
    else {
        q.x = (int)((long long)(p.x - mi.rcMonitor.left) * lw / mw);
        q.y = (int)((long long)(p.y - mi.rcMonitor.top) * lh / mh);
    }
    g_pt_real = p; g_pt_log = q; g_pt_have = 1;     /* SetCursorPos(the same point) maps back */
    *pt = q;
    return r;
}

static BOOL WINAPI hook_SetCursorPos(int x, int y)
{
    POINT p;
    p.x = x; p.y = y;
    p = screen_to_real(p);
    return real_SetCursorPos(p.x, p.y);
}

/* The game reads the chosen item of a Toolbox list from the one message it takes off the queue
 * right after TrackPopupMenu returns (0x4674F6: PeekMessage(PM_REMOVE), then DispatchMessage),
 * expecting the WM_COMMAND the menu posted.  The imperial Toolbox tracks the mouse leaving it (for
 * the hover highlight), and opening the menu makes Windows queue a WM_MOUSELEAVE ahead of that
 * WM_COMMAND: the game then took the leave message and the choice was lost, now and then.  So the
 * tracking is cancelled before the menu opens and any leave message is taken off the queue after. */
static void tb_drop_leave(void)
{
    MSG q;
    if (!g_tb_wnd) return;
    if (g_tb_track) {
        TRACKMOUSEEVENT t;
        t.cbSize = sizeof t; t.dwFlags = TME_LEAVE | TME_CANCEL; t.hwndTrack = g_tb_wnd; t.dwHoverTime = 0;
        TrackMouseEvent(&t);
    }
    while (real_PeekMessageA(&q, g_tb_wnd, WM_MOUSELEAVE, WM_MOUSELEAVE, PM_REMOVE | PM_NOYIELD)) { }
    tb_leave();   /* clears the hover and g_tb_track, so the next mouse move tracks again */
}

static BOOL WINAPI hook_TrackPopupMenu(HMENU m, UINT fl, int x, int y, int res, HWND w, const RECT *rc)
{
    POINT p;
    BOOL r;
    int tb = tb_mapping(g_tb_wnd);
    p.x = x; p.y = y;
    p = screen_to_real(p);
    tb_popup(&p, &fl);
    if (tb) tb_drop_leave();
    r = real_TrackPopupMenu(m, fl, p.x, p.y, res, w, rc);
    if (tb) tb_drop_leave();
    return r;
}

static BOOL WINAPI hook_InvalidateRect(HWND h, const RECT *rc, BOOL erase)
{
    RECT q;
    double f;
    if (!rc) return real_InvalidateRect(h, rc, erase);
    f = h ? cf(h) : g_s;
    if (f == 1.0) return real_InvalidateRect(h, rc, erase);
    q.left = L2R(rc->left, f); q.top = L2R(rc->top, f); q.right = L2R(rc->right, f); q.bottom = L2R(rc->bottom, f);
    return real_InvalidateRect(h, &q, erase);
}

static HDC WINAPI hook_BeginPaint(HWND h, LPPAINTSTRUCT ps)
{
    HDC d = real_BeginPaint(h, ps);
    double f = cf(h);
    if (d && ps && f != 1.0) {
        ps->rcPaint.left = R2L(ps->rcPaint.left, f); ps->rcPaint.top = R2L(ps->rcPaint.top, f);
        ps->rcPaint.right = (int)ceil(ps->rcPaint.right / f - 1e-9); ps->rcPaint.bottom = (int)ceil(ps->rcPaint.bottom / f - 1e-9);
    }
    return d;
}

/* x, y, w, h in units of factor f -> real; keeps adjacent windows edge to edge */
static void rect_to_real(double f, int *x, int *y, int *w, int *h, int move, int size, HWND h_existing)
{
    int lx = *x, ly = *y;
    if (f == 1.0) return;
    if (!move && size && h_existing) {          /* size only: anchor at the window's current position */
        RECT r;
        POINT p;
        real_GetWindowRect(h_existing, &r);
        p.x = r.left; p.y = r.top;
        if (GetWindowLongA(h_existing, GWL_STYLE) & WS_CHILD) real_ScreenToClient(GetParent(h_existing), &p);
        lx = R2L(p.x, f); ly = R2L(p.y, f);
    }
    if (size) { *w = L2R(lx + *w, f) - L2R(lx, f); *h = L2R(ly + *h, f) - L2R(ly, f); }
    if (move) { *x = L2R(lx, f); *y = L2R(ly, f); }
}

#include "dock.inc"

static BOOL WINAPI hook_SetWindowPos(HWND h, HWND after, int x, int y, int w, int hh, UINT fl)
{
    RECT d;
    if (dock_rect(h, &d)) {     /* its place is ours while the Toolbox is docked; showing and hiding stays the game's */
        return real_SetWindowPos(h, after, d.left, d.top, d.right - d.left, d.bottom - d.top, (fl & ~(SWP_NOMOVE | SWP_NOSIZE)) | SWP_NOACTIVATE);
    }
    rect_to_real(pf(h), &x, &y, &w, &hh, !(fl & SWP_NOMOVE), !(fl & SWP_NOSIZE), h);
    return real_SetWindowPos(h, after, x, y, w, hh, fl);
}

/* ---- the game's own windows: messages in logical units ---------------------------------------- */
#define PROP_OLD "c2hd.wndproc"
typedef struct {
    HWND h; UINT m; LPARAM lp_real, lp_log;     /* value lParams */
    double f;                                   /* factor used */
    WINDOWPOS wp_real, wp_log;                  /* struct lParams: the values on both sides */
    MINMAXINFO mm_real, mm_log;
} Conv;
static Conv g_conv[32];
static int g_nconv;

static int is_mouse_client(UINT m)
{
    return m >= WM_MOUSEFIRST && m <= WM_MOUSELAST && m != WM_MOUSEWHEEL && m != 0x020E;
}

static LPARAM pt_lp(LPARAM lp, double f)
{
    int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
    return MAKELPARAM(R2L(x, f), R2L(y, f));
}

static void pt_log(POINT *p, double f) { p->x = R2L(p->x, f); p->y = R2L(p->y, f); }
static int back(int now, int log, int real, double f) { return now == log ? real : L2R(now, f); }

static void wp_to_log(Conv *c, WINDOWPOS *p)
{
    c->wp_real = *p;
    p->x = R2L(p->x, c->f); p->y = R2L(p->y, c->f);
    p->cx = R2L(p->cx, c->f); p->cy = R2L(p->cy, c->f);
    c->wp_log = *p;
}
static void wp_to_real(Conv *c, WINDOWPOS *p)
{
    p->x = back(p->x, c->wp_log.x, c->wp_real.x, c->f); p->y = back(p->y, c->wp_log.y, c->wp_real.y, c->f);
    p->cx = back(p->cx, c->wp_log.cx, c->wp_real.cx, c->f); p->cy = back(p->cy, c->wp_log.cy, c->wp_real.cy, c->f);
}
static void mm_to_log(Conv *c, MINMAXINFO *p)
{
    c->mm_real = *p;
    pt_log(&p->ptMaxSize, c->f); pt_log(&p->ptMaxPosition, c->f);
    pt_log(&p->ptMinTrackSize, c->f); pt_log(&p->ptMaxTrackSize, c->f);
    c->mm_log = *p;
}
static void mm_pt_back(POINT *now, const POINT *log, const POINT *real, double f)
{
    now->x = back(now->x, log->x, real->x, f); now->y = back(now->y, log->y, real->y, f);
}
static void mm_to_real(Conv *c, MINMAXINFO *p)
{
    mm_pt_back(&p->ptMaxSize, &c->mm_log.ptMaxSize, &c->mm_real.ptMaxSize, c->f);
    mm_pt_back(&p->ptMaxPosition, &c->mm_log.ptMaxPosition, &c->mm_real.ptMaxPosition, c->f);
    mm_pt_back(&p->ptMinTrackSize, &c->mm_log.ptMinTrackSize, &c->mm_real.ptMinTrackSize, c->f);
    mm_pt_back(&p->ptMaxTrackSize, &c->mm_log.ptMaxTrackSize, &c->mm_real.ptMaxTrackSize, c->f);
}

/* convert an incoming message to logical units; returns 0 if it carries no coordinates */
static int conv_in(Conv *c, HWND h, UINT m, LPARAM *lp)
{
    double f;
    c->h = h; c->m = m; c->lp_real = *lp;
    if (is_mouse_client(m) && zm_maps(h)) {
        int x, y;
        zm_to_buf((short)LOWORD(*lp), (short)HIWORD(*lp), &x, &y);
        *lp = MAKELPARAM(x, y);
        c->f = cf(h); c->lp_log = *lp;
        return 1;
    }
    if (is_mouse_client(m)) f = cf(h);
    else if (m == WM_SIZE) f = cf(h);
    else if (m == WM_MOVE || m == WM_WINDOWPOSCHANGING || m == WM_WINDOWPOSCHANGED || m == WM_GETMINMAXINFO) f = pf(h);
    else if (m == WM_MOUSEWHEEL || m == WM_CONTEXTMENU) f = g_s;
    else return 0;
    if (f == 1.0) return 0;
    c->f = f;
    switch (m) {
    case WM_SIZE: *lp = MAKELPARAM(R2L(LOWORD(*lp), f), R2L(HIWORD(*lp), f)); break;
    case WM_WINDOWPOSCHANGING: case WM_WINDOWPOSCHANGED: if (*lp) wp_to_log(c, (WINDOWPOS *)*lp); break;
    case WM_GETMINMAXINFO: if (*lp) mm_to_log(c, (MINMAXINFO *)*lp); break;
    case WM_CONTEXTMENU: if (*lp != -1) *lp = pt_lp(*lp, f); break;
    default: *lp = pt_lp(*lp, f); break;
    }
    c->lp_log = *lp;
    return 1;
}

/* undo conv_in for structures the handler may have changed */
static void conv_out(Conv *c, LPARAM lp)
{
    if (!lp) return;
    if (c->m == WM_WINDOWPOSCHANGING || c->m == WM_WINDOWPOSCHANGED) wp_to_real(c, (WINDOWPOS *)lp);
    else if (c->m == WM_GETMINMAXINFO) mm_to_real(c, (MINMAXINFO *)lp);
}

static LRESULT CALLBACK game_wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    WNDPROC old = (WNDPROC)GetPropA(h, PROP_OLD);
    LRESULT r;
    Conv *c;
    if (!old) return real_DefWindowProcA(h, m, wp, lp);
    if (m == WM_NCDESTROY) {
        SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)old);
        RemovePropA(h, PROP_OLD);
        return CallWindowProcA(old, h, m, wp, lp);
    }
    if (g_dock) {
        HWND main = *(HWND *)G_MAIN_WND;
        if (h == main && main) {
            if (m == WM_NCCALCSIZE && (g_dock_l || g_dock_t) && !IsIconic(h)) {
                r = CallWindowProcA(old, h, m, wp, lp);
                dock_nccalc((RECT *)lp);               /* both forms begin with the rectangle */
                return r;
            }
            if (m == WM_NCPAINT || m == WM_NCACTIVATE) { r = CallWindowProcA(old, h, m, wp, lp); dock_ncpaint(h); return r; }
        }
        /* the game holds its map windows at 1204 wide here; docked, their place is ours */
        if (m == WM_WINDOWPOSCHANGING && g_dock_t && h && (h == G_WND(0) || h == G_WND(1))) return 0;
        if ((h == main && m == WM_COMMAND && LOWORD(wp) == CMD_TOOLBOX) || (h == g_tb_wnd && h && m == WM_CLOSE)) {
            r = CallWindowProcA(old, h, m, wp, lp);
            dock_user();
            return r;
        }
    }
    if (h == g_tb_wnd && tb_mapping(h)) {      /* the imperial Toolbox: the pointer on the game's own buttons */
        if (m == WM_MOUSELEAVE) tb_leave();
        else if (is_mouse_client(m) && tb_mouse(h, m, &lp)) return 0;
    }
    if (g_nconv >= 32) return CallWindowProcA(old, h, m, wp, lp);
    c = &g_conv[g_nconv];
    if (!conv_in(c, h, m, &lp)) {
        r = CallWindowProcA(old, h, m, wp, lp);
        if (m == WM_WINDOWPOSCHANGED && g_dock_t && h == *(HWND *)G_MAIN_WND) dock_place();
        return r;
    }
    g_nconv++;
    r = CallWindowProcA(old, h, m, wp, lp);
    g_nconv--;
    conv_out(c, lp);
    if (m == WM_WINDOWPOSCHANGED && g_dock_t && h == *(HWND *)G_MAIN_WND) dock_place();
    return r;
}

/* the game passes unhandled messages on: give Windows the real values */
static LRESULT WINAPI hook_DefWindowProcA(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    Conv *c = g_nconv ? &g_conv[g_nconv - 1] : NULL;
    LRESULT r;
    if (!c || c->h != h || c->m != m || c->lp_log != lp) return real_DefWindowProcA(h, m, wp, lp);
    if (m == WM_WINDOWPOSCHANGING || m == WM_WINDOWPOSCHANGED || m == WM_GETMINMAXINFO) {
        conv_out(c, lp);
        r = real_DefWindowProcA(h, m, wp, lp);
        if (m == WM_GETMINMAXINFO) mm_to_log(c, (MINMAXINFO *)lp); else wp_to_log(c, (WINDOWPOS *)lp);
        return r;
    }
    return real_DefWindowProcA(h, m, wp, c->lp_real);
}

static void subclass_game_window(HWND h)
{
    WNDPROC old;
    if (GetPropA(h, PROP_OLD)) return;
    old = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
    if (!old || old == game_wndproc) return;
    SetPropA(h, PROP_OLD, (HANDLE)old);
    SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)game_wndproc);
}

static LRESULT CALLBACK cbt_hook(int code, WPARAM wp, LPARAM lp)
{
    if (code == HCBT_CREATEWND && (g_s != 1.0 || g_dock)) {
        HWND h = (HWND)wp;
        if ((HMODULE)GetClassLongPtrA(h, GCLP_HMODULE) == g_game) subclass_game_window(h);
    }
    return CallNextHookEx(g_hook_cbt, code, wp, lp);
}

static HWND WINAPI hook_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD st, int x, int y, int w, int h,
                                        HWND parent, HMENU menu, HINSTANCE inst, LPVOID p)
{
    double f = (st & WS_CHILD) ? cf(parent) : g_s;
    if (f != 1.0) {
        int move = x != (int)CW_USEDEFAULT, size = w != (int)CW_USEDEFAULT;
        if (!move) { int a = 0, b = 0; rect_to_real(f, &a, &b, &w, &h, 0, size, NULL); }
        else rect_to_real(f, &x, &y, &w, &h, 1, size, NULL);
    }
    return real_CreateWindowExA(ex, cls, name, st, x, y, w, h, parent, menu, inst, p);
}

static BOOL WINAPI hook_PeekMessageA(LPMSG msg, HWND h, UINT a, UINT b, UINT rm)
{
    BOOL r = real_PeekMessageA(msg, h, a, b, rm);
#ifdef C2HD_TEST
    /* the game reads the pointer from MSG.pt, which for a posted test click is the real cursor */
    if (r && msg && msg->hwnd && is_mouse_client(msg->message)) {
        msg->pt.x = (short)LOWORD(msg->lParam); msg->pt.y = (short)HIWORD(msg->lParam);
        ClientToScreen(msg->hwnd, &msg->pt);
        g_test_pt = msg->pt; g_test_pt_on = 1;
    }
#endif
    if (r && msg && g_s != 1.0) msg->pt = screen_to_log(msg->pt);
    /* the imperial Toolbox: the game takes a button press straight from its message loop (it is
     * not dispatched); keep the panel's pressed state and the seal in step with it */
    if (r && msg && (rm & PM_REMOVE) && msg->hwnd == g_tb_wnd && msg->message != WM_MOUSEMOVE &&
        is_mouse_client(msg->message) && tb_mapping(msg->hwnd)) {
        LPARAM lp = msg->lParam;
        if (tb_mouse(msg->hwnd, msg->message, &lp)) msg->message = WM_NULL;   /* the seal: handled here */
    }
    /* the wheel where there is no smooth zoom (the province, or HD pictures off): the game's own steps */
    if (r && msg && (rm & PM_REMOVE) && msg->message == WM_MOUSEWHEEL && g_tb_style && *(volatile BYTE *)G_MAP_MODE < 2 &&
        (*(volatile BYTE *)G_MAP_MODE == 1 || !zm_on())) {
        static int left;
        HWND map = G_MAPWND(*(volatile BYTE *)G_MAP_MODE), main = *(HWND *)0x51B9B4, at;
        POINT p;
        p.x = (short)LOWORD(msg->lParam); p.y = (short)HIWORD(msg->lParam);
        at = WindowFromPoint(p);
#ifdef C2HD_TEST
        at = map;
#endif
        if (map && main && at == map && IsWindowEnabled(main)) {
            left += (short)HIWORD(msg->wParam);
            if (left >= WHEEL_DELTA || left <= -WHEEL_DELTA) { PostMessageA(main, WM_COMMAND, left > 0 ? 1013 : 1017, 0); left = 0; }
            msg->message = WM_NULL;
        }
    }
    /* the wheel over the city: smooth zoom */
    if (r && msg && (rm & PM_REMOVE) && msg->message == WM_MOUSEWHEEL && zm_on()) {
        HWND city = g_city_wnd, at;
        POINT p;
        RECT rc;
        p.x = (short)LOWORD(msg->lParam); p.y = (short)HIWORD(msg->lParam);
        at = WindowFromPoint(p);
#ifdef C2HD_TEST
        at = city;
#endif
        if (city && zm_maps(city) && IsWindowVisible(city) && (at == city || IsChild(city, at)) && real_ScreenToClient(city, &p) &&
            real_GetClientRect(city, &rc) && PtInRect(&rc, p)) {
            zm_wheel((short)HIWORD(msg->wParam), p.x, p.y);
            msg->message = WM_NULL;
        }
    }
    /* the water overlay key, in the city view only (text boxes run their own message loops) */
    if (r && msg && (rm & PM_REMOVE) && g_water_key && msg->message == WM_KEYDOWN &&
        (int)msg->wParam == g_water_key && *(volatile BYTE *)G_MAP_MODE == 0 &&
        GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_MENU) >= 0) {
        if (!(msg->lParam & (1 << 30))) {
            g_water = !g_water;
            water_redraw();
        }
        msg->message = WM_NULL;
    }
    /* the docked Toolbox: hide / show */
    if (r && msg && (rm & PM_REMOVE) && g_dock_t && g_dock_key && msg->message == WM_KEYDOWN && (int)msg->wParam == g_dock_key &&
        GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_MENU) >= 0 && msg->hwnd != g_info_wnd) {
        if (!(msg->lParam & (1 << 30))) { if (GetKeyState(VK_SHIFT) < 0) dock_swap(); else dock_toggle(); }   /* Shift: the other side */
        msg->message = WM_NULL;
    }
    /* the coverage overlay key */
    if (r && msg && (rm & PM_REMOVE) && g_cover_key && msg->message == WM_KEYDOWN &&
        (int)msg->wParam == g_cover_key && *(volatile BYTE *)G_MAP_MODE == 0 &&
        GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_MENU) >= 0 && msg->hwnd != g_info_wnd) {
        if (!(msg->lParam & (1 << 30))) g_cover = !g_cover;
        msg->message = WM_NULL;
    }
#ifdef C2HD_TEST
    /* test builds only: F7 switches the HD sprites' re-draw off / on, F6 logs their statistics */
    if (r && msg && (rm & PM_REMOVE) && msg->message == WM_KEYDOWN && (msg->wParam == VK_F7 || msg->wParam == VK_F6)) {
        char st[512];
        if (msg->wParam == VK_F7) { hds_toggle(); if (g_city_wnd) real_InvalidateRect(g_city_wnd, NULL, FALSE); }
        else { hds_stats(st, sizeof st); log_line("%s", st); zm_stats(st, sizeof st); log_line("%s", st); }
        msg->message = WM_NULL;
    }
    /* test builds only: F11 plays the promotion video through the game's own player */
    if (r && msg && (rm & PM_REMOVE) && msg->message == WM_KEYDOWN && msg->wParam == VK_F11) {
        static int busy;
        msg->message = WM_NULL;
        if (!busy) { busy = 1; ((void (__cdecl *)(const char *))0x47C7E8)("promote.smk"); busy = 0; }
    }
    if (r && msg && (rm & PM_REMOVE) && msg->message == WM_APP + 0x52) { g_dump = (int)msg->wParam; msg->message = WM_NULL; }
    /* WM_APP + 0x51: choose a Toolbox item by calling the game's own act_* (clear .. circus maximus), the circus swap, or rotate clockwise */
    if (r && msg && (rm & PM_REMOVE) && msg->message == WM_APP + 0x51) {
        if (((msg->wParam >= 0x443E17 && msg->wParam <= 0x4446F9) || msg->wParam == 0x495FBA || msg->wParam == 0x445469) && *(const BYTE *)msg->wParam == 0x55) {
            ((void (__cdecl *)(void))msg->wParam)(); *(BYTE *)G_POINTER_MODE = 0;
        }
        msg->message = WM_NULL;
    }
    /* F9: place the next building of the coverage table (as its act_* would), F8: the pointer to
     * the middle of the view */
    if (r && msg && (rm & PM_REMOVE) && msg->message == WM_KEYDOWN && (msg->wParam == VK_F9 || msg->wParam == VK_F8)) {
        static const BYTE shape[] = { 0, 2, 1, 2, 3, 2, 2, 1, 2, 1, 2, 0, 1, 2, 1, 1, 2, 2, 4, 5, 1, 0, 0, 0, 0 };
        static int k = -1;
        if (msg->wParam == VK_F9) {
            k = (k + 1) % (int)(sizeof g_cov_place / sizeof *g_cov_place);
            *(int *)G_PLACING_TYPE = g_cov_place[k].placing;
            *(int *)G_BUILD_SHAPE = shape[k];
            *(BYTE *)G_POINTER_MODE = 0;
            log_line("test: placing %s (0x%X, shape %d)", g_cov_place[k].name, g_cov_place[k].placing, shape[k]);
        } else {
            *(int *)G_PTR_X = *(volatile int *)G_PM_COLS / 2;
            *(int *)G_PTR_Y = *(volatile int *)G_PM_ROWS / 2 & ~1;
        }
        msg->message = WM_NULL;
    }
#endif
    tb_tick();
    if (rm & PM_REMOVE) dock_tick();
    if (rm & PM_REMOVE) zm_tick();
    /* the moving water of the HD pictures */
    if ((rm & PM_REMOVE) && *(volatile BYTE *)G_MAP_MODE == 0 && hds_water_due()) water_redraw();
    /* keep the tint current where the game copies nothing new (paused, a quiet corner) */
    {   /* the building under the pointer moved or changed: shade its reach anew */
        static DWORD last;
        DWORD now = GetTickCount();
        if (now != last) { last = now; if (cov_update()) water_redraw(); }
    }
    if (g_water && GetTickCount() - g_water_tick > 1000) {
        g_water_tick = GetTickCount();
        if (*(volatile BYTE *)G_MAP_MODE == 0) water_redraw();
    }
    return r;
}

/* ---- dialogs: the game's DLGPROC sees logical units ------------------------------------------ */
#define PROP_DLG "c2hd.dlgproc"
static DLGPROC g_pending_dlg;

static INT_PTR CALLBACK dlg_thunk(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    DLGPROC p = (DLGPROC)GetPropA(h, PROP_DLG);
    INT_PTR r;
    Conv c;
    if (!p) {
        p = g_pending_dlg;
        if (!p) return FALSE;
        SetPropA(h, PROP_DLG, (HANDLE)p);
    }
    if (m == WM_NCDESTROY) { RemovePropA(h, PROP_DLG); return p(h, m, wp, lp); }
    if (!conv_in(&c, h, m, &lp)) return p(h, m, wp, lp);
    r = p(h, m, wp, lp);
    conv_out(&c, lp);
    return r;
}

static void log_stack(const char *what, void *ret);
static INT_PTR WINAPI hook_DialogBoxParamA(HINSTANCE hi, LPCSTR t, HWND o, DLGPROC p, LPARAM l)
{
    INT_PTR r;
    DLGPROC prev = g_pending_dlg;
    char what[96];
    if (g_log_files > 1) {
        if ((ULONG_PTR)t < 0x10000) _snprintf(what, sizeof what, "DialogBox(#%u proc %p)", (unsigned)(ULONG_PTR)t, p);
        else _snprintf(what, sizeof what, "DialogBox(%s proc %p)", t, p);
        what[sizeof what - 1] = 0;
        log_stack(what, _ReturnAddress());
    }
    g_pending_dlg = p;
    r = real_DialogBoxParamA(hi, t, o, p ? dlg_thunk : NULL, l);
    g_pending_dlg = prev;
    if (g_log_files > 1) log_line("%s -> %d", what, (int)r);
    return r;
}

#include "forum.inc"

/* ---- picture dialog subclass (sits outside DefDlgProc: real units) ---------------------------- */
static void outer_of(HWND h, int cw, int ch, int *ow, int *oh)
{
    RECT r = { 0, 0, 0, 0 };
    r.right = cw; r.bottom = ch;
    AdjustWindowRectEx(&r, (DWORD)GetWindowLongA(h, GWL_STYLE), FALSE, (DWORD)GetWindowLongA(h, GWL_EXSTYLE));
    *ow = r.right - r.left; *oh = r.bottom - r.top;
}
static void outer_size(HWND h, double f, int *ow, int *oh) { outer_of(h, L2R(PIC_W, f), L2R(PIC_H, f), ow, oh); }

static LRESULT CALLBACK dlg_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    Scaled *sd = find_scaled(h);
    WNDPROC old;
    if (!sd) return real_DefWindowProcA(h, m, wp, lp);
    old = sd->old;
    if (fr_hall(sd) && fr_message(h, sd, m, wp, &lp)) return 0;
    switch (m) {
    case WM_WINDOWPOSCHANGING: {
        WINDOWPOS *p = (WINDOWPOS *)lp;
        if (!(p->flags & SWP_NOSIZE)) {
            int ow, oh;
            outer_of(h, sd->sw, sd->sh, &ow, &oh);
            if (p->cx != ow || p->cy != oh) {
                if (!(p->flags & SWP_NOMOVE)) { p->x -= (ow - p->cx) / 2; p->y -= (oh - p->cy) / 2; }
                p->cx = ow; p->cy = oh;
            }
        }
        break;
    }
    case WM_ERASEBKGND:
        if (sd->have || sd->forum) return 1;
        break;
    case WM_PAINT: {
        LRESULT r = CallWindowProcA(old, h, m, wp, lp);   /* the game may blit (updates the store) */
        sd = find_scaled(h);
        if (sd && sd->have) {
            HDC dc = GetDC(h);
            store_show(dc, sd);
            ReleaseDC(h, dc);
        }
        return r;
    }
    case WM_NCDESTROY:
        SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)old);
        free(sd->store); sd->store = NULL; sd->have = 0;
        sd->hwnd = NULL;
        return CallWindowProcA(old, h, m, wp, lp);
    }
    return CallWindowProcA(old, h, m, wp, lp);
}

/* the Forum factor: the global one, or (layer off) the largest integer that fits the monitor */
static double pick_dialog_factor(HWND h)
{
    HWND own = GetWindow(h, GW_OWNER);
    HMONITOR mon;
    MONITORINFO mi;
    int s, ow, oh;
    if (g_s != 1.0) return g_s;
    mon = MonitorFromWindow(own ? own : h, MONITOR_DEFAULTTONEAREST);
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoA(mon, &mi)) return 1;
    for (s = 4; s > 1; s--) {
        outer_size(h, s, &ow, &oh);
        if (ow <= (mi.rcWork.right - mi.rcWork.left) && oh <= (mi.rcWork.bottom - mi.rcWork.top)) break;
    }
    return s;
}

static BOOL CALLBACK any_child(HWND c, LPARAM lp) { (void)c; *(int *)lp = 1; return FALSE; }

/* A picture dialog: client exactly 620 x 380 (real, from the template) and no controls.  The Forum, when it has
 * its full-colour hall, is taken over whatever its size, once the game has placed it (placed = 1). */
static void maybe_scale_dialog(HWND h, int placed)
{
    RECT rc, wr;
    int kids = 0, i, ow, oh, cx, cy;
    double f;
    HMONITOR mon;
    MONITORINFO mi;
    HWND own;
    int forum = fr_is_forum(h, placed) && fr_ready();
    if (find_scaled(h) || !real_GetClientRect(h, &rc)) return;
    if (forum ? !placed : rc.right != PIC_W || rc.bottom != PIC_H) return;
    EnumChildWindows(h, any_child, (LPARAM)&kids);
    if (kids) return;
    f = pick_dialog_factor(h);
    for (i = 0; i < MAXDLG && g_dlg[i].hwnd; i++) ;
    if (i == MAXDLG) return;
    g_dlg[i].hwnd = h;
    g_dlg[i].f = f;
    g_dlg[i].have = 0;
    g_dlg[i].sw = L2R(PIC_W, f); g_dlg[i].sh = L2R(PIC_H, f);
    g_dlg[i].page = 0;
    g_dlg[i].forum = forum;
    if (forum) {
        fr_size(h, f, 0, &g_dlg[i].sw, &g_dlg[i].sh);
        g_fr_hot = g_fr_down = g_fr_track = 0; ZeroMemory(g_fr_heat, sizeof g_fr_heat);
    }
    g_dlg[i].store = (DWORD *)calloc((size_t)g_dlg[i].sw * g_dlg[i].sh, 4);
    g_dlg[i].old = (WNDPROC)SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)dlg_proc);
    if (f == 1.0 && !forum) return;
    own = forum ? fr_main_wnd(h) : GetWindow(h, GW_OWNER);
    real_GetWindowRect(own ? own : h, &wr);   /* centre on the game */
    outer_of(h, g_dlg[i].sw, g_dlg[i].sh, &ow, &oh);
    cx = (wr.left + wr.right) / 2; cy = (wr.top + wr.bottom) / 2;
    mon = MonitorFromWindow(own ? own : h, MONITOR_DEFAULTTONEAREST);
    mi.cbSize = sizeof mi;
    GetMonitorInfoA(mon, &mi);
    wr.left = cx - ow / 2; wr.top = cy - oh / 2;
    if (wr.left + ow > mi.rcWork.right) wr.left = mi.rcWork.right - ow;
    if (wr.top + oh > mi.rcWork.bottom) wr.top = mi.rcWork.bottom - oh;
    if (wr.left < mi.rcWork.left) wr.left = mi.rcWork.left;
    if (wr.top < mi.rcWork.top) wr.top = mi.rcWork.top;
    real_SetWindowPos(h, NULL, wr.left, wr.top, ow, oh, SWP_NOZORDER | SWP_NOACTIVATE);
    if (g_last_hwnd == h && g_last_src) {          /* the game already drew it: redraw enlarged */
        HDC dc = GetDC(h);
        hook_WinGBitBlt(dc, 0, 0, PIC_W, PIC_H, g_last_src, g_last_sx, g_last_sy);
        ReleaseDC(h, dc);
    }
    real_InvalidateRect(h, NULL, FALSE);
    log_line("picture dialog %p scaled x%.2f (%dx%d)", (void *)h, f, ow, oh);
}

/* ---- Treasurer: profit and loss by month ----------------------------------------------------------
 * The game keeps money figures only per year.  At each month's end (the call into update_time, which
 * moves the calendar) the month is recorded: treasury, taxes earned and money spent.  Spending is
 * exact (building + running costs + theft, and the tribute at the year's end); taxes reach the
 * treasury only at the year's end, so a month is credited with 1/12 of the year's tax bill as it
 * stands (the game's own running totals).  The record is kept beside each save as <name>.trend and
 * drawn under the Treasurer's accounts. */
#define G_POP_RT      0x550FE4   /* population tax: running total and passes this year */
#define G_POP_CNT     0x54F434
#define G_IND_RT      0x52C240   /* industry tax */
#define G_IND_CNT     0x52C060
#define G_COST_BUILD  0x54F388   /* this year so far */
#define G_COST_RUN    0x525718
#define G_STOLEN      0x52C030
#define G_ACC_TAX_A   0x52C13C   /* last year's accounts (set at the year's end) */
#define G_ACC_TAX_B   0x568558
#define G_ACC_BUILD   0x54E5B8
#define G_ACC_RUN     0x524900
#define G_ACC_TRIBUTE 0x55B344
#define TICK_CALL     0x4800A5   /* call update_time: its only caller */
#define TICK_FN       0x480175
#define TREASURER_PROC 0x4A4AB3
#define MAXMON        240
#define SHOWMON       24

typedef ImpMonth TrendMonth;   /* key = year * 12 + month */
static TrendMonth g_mon[MAXMON];
#define MAXTRIB       60
static ImpTribute g_trib[MAXTRIB];     /* what the Emperor took, oldest first */
static int g_ntrib;
static int g_nmon, g_cum_ok, g_cum_key, g_cum_spend;   /* spending so far this year at month g_cum_key's start */
static int g_trend = 1, g_trend_hover = -1, g_in_tick;
static char g_trend_defer[MAX_PATH];   /* lastyear.sav is written inside the tick, before the month is recorded */
static HWND g_trend_wnd;

static int key_year(int k) { return k >= 0 ? k / 12 : -((-k + 11) / 12); }
static int key_month(int k) { return k - key_year(k) * 12; }
static int spend_ytd(void) { return GI(G_COST_BUILD) + GI(G_COST_RUN) + GI(G_STOLEN); }

static int trend_net(int key, int *net)
{
    if (!g_nmon || !g_mon[g_nmon - 1].known || g_mon[g_nmon - 1].key != key) return 0;
    *net = g_mon[g_nmon - 1].income - g_mon[g_nmon - 1].spend;
    return 1;
}

static void trib_add(int year, int amount)
{
    while (g_ntrib && g_trib[g_ntrib - 1].year >= year) g_ntrib--;
    if (g_ntrib == MAXTRIB) { memmove(g_trib, g_trib + 1, sizeof g_trib[0] * (MAXTRIB - 1)); g_ntrib--; }
    g_trib[g_ntrib].year = year; g_trib[g_ntrib++].amount = amount < 0 ? -amount : amount;
}

/* last year's accounts name its tribute: a save made before the record was kept has at least that year */
static void trib_last_year(void)
{
    int y = GI(G_YEAR) - 1;
    if (g_ntrib && g_trib[g_ntrib - 1].year >= y) return;
    if (GI(G_ACC_TAX_A) || GI(G_ACC_TAX_B) || GI(G_ACC_BUILD) || GI(G_ACC_RUN) || GI(G_ACC_TRIBUTE)) trib_add(y, GI(G_ACC_TRIBUTE));
}

static void trend_month(int e)   /* month e (year * 12 + month) has just ended */
{
    TrendMonth *t;
    int rolled = GI(G_MONTH) == 0, s;
    while (g_nmon && g_mon[g_nmon - 1].key >= e) g_nmon--;            /* an earlier save was loaded */
    if (g_nmon && g_mon[g_nmon - 1].key != e - 1) g_nmon = g_ntrib = 0; /* another city */
    if (g_nmon == MAXMON) { memmove(g_mon, g_mon + 1, sizeof g_mon[0] * (MAXMON - 1)); g_nmon--; }
    t = &g_mon[g_nmon++];
    t->key = e;
    t->treasury = GI(G_DENARII);
    if (rolled) {
        t->income = (GI(G_ACC_TAX_A) + GI(G_ACC_TAX_B)) / 12;
        s = GI(G_ACC_BUILD) + GI(G_ACC_RUN) + GI(G_ACC_TRIBUTE);
        trib_add(key_year(e), GI(G_ACC_TRIBUTE));
    } else {
        t->income = (GI(G_POP_CNT) > 0 ? GI(G_POP_RT) / GI(G_POP_CNT) : 0) +
                    (GI(G_IND_CNT) > 0 ? GI(G_IND_RT) / GI(G_IND_CNT) : 0);
        t->income /= 1200;
        s = spend_ytd();
    }
    t->known = g_cum_ok && g_cum_key == e;
    t->spend = t->known ? s - g_cum_spend : 0;
    g_cum_ok = 1; g_cum_key = e + 1; g_cum_spend = spend_ytd();
    g_hud_pop0 = GI(G_POPULATION);
    if (g_trend_wnd) real_InvalidateRect(g_trend_wnd, NULL, FALSE);
}

static void trend_write(const char *sav);

static void __cdecl trend_tick(void)
{
    int m = GI(G_MONTH), y = GI(G_YEAR);
    g_in_tick = 1;
    ((void (__cdecl *)(void))TICK_FN)();
    g_in_tick = 0;
    if (GI(G_MONTH) != m || GI(G_YEAR) != y) trend_month(y * 12 + m);
    if (g_trend_defer[0]) { trend_write(g_trend_defer); g_trend_defer[0] = 0; }
}

static int is_save_name(const char *n)
{
    size_t k = n ? strlen(n) : 0;
    return k > 4 && !_stricmp(n + k - 4, ".sav");
}

static void trend_path(const char *sav, char *out, size_t n)
{
    size_t k = strlen(sav);
    if (k + 3 >= n) { out[0] = 0; return; }
    memcpy(out, sav, k - 4);
    strcpy(out + k - 4, ".trend");
}

static void trend_write(const char *sav)
{
    char p[MAX_PATH + 8];
    FILE *f;
    int i;
    trend_path(sav, p, sizeof p);
    if (!p[0] || !(f = fopen(p, "w"))) return;
    trib_last_year();
    fprintf(f, "c2trend 1\ncum %d %d %d\n", g_cum_ok, g_cum_key, g_cum_spend);
    if (g_hud_pop0 >= 0) fprintf(f, "pop %d\n", g_hud_pop0);
    for (i = 0; i < g_ntrib; i++) fprintf(f, "trib %d %d\n", g_trib[i].year, g_trib[i].amount);
    for (i = 0; i < g_nmon; i++)
        fprintf(f, "m %d %d %d %d %d\n", g_mon[i].key, g_mon[i].treasury, g_mon[i].income, g_mon[i].spend, g_mon[i].known);
    fclose(f);
    log_line("trend: %d months -> %s", g_nmon, p);
}

static void trend_read(const char *sav)
{
    char p[MAX_PATH + 8], line[128];
    FILE *f;
    TrendMonth t;
    int ty, ta;
    g_nmon = 0; g_cum_ok = 0; g_ntrib = 0; g_hud_pop0 = -1;
    trend_path(sav, p, sizeof p);
    if (!p[0] || !(f = fopen(p, "r"))) { log_line("trend: no %s", p); return; }
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "cum %d %d %d", &g_cum_ok, &g_cum_key, &g_cum_spend) == 3) continue;
        if (sscanf(line, "pop %d", &g_hud_pop0) == 1) continue;
        if (sscanf(line, "trib %d %d", &ty, &ta) == 2) { trib_add(ty, ta); continue; }
        if (g_nmon < MAXMON && sscanf(line, "m %d %d %d %d %d", &t.key, &t.treasury, &t.income, &t.spend, &t.known) == 5 &&
            (!g_nmon || t.key == g_mon[g_nmon - 1].key + 1))
            g_mon[g_nmon++] = t;
    }
    fclose(f);
    log_line("trend: %d months, %d years of tribute <- %s", g_nmon, g_ntrib, p);
}

static void trend_file(const char *n, DWORD access, HANDLE r)
{
    if (!g_trend || r == INVALID_HANDLE_VALUE || !is_save_name(n)) return;
    if (!(access & GENERIC_WRITE)) trend_read(n);
    else if (!g_in_tick) trend_write(n);
    else if (strlen(n) < sizeof g_trend_defer) strcpy(g_trend_defer, n);
}

static void month_name(wchar_t *b, int n, int key)
{
    static const wchar_t *mn[12] = { L"January", L"February", L"March", L"April", L"May", L"June", L"July",
                                     L"August", L"September", L"October", L"November", L"December" };
    int y = key_year(key);
    _snwprintf(b, n, L"%s %d %s", mn[key_month(key)], y < 0 ? -y : y, y < 0 ? L"BC" : L"AD");
    b[n - 1] = 0;
}

/* the months on show: the last SHOWMON recorded */
static int trend_first(void) { return g_nmon > SHOWMON ? g_nmon - SHOWMON : 0; }

typedef struct { int l, r, top, mid, bot, ax, slot, tb, tt, bt, bb; } TrendLayout;

static void trend_layout(HDC dc, const RECT *rc, int th, TrendLayout *L)
{
    SIZE sz;
    GetTextExtentPoint32W(dc, L"-000000", 7, &sz);
    L->ax = sz.cx;
    L->l = 8 + L->ax + 6; L->r = rc->right - 10;
    L->top = 6 + th * 2 + 10;                      /* title row, details row */
    L->bot = rc->bottom - th * 2 - 8;              /* two rows of month labels */
    L->slot = (L->r - L->l) / SHOWMON;
    if (L->slot < 1) L->slot = 1;
    L->tt = L->top; L->tb = L->top + (L->bot - L->top) * 2 / 5;
    L->bt = L->tb + th; L->bb = L->bot;
    L->mid = 0;
}

static void text_at(HDC dc, int x, int y, const wchar_t *s, UINT align)
{
    SetTextAlign(dc, align);
    TextOutW(dc, x, y, s, (int)wcslen(s));
}

static void trend_paint(HWND h, HDC wdc)
{
    RECT rc, r;
    HDC dc;
    HBITMAP bm, obm;
    HFONT font = (HFONT)SendMessageA(GetParent(h), WM_GETFONT, 0, 0), ofont = NULL;
    TEXTMETRICW tm;
    TrendLayout L;
    wchar_t b[256], m[64];
    int th, i, first, n, lo, hi, nlo, nhi, any = 0, sel;
    HBRUSH br;
    HPEN pen, open;
    const COLORREF ink = RGB(0x33, 0x2B, 0x22), soft = RGB(0x8A, 0x80, 0x72), grid = RGB(0xDD, 0xD5, 0xC6),
                   gain = RGB(0x2E, 0x8B, 0x57), loss = RGB(0xC8, 0x3C, 0x32), line = RGB(0x2F, 0x5D, 0x9E),
                   paper = RGB(0xFB, 0xF8, 0xF1);
    GetClientRect(h, &rc);
    dc = CreateCompatibleDC(wdc);
    bm = CreateCompatibleBitmap(wdc, rc.right, rc.bottom);
    obm = (HBITMAP)SelectObject(dc, bm);
    if (font) ofont = (HFONT)SelectObject(dc, font);
    GetTextMetricsW(dc, &tm);
    th = tm.tmHeight;
    br = CreateSolidBrush(paper); FillRect(dc, &rc, br); DeleteObject(br);
    br = CreateSolidBrush(RGB(0xA0, 0x96, 0x82)); FrameRect(dc, &rc, br); DeleteObject(br);
    SetBkMode(dc, TRANSPARENT);
    trend_layout(dc, &rc, th, &L);

    SetTextColor(dc, ink);
    text_at(dc, 8, 6, L"Profit and loss by month", TA_LEFT | TA_TOP);
    {   /* legend */
        int x = rc.right - 10, y = 6 + th / 2;
        SIZE sz;
        const wchar_t *lab[3] = { L"Treasury", L"Loss", L"Profit" };
        COLORREF col[3] = { line, loss, gain };
        for (i = 0; i < 3; i++) {
            GetTextExtentPoint32W(dc, lab[i], (int)wcslen(lab[i]), &sz);
            x -= sz.cx; SetTextColor(dc, soft); text_at(dc, x, 6, lab[i], TA_LEFT | TA_TOP);
            x -= th * 3 / 4 + 4;
            r.left = x; r.right = x + th * 3 / 4;
            r.top = i ? y - th / 3 : y - 1; r.bottom = i ? y + th / 3 : y + 2;
            br = CreateSolidBrush(col[i]); FillRect(dc, &r, br); DeleteObject(br);
            x -= th;
        }
    }

    first = trend_first(); n = g_nmon - first;
    if (!n) {
        SetTextColor(dc, soft);
        r = rc; r.left += 16; r.right -= 16; r.top = L.top;
        DrawTextW(dc, L"Nothing recorded yet. Each month is added here as it ends, and kept with your saved "
                      L"game. Earlier months are not in the game's records.", -1, &r, DT_WORDBREAK | DT_CENTER);
        goto done;
    }
    lo = hi = g_mon[first].treasury; nlo = nhi = 0;
    for (i = first; i < g_nmon; i++) {
        if (g_mon[i].treasury < lo) lo = g_mon[i].treasury;
        if (g_mon[i].treasury > hi) hi = g_mon[i].treasury;
        if (g_mon[i].known) {
            int v = g_mon[i].income - g_mon[i].spend;
            if (v < nlo) nlo = v;
            if (v > nhi) nhi = v;
            any = 1;
        }
    }
    if (hi == lo) { hi += 1; lo -= 1; }
    if (nhi == nlo) nhi = 1;
    sel = g_trend_hover >= 0 && g_trend_hover < n ? first + g_trend_hover : g_nmon - 1;

    /* hover band */
    r.left = L.l + (sel - first) * L.slot; r.right = r.left + L.slot; r.top = L.tt - 3; r.bottom = L.bb + 3;
    br = CreateSolidBrush(RGB(0xEF, 0xE7, 0xD6)); FillRect(dc, &r, br); DeleteObject(br);

    /* panel frames and axis labels */
    pen = CreatePen(PS_SOLID, 1, grid); open = (HPEN)SelectObject(dc, pen);
    MoveToEx(dc, L.l, L.tt, NULL); LineTo(dc, L.r, L.tt);
    MoveToEx(dc, L.l, L.tb, NULL); LineTo(dc, L.r, L.tb);
    MoveToEx(dc, L.l, L.bt, NULL); LineTo(dc, L.r, L.bt);
    MoveToEx(dc, L.l, L.bb, NULL); LineTo(dc, L.r, L.bb);
    SelectObject(dc, open); DeleteObject(pen);
    SetTextColor(dc, soft);
    _snwprintf(b, 32, L"%d", hi); b[31] = 0; text_at(dc, L.l - 6, L.tt - th / 2, b, TA_RIGHT | TA_TOP);
    _snwprintf(b, 32, L"%d", lo); b[31] = 0; text_at(dc, L.l - 6, L.tb - th / 2, b, TA_RIGHT | TA_TOP);
    {
        int zy = L.bt + (int)((double)(L.bb - L.bt) * nhi / (nhi - nlo));
        if (any) {
            if (nhi > 0 && zy - L.bt >= th) { _snwprintf(b, 32, L"+%d", nhi); b[31] = 0; text_at(dc, L.l - 6, L.bt - th / 2, b, TA_RIGHT | TA_TOP); }
            if (nlo < 0 && L.bb - zy >= th) { _snwprintf(b, 32, L"%d", nlo); b[31] = 0; text_at(dc, L.l - 6, L.bb - th / 2, b, TA_RIGHT | TA_TOP); }
            text_at(dc, L.l - 6, zy - th / 2, L"0", TA_RIGHT | TA_TOP);
        }
        pen = CreatePen(PS_SOLID, 1, soft); open = (HPEN)SelectObject(dc, pen);
        MoveToEx(dc, L.l, zy, NULL); LineTo(dc, L.r, zy);
        SelectObject(dc, open); DeleteObject(pen);
        /* bars */
        for (i = first; i < g_nmon; i++) {
            int v, y2, gap = L.slot > 6 ? L.slot / 5 : 1;
            if (!g_mon[i].known) continue;
            v = g_mon[i].income - g_mon[i].spend;
            y2 = L.bt + (int)((double)(L.bb - L.bt) * (nhi - v) / (nhi - nlo));
            r.left = L.l + (i - first) * L.slot + gap; r.right = r.left + L.slot - 2 * gap;
            r.top = v >= 0 ? y2 : zy; r.bottom = v >= 0 ? zy : y2;
            if (r.bottom == r.top) r.bottom++;
            br = CreateSolidBrush(v >= 0 ? gain : loss); FillRect(dc, &r, br); DeleteObject(br);
        }
    }
    /* treasury line */
    pen = CreatePen(PS_SOLID, th > 16 ? 3 : 2, line); open = (HPEN)SelectObject(dc, pen);
    br = CreateSolidBrush(line);
    for (i = first; i < g_nmon; i++) {
        int x = L.l + (i - first) * L.slot + L.slot / 2, d = th > 16 ? 4 : 3;
        int y = L.tb - 4 - (int)((double)(L.tb - L.tt - 8) * (g_mon[i].treasury - lo) / (hi - lo));
        if (i == first) MoveToEx(dc, x, y, NULL); else LineTo(dc, x, y);
        r.left = x - d; r.right = x + d; r.top = y - d; r.bottom = y + d;
        FillRect(dc, &r, br);
        MoveToEx(dc, x, y, NULL);
    }
    DeleteObject(br);
    SelectObject(dc, open); DeleteObject(pen);
    /* month letters, and the year under each January and the first month */
    SetTextColor(dc, soft);
    for (i = first; i < g_nmon; i++) {
        static const wchar_t *ml = L"JFMAMJJASOND";
        int x = L.l + (i - first) * L.slot + L.slot / 2, y = key_year(g_mon[i].key);
        wchar_t c[2] = { ml[key_month(g_mon[i].key)], 0 };
        text_at(dc, x, L.bb + 4, c, TA_CENTER | TA_TOP);
        if (key_month(g_mon[i].key) == 0 || i == first) {
            SIZE sz;
            _snwprintf(b, 32, L"%d %s", y < 0 ? -y : y, y < 0 ? L"BC" : L"AD"); b[31] = 0;
            GetTextExtentPoint32W(dc, b, (int)wcslen(b), &sz);
            /* the first month's year only if it clears the next January's */
            if (key_month(g_mon[i].key) == 0 || i + 12 - key_month(g_mon[i].key) >= g_nmon ||
                (12 - key_month(g_mon[i].key)) * L.slot >= sz.cx + 6)
                text_at(dc, x - L.slot / 2, L.bb + 4 + th, b, TA_LEFT | TA_TOP);
        }
    }
    /* the details of the month under the pointer (or the latest) */
    month_name(m, 64, g_mon[sel].key);
    if (g_mon[sel].known) {
        int v = g_mon[sel].income - g_mon[sel].spend;
        _snwprintf(b, 256, L"%s:  %s %d Dn   (taxes earned %d, spent %d)   treasury %d Dn", m,
                   v >= 0 ? L"profit" : L"loss", v >= 0 ? v : -v, g_mon[sel].income, g_mon[sel].spend, g_mon[sel].treasury);
    } else {
        _snwprintf(b, 256, L"%s:  treasury %d Dn   (the first month recorded: no profit figure)", m, g_mon[sel].treasury);
    }
    b[255] = 0;
    SetTextColor(dc, ink);
    text_at(dc, 8, 6 + th + 4, b, TA_LEFT | TA_TOP);
done:
    BitBlt(wdc, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    if (ofont) SelectObject(dc, ofont);
    SelectObject(dc, obm);
    DeleteObject(bm);
    DeleteDC(dc);
}

static LRESULT CALLBACK trend_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        trend_paint(h, dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        HDC dc = GetDC(h);
        HFONT f = (HFONT)SendMessageA(GetParent(h), WM_GETFONT, 0, 0), of = f ? (HFONT)SelectObject(dc, f) : NULL;
        TEXTMETRICW tm; TrendLayout L; RECT rc; int x = (short)LOWORD(lp), k;
        TRACKMOUSEEVENT te;
        GetTextMetricsW(dc, &tm); GetClientRect(h, &rc);
        trend_layout(dc, &rc, tm.tmHeight, &L);
        if (of) SelectObject(dc, of);
        ReleaseDC(h, dc);
        k = x >= L.l ? (x - L.l) / L.slot : -1;
        if (k >= g_nmon - trend_first()) k = -1;
        if (k != g_trend_hover) { g_trend_hover = k; real_InvalidateRect(h, NULL, FALSE); }
        te.cbSize = sizeof te; te.dwFlags = TME_LEAVE; te.hwndTrack = h; te.dwHoverTime = 0;
#ifndef C2HD_TEST   /* a posted test move would be undone at once: the real pointer is elsewhere */
        TrackMouseEvent(&te);
#endif
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_trend_hover != -1) { g_trend_hover = -1; real_InvalidateRect(h, NULL, FALSE); }
        return 0;
    case WM_NCDESTROY:
        if (g_trend_wnd == h) g_trend_wnd = NULL;
        break;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static BOOL CALLBACK find_exit(HWND c, LPARAM lp)
{
    char t[16];
    if (GetWindowTextA(c, t, sizeof t) && !_stricmp(t, "Exit")) { *(HWND *)lp = c; return FALSE; }
    return TRUE;
}

/* ---- the Treasurer in the imperial style (imperial.cpp draws it; design/imperial_ui.md) --------
 * The dialog loses its Windows frame and grows to a 16:9 panel; its controls stay alive but hidden
 * (the game keeps writing into them); a drawn view reads them and the game's variables, and sends the
 * tax changes to the game's own spin controls (position 2 = up, 0 = down, as its WM_VSCROLL expects). */
#define G_POP_RATE    0x52C0D0
#define G_IND_RATE    0x52C28C
#define G_ACC_TOTAL   0x551048
#define G_EST_TOTAL   0x54F43C
#define TAX_MAX       25
#define UDM_SETPOS_   (WM_USER + 103)
#define C2_DWMWA_WINDOW_CORNER_PREFERENCE_ 33

static int g_imp = 1, g_imp_ready, g_imp_drag;
static HWND g_imp_wnd, g_imp_dlg;
static ImpTreasury g_imp_d;
static unsigned g_imp_sig;

static void ctl_text(HWND dlg, int id, wchar_t *out, int n)
{
    char a[160];
    a[0] = 0;
    GetDlgItemTextA(dlg, id, a, sizeof a);
    MultiByteToWideChar(CP_ACP, 0, a, -1, out, n);
    out[n - 1] = 0;
}

static int ctl_num(HWND dlg, int id)   /* the first number, negative after "(-)" or "-" */
{
    char a[160], *p;
    int v = 0, neg;
    a[0] = 0;
    GetDlgItemTextA(dlg, id, a, sizeof a);
    neg = strstr(a, "(-)") != NULL;
    for (p = a; *p && !isdigit((unsigned char)*p); p++) if (*p == '-' && isdigit((unsigned char)p[1])) neg = 1;
    while (isdigit((unsigned char)*p)) v = v * 10 + (*p++ - '0');
    return neg ? -v : v;
}

static void imp_gather(HWND dlg, ImpTreasury *d)
{
    static const int acc[5] = { 1066, 1067, 1068, 1069, 1070 }, est[5] = { 1075, 1076, 1077, 1078, 1079 },
                     lab[5] = { 1071, 1072, 1073, 1084, 1085 };
    int i, hot = d->hot, pressed = d->pressed, hover = d->hover_month;
    wchar_t *q;
    memset(d, 0, sizeof *d);
    d->hot = hot; d->pressed = pressed; d->hover_month = hover;
    d->treasury = GI(G_DENARII);
    d->citizens = GI(G_POPULATION);
    d->employed_pct = ctl_num(dlg, 1058);
    d->pop_tax = GI(G_POP_RATE); d->ind_tax = GI(G_IND_RATE); d->tax_max = TAX_MAX;
    ctl_text(dlg, 1059, d->pop_label, 40); ctl_text(dlg, 1060, d->ind_label, 40);
    ctl_text(dlg, 1063, d->pop_bill, 48); ctl_text(dlg, 1064, d->ind_bill, 48);
    for (i = 0; i < 2; i++) {   /* "(av. bill 0.34 Dn)" -> "av. bill 0.34 Dn" */
        wchar_t *b = i ? d->ind_bill : d->pop_bill;
        if (b[0] == L'(') memmove(b, b + 1, wcslen(b) * sizeof *b);
        if ((q = wcsrchr(b, L')')) != NULL) *q = 0;
    }
    d->year = GI(G_YEAR); d->month = GI(G_MONTH);
    d->acc_total = GI(G_ACC_TOTAL); d->est_total = GI(G_EST_TOTAL);
    for (i = 0; i < 5; i++) {
        d->acc_amt[i] = ctl_num(dlg, acc[i]);
        d->est_amt[i] = ctl_num(dlg, est[i]);
        ctl_text(dlg, lab[i], d->row_label[i], 40);
    }
    trib_last_year();
    d->mon = g_mon; d->nmon = g_nmon;
    d->trib = g_trib; d->ntrib = g_ntrib;
}

static void imp_step(HWND dlg, int ind, int up)
{
    HWND sp = GetDlgItem(dlg, ind ? 1024 : 1012);
    int pos = up ? 2 : 0;
    if (!sp) return;
    SendMessageA(sp, UDM_SETPOS_, 0, MAKELONG(pos, 0));
    SendMessageA(dlg, WM_VSCROLL, MAKEWPARAM(SB_THUMBPOSITION, pos), (LPARAM)sp);
}

static void imp_set_rate(HWND dlg, int ind, int target)
{
    int k, cur;
    for (k = 0; k < TAX_MAX + 2; k++) {
        cur = GI(ind ? G_IND_RATE : G_POP_RATE);
        if (cur == target) break;
        imp_step(dlg, ind, target > cur);
        if (GI(ind ? G_IND_RATE : G_POP_RATE) == cur) break;   /* the game would not move it */
    }
}

static unsigned imp_signature(void)
{
    return (unsigned)GI(G_DENARII) * 31u + (unsigned)GI(G_MONTH) * 7u + (unsigned)g_nmon * 131u +
           (unsigned)GI(G_POP_RATE) * 17u + (unsigned)GI(G_IND_RATE) * 19u + (unsigned)GI(G_POPULATION);
}

static int imp_active(int hit) { return hit != IMP_NONE && hit != IMP_DRAG && hit != IMP_CHART; }

static LRESULT CALLBACK imp_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    RECT rc;
    int x = (short)LOWORD(lp), y = (short)HIWORD(lp), hit, val;
    HWND dlg = GetParent(h);
    GetClientRect(h, &rc);
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        imp_gather(dlg, &g_imp_d);
        imp_tr_paint(dc, rc.right, rc.bottom, &g_imp_d);
        EndPaint(h, &ps);
        g_imp_sig = imp_signature();
        return 0;
    }
    case WM_SETCURSOR: {
        POINT p;
        GetCursorPos(&p); ScreenToClient(h, &p);
        hit = imp_tr_hit(rc.right, rc.bottom, p.x, p.y, &g_imp_d, NULL);
        SetCursor(LoadCursorA(NULL, imp_active(hit) ? (LPCSTR)IDC_HAND : (LPCSTR)IDC_ARROW));
        return TRUE;
    }
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT te;
        int hover;
        if (g_imp_drag) {
            imp_set_rate(dlg, g_imp_drag == IMP_IND_SLIDER, imp_tr_slider(rc.right, rc.bottom, x, g_imp_drag == IMP_IND_SLIDER, TAX_MAX));
            real_InvalidateRect(h, NULL, FALSE);
            return 0;
        }
        hit = imp_tr_hit(rc.right, rc.bottom, x, y, &g_imp_d, &val);
        hover = hit == IMP_CHART ? val : -1;
        if (hit != g_imp_d.hot || hover != g_imp_d.hover_month) {
            g_imp_d.hot = hit; g_imp_d.hover_month = hover;
            real_InvalidateRect(h, NULL, FALSE);
        }
        te.cbSize = sizeof te; te.dwFlags = TME_LEAVE; te.hwndTrack = h; te.dwHoverTime = 0;
#ifndef C2HD_TEST   /* a posted test move would be undone at once: the real pointer is elsewhere */
        TrackMouseEvent(&te);
#endif
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_imp_d.hot || g_imp_d.hover_month != -1) {
            g_imp_d.hot = IMP_NONE; g_imp_d.hover_month = -1;
            real_InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
        hit = imp_tr_hit(rc.right, rc.bottom, x, y, &g_imp_d, &val);
        switch (hit) {
        case IMP_DRAG:
            ReleaseCapture();
            SendMessageA(dlg, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            return 0;
        case IMP_POP_MINUS: case IMP_POP_PLUS: case IMP_IND_MINUS: case IMP_IND_PLUS:
            imp_step(dlg, hit == IMP_IND_MINUS || hit == IMP_IND_PLUS, hit == IMP_POP_PLUS || hit == IMP_IND_PLUS);
            /* fall through: show it pressed */
        case IMP_CLOSE: case IMP_EXIT:
            g_imp_d.pressed = hit;
            SetCapture(h);
            break;
        case IMP_POP_SLIDER: case IMP_IND_SLIDER:
            g_imp_drag = hit; g_imp_d.pressed = hit;
            SetCapture(h);
            imp_set_rate(dlg, hit == IMP_IND_SLIDER, val);
            break;
        }
        real_InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        int was = g_imp_d.pressed;
        hit = imp_tr_hit(rc.right, rc.bottom, x, y, &g_imp_d, NULL);
        g_imp_drag = 0; g_imp_d.pressed = 0;
        if (GetCapture() == h) ReleaseCapture();
        real_InvalidateRect(h, NULL, FALSE);
        if ((was == IMP_CLOSE || was == IMP_EXIT) && hit == was)
            PostMessageA(dlg, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), (LPARAM)GetDlgItem(dlg, IDCANCEL));
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_imp_drag = 0;
        if (g_imp_d.pressed) { g_imp_d.pressed = 0; real_InvalidateRect(h, NULL, FALSE); }
        return 0;
    case WM_TIMER:
        if (imp_signature() != g_imp_sig) real_InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_NCDESTROY:
        KillTimer(h, 1);
        if (g_imp_wnd == h) g_imp_wnd = NULL;
        if (g_trend_wnd == h) g_trend_wnd = NULL;
        break;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static BOOL CALLBACK hide_child(HWND c, LPARAM lp) { (void)lp; ShowWindow(c, SW_HIDE); return TRUE; }

static int imp_attach(HWND h)
{
    static int registered;
    HWND own = GetWindow(h, GW_OWNER);
    MONITORINFO mi;
    RECT cr;
    int pct, ww, wh, W, H, corner = 1;   /* DWMWCP_DONOTROUND */
    LONG st, ex;
    if (!g_imp) return 0;
    if (!g_imp_ready) g_imp_ready = imp_init(g_dir, g_ini) ? 1 : -1;
    if (g_imp_ready < 0) return 0;
    if (!registered) {
        WNDCLASSW wc;
        ZeroMemory(&wc, sizeof wc);
        wc.lpfnWndProc = imp_proc; wc.hInstance = g_inst; wc.lpszClassName = L"C2HD_Imperial";
        registered = RegisterClassW(&wc) != 0;
        if (!registered) return 0;
    }
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoA(MonitorFromWindow(own ? own : h, MONITOR_DEFAULTTONEAREST), &mi)) return 0;
    ww = mi.rcWork.right - mi.rcWork.left; wh = mi.rcWork.bottom - mi.rcWork.top;
    pct = GetPrivateProfileIntA("Style", "TreasurerSize", 80, g_ini);
    if (pct < 40) pct = 40;
    if (pct > 100) pct = 100;
    H = wh * pct / 100; W = H * 16 / 9;
    if (W > ww * 96 / 100) { W = ww * 96 / 100; H = W * 9 / 16; }
    EnumChildWindows(h, hide_child, 0);
    st = GetWindowLongA(h, GWL_STYLE);
    st &= ~(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_BORDER | WS_DLGFRAME | DS_MODALFRAME);
    SetWindowLongA(h, GWL_STYLE, st | WS_POPUP);
    ex = GetWindowLongA(h, GWL_EXSTYLE);
    SetWindowLongA(h, GWL_EXSTYLE, ex & ~(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE));
    DwmSetWindowAttribute(h, C2_DWMWA_WINDOW_CORNER_PREFERENCE_, &corner, sizeof corner);
    real_SetWindowPos(h, NULL, mi.rcWork.left + (ww - W) / 2, mi.rcWork.top + (wh - H) / 2, W, H,
                      SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    real_GetClientRect(h, &cr);
    memset(&g_imp_d, 0, sizeof g_imp_d);
    g_imp_d.hover_month = -1;
    g_imp_dlg = h;
    g_imp_wnd = real_CreateWindowExA(0, "C2HD_Imperial", "", WS_CHILD | WS_VISIBLE, 0, 0, cr.right, cr.bottom, h, NULL, g_inst, NULL);
    if (!g_imp_wnd) return 0;
    g_trend_wnd = g_imp_wnd;
    SetTimer(g_imp_wnd, 1, 500, NULL);
    log_line("Treasurer: imperial view %dx%d", cr.right, cr.bottom);
    return 1;
}

/* make room under the accounts for the chart: the dialog grows, Exit moves down */
static void trend_attach(HWND h)
{
    static int registered;
    HWND ex = NULL;
    RECT wr, cr, er;
    POINT p;
    int ch, gap, w, x, y;
    HDC dc;
    HFONT f;
    TEXTMETRICW tm;
    HMONITOR mon;
    MONITORINFO mi;
    if ((DLGPROC)GetPropA(h, PROP_DLG) != (DLGPROC)TREASURER_PROC) return;
    if (imp_attach(h)) return;                     /* the imperial view (chart included) */
    if (!g_trend) return;
    if (!registered) {
        WNDCLASSW wc;
        ZeroMemory(&wc, sizeof wc);
        wc.lpfnWndProc = trend_proc; wc.hInstance = g_inst; wc.lpszClassName = L"C2HD_Trend";
        wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
        registered = RegisterClassW(&wc) != 0;
        if (!registered) return;
    }
    EnumChildWindows(h, find_exit, (LPARAM)&ex);
    if (!ex) { log_line("trend: Treasurer has no Exit button"); return; }
    real_GetWindowRect(h, &wr); real_GetClientRect(h, &cr); real_GetWindowRect(ex, &er);
    p.x = er.left; p.y = er.top; ScreenToClient(h, &p);
    dc = GetDC(h);
    f = (HFONT)SendMessageA(h, WM_GETFONT, 0, 0);
    if (f) f = (HFONT)SelectObject(dc, f);
    GetTextMetricsW(dc, &tm);
    if (f) SelectObject(dc, f);
    ReleaseDC(h, dc);
    ch = tm.tmHeight * 14; gap = tm.tmHeight / 2 + 2;
    w = cr.right - 2 * (cr.right / 40 + 4);
    g_trend_hover = -1;
    g_trend_wnd = real_CreateWindowExA(0, "C2HD_Trend", "", WS_CHILD | WS_VISIBLE, (cr.right - w) / 2, p.y, w, ch,
                                       h, NULL, g_inst, NULL);
    if (!g_trend_wnd) return;
    real_SetWindowPos(ex, NULL, p.x, p.y + ch + gap, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    x = wr.left; y = wr.top - (ch + gap) / 2;
    mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    mi.cbSize = sizeof mi;
    if (GetMonitorInfoA(mon, &mi)) {
        if (y + (wr.bottom - wr.top) + ch + gap > mi.rcWork.bottom) y = mi.rcWork.bottom - (wr.bottom - wr.top) - ch - gap;
        if (y < mi.rcWork.top) y = mi.rcWork.top;
    }
    real_SetWindowPos(h, NULL, x, y, wr.right - wr.left, wr.bottom - wr.top + ch + gap, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void trend_setup(void)
{
    BYTE *c = (BYTE *)TICK_CALL;
    DWORD old;
    g_trend = GetPrivateProfileIntA("Treasury", "Chart", 1, g_ini) != 0;
    if (!g_trend) return;
    if (c[0] != 0xE8 || TICK_CALL + 5 + *(DWORD *)(c + 1) != TICK_FN) {
        log_line("update_time call not found; no Treasurer chart");
        g_trend = 0;
        return;
    }
    VirtualProtect(c, 5, PAGE_EXECUTE_READWRITE, &old);
    *(DWORD *)(c + 1) = (DWORD)(ULONG_PTR)trend_tick - (TICK_CALL + 5);
    VirtualProtect(c, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), c, 5);
}

/* ---- window frames ------------------------------------------------------------------------------ */
#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#define C2_DWMWA_WINDOW_CORNER_PREFERENCE 33
#define C2_DWMWA_BORDER_COLOR 34
#define C2_DWMWA_CAPTION_COLOR 35
#define C2_DWMWA_TEXT_COLOR 36

static void style_frame(HWND h)
{
    BOOL dark = TRUE;
    int corner = 2;                                   /* DWMWCP_ROUND */
    COLORREF cap = RGB(0x4A, 0x16, 0x12);             /* imperial: deep Roman red */
    COLORREF txt = RGB(0xF0, 0xD0, 0x8A);             /* gold */
    COLORREF brd = RGB(0xB8, 0x8A, 0x3C);
    LONG st = GetWindowLongA(h, GWL_STYLE);
    if (!g_theme || (st & WS_CHILD) || !(st & WS_CAPTION)) return;
    DwmSetWindowAttribute(h, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
    DwmSetWindowAttribute(h, C2_DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    if (g_theme == 2) {
        DwmSetWindowAttribute(h, C2_DWMWA_CAPTION_COLOR, &cap, sizeof cap);
        DwmSetWindowAttribute(h, C2_DWMWA_TEXT_COLOR, &txt, sizeof txt);
        DwmSetWindowAttribute(h, C2_DWMWA_BORDER_COLOR, &brd, sizeof brd);
    }
}

/* Ordinary dialogs (New Game, Rome, advisers' reports ...): MS Sans Serif -> Segoe UI at the same
 * pixel height, so the layout made for the old font still fits. */
static HFONT g_ui_font[4];
static LONG g_ui_font_h[4];

static BOOL CALLBACK set_font_child(HWND c, LPARAM f) { SendMessageA(c, WM_SETFONT, (WPARAM)f, FALSE); return TRUE; }

static void modern_font(HWND h)
{
    HFONT old = (HFONT)SendMessageA(h, WM_GETFONT, 0, 0);
    LOGFONTA lf;
    HFONT f = NULL;
    int i;
    if (!g_theme || !old || GetObjectA(old, sizeof lf, &lf) != sizeof lf) return;
    if (_stricmp(lf.lfFaceName, "MS Sans Serif") && _stricmp(lf.lfFaceName, "Microsoft Sans Serif") &&
        _stricmp(lf.lfFaceName, "MS Shell Dlg") && _stricmp(lf.lfFaceName, "Helv")) return;
    for (i = 0; i < 4 && g_ui_font[i]; i++) if (g_ui_font_h[i] == lf.lfHeight) { f = g_ui_font[i]; break; }
    if (!f) {
        lstrcpyA(lf.lfFaceName, "Segoe UI");
        lf.lfQuality = CLEARTYPE_QUALITY;
        f = CreateFontIndirectA(&lf);
        if (!f) return;
        if (i < 4) { g_ui_font[i] = f; g_ui_font_h[i] = lf.lfHeight; }
    }
    SendMessageA(h, WM_SETFONT, (WPARAM)f, FALSE);
    EnumChildWindows(h, set_font_child, (LPARAM)f);
    real_InvalidateRect(h, NULL, TRUE);
}

/* ---- every other dialog of the game in the imperial style ([Style] Dialogs; design/imperial_ui.md)
 * The dialog keeps its layout but is enlarged by k (its client factor becomes g_s * k, so what the
 * game paints into it, the controls it moves and the mouse all stay in step); its Windows frame
 * becomes a drawn one (WM_NCCALCSIZE / WM_NCPAINT: the client is untouched), the client parchment
 * (WM_CTLCOLOR* hand out a brush of the background, aligned to each control), etched boxes gold
 * cards, push buttons red marble pills (NM_CUSTOMDRAW) and spin arrows red steppers. */
#define PROP_BOX  "c2hd.box"
#define PROP_SPIN "c2hd.spin"
#define PROP_CELL "c2hd.cell"
#define PROP_WREATH "c2hd.wreath"
static int g_skin_on = 1, g_skin_pct = 150;

static Skin *skin_slot(void)
{
    int i;
    for (i = 0; i < MAXSKIN; i++) if (!g_skin[i].hwnd) return &g_skin[i];
    return NULL;
}

static HFONT scaled_font(HFONT f, double k)
{
    static struct { HFONT from, to; int pct; } cache[24];
    static int n;
    LOGFONTA lf;
    int i, pct = (int)(k * 100 + 0.5);
    HFONT nf;
    if (!f) return NULL;
    for (i = 0; i < n; i++) if (cache[i].from == f && cache[i].pct == pct) return cache[i].to;
    if (GetObjectA(f, sizeof lf, &lf) != sizeof lf) return NULL;
    {   /* the cell height (ascent + descent) grows by k, so text still fits its control */
        HDC dc = GetDC(NULL);
        TEXTMETRICA tm;
        HGDIOBJ o = SelectObject(dc, f);
        int want, h0;
        GetTextMetricsA(dc, &tm);
        want = (int)floor(tm.tmHeight * k + 0.5);
        h0 = lf.lfHeight < 0 ? -lf.lfHeight : lf.lfHeight;
        lf.lfHeight = -(LONG)floor(h0 * k + 0.5);
        lf.lfWidth = 0;
        lf.lfQuality = CLEARTYPE_QUALITY;
        for (;;) {
            nf = CreateFontIndirectA(&lf);
            if (!nf) break;
            SelectObject(dc, nf);
            GetTextMetricsA(dc, &tm);
            if (tm.tmHeight <= want || -lf.lfHeight <= h0) break;
            SelectObject(dc, f);
            DeleteObject(nf);
            lf.lfHeight++;
        }
        SelectObject(dc, o);
        ReleaseDC(NULL, dc);
    }
    if (nf && n < 24) { cache[n].from = f; cache[n].to = nf; cache[n].pct = pct; n++; }
    return nf;
}

static void child_rect(HWND dlg, HWND c, RECT *r)   /* real client coordinates of the dialog */
{
    POINT a, b;
    real_GetWindowRect(c, r);
    a.x = r->left; a.y = r->top; b.x = r->right; b.y = r->bottom;
    real_ScreenToClient(dlg, &a); real_ScreenToClient(dlg, &b);
    r->left = a.x; r->top = a.y; r->right = b.x; r->bottom = b.y;
}

typedef struct { HWND dlg; ImpBox b[48]; int n; unsigned sig; } BoxList;

static BOOL CALLBACK collect_box(HWND c, LPARAM lp)
{
    BoxList *L = (BoxList *)lp;
    int kind = (int)(INT_PTR)GetPropA(c, PROP_BOX);
    RECT r;
    if (!kind || GetParent(c) != L->dlg) return TRUE;
    child_rect(L->dlg, c, &r);
    L->sig = L->sig * 131u + (unsigned)(r.left * 7 + r.top * 13 + r.right * 17 + r.bottom * 19 + kind) + (IsWindowVisible(c) ? 1u : 0u);
    if (kind >= IMPB_LABEL && !IsWindowVisible(c)) return TRUE;
    if (L->n < 48) { L->b[L->n].r = r; L->b[L->n].kind = kind; L->n++; }
    return TRUE;
}

static int box_area_desc(const void *a, const void *b)
{
    const ImpBox *x = (const ImpBox *)a, *y = (const ImpBox *)b;
    long ax = (long)(x->r.right - x->r.left) * (x->r.bottom - x->r.top), ay = (long)(y->r.right - y->r.left) * (y->r.bottom - y->r.top);
    return ax < ay ? 1 : ax > ay ? -1 : 0;
}

static void skin_free_bg(Skin *s)
{
    if (s->bg_brush) { DeleteObject(s->bg_brush); s->bg_brush = NULL; }
    if (s->bg_dc) { SelectObject(s->bg_dc, s->bg_old); DeleteDC(s->bg_dc); s->bg_dc = NULL; }
    if (s->bg_bmp) { DeleteObject(s->bg_bmp); s->bg_bmp = NULL; }
}

static HBITMAP dib32(int w, int h)
{
    BITMAPINFO bi;
    void *bits;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    return CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
}

/* Picture cells the game sizes itself (the Merchant's goods icons: logical pixels, so enlarged with
 * the layer) can run into the text beside them, laid out in dialog units.  Such text starts after
 * the cell instead, and keeps room for what it says. */
typedef struct { HWND dlg; RECT cell[64]; int n; float u; } Cells;

static BOOL CALLBACK collect_cell(HWND c, LPARAM lp)
{
    Cells *C = (Cells *)lp;
    if (GetParent(c) == C->dlg && (int)(INT_PTR)GetPropA(c, PROP_BOX) == IMPB_INSET && IsWindowVisible(c) && C->n < 64)
        child_rect(C->dlg, c, &C->cell[C->n++]);
    return TRUE;
}

static BOOL CALLBACK clear_cell(HWND c, LPARAM lp)
{
    Cells *C = (Cells *)lp;
    char cls[16];
    RECT r;
    int i, left, t, gap = (int)(C->u * 3 + 0.5);
    if (GetParent(c) != C->dlg || !IsWindowVisible(c) || GetPropA(c, PROP_BOX) || !GetClassNameA(c, cls, sizeof cls) || _stricmp(cls, "Static")) return TRUE;
    t = GetWindowLongA(c, GWL_STYLE) & SS_TYPEMASK;
    if (t != SS_LEFT && t != SS_LEFTNOWORDWRAP && t != SS_SIMPLE) return TRUE;
    child_rect(C->dlg, c, &r);
    left = r.left;
    for (i = 0; i < C->n; i++) {
        RECT *k = &C->cell[i];
        int ov = (r.bottom < k->bottom ? r.bottom : k->bottom) - (r.top > k->top ? r.top : k->top);
        if (ov * 2 >= r.bottom - r.top && k->left <= r.left && k->right + gap > left) left = k->right + gap;
    }
    if (left > r.left) {
        char txt[160];
        SIZE sz = { 0, 0 };
        HDC dc = GetDC(c);
        HGDIOBJ o = SelectObject(dc, (HFONT)SendMessageA(c, WM_GETFONT, 0, 0));
        int n = GetWindowTextA(c, txt, sizeof txt), right = r.right;
        GetTextExtentPoint32A(dc, txt, n, &sz);
        SelectObject(dc, o);
        ReleaseDC(c, dc);
        if (right < left + sz.cx + 2) right = left + sz.cx + 2;
        real_SetWindowPos(c, NULL, left, r.top, right - left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
    }
    return TRUE;
}

static void skin_unoverlap(Skin *s)
{
    Cells C;
    C.dlg = s->hwnd; C.n = 0; C.u = s->u;
    EnumChildWindows(s->hwnd, collect_cell, (LPARAM)&C);
    if (C.n) EnumChildWindows(s->hwnd, clear_cell, (LPARAM)&C);
}

/* the parchment with the boxes, rebuilt when the size or a box moves; 1 if it changed */
static int skin_bg(Skin *s)
{
    RECT rc;
    BoxList L;
    real_GetClientRect(s->hwnd, &rc);
    if (rc.right < 1 || rc.bottom < 1) return 0;
    L.dlg = s->hwnd; L.n = 0; L.sig = (unsigned)(rc.right * 31 + rc.bottom);
    EnumChildWindows(s->hwnd, collect_box, (LPARAM)&L);
    if (s->bg_dc && s->bw == rc.right && s->bh == rc.bottom && s->sig == L.sig) return 0;
    skin_free_bg(s);
    if (!s->tab) skin_unoverlap(s);
    s->bg_bmp = dib32(rc.right, rc.bottom);
    if (!s->bg_bmp) return 0;
    s->bg_dc = CreateCompatibleDC(NULL);
    s->bg_old = (HBITMAP)SelectObject(s->bg_dc, s->bg_bmp);
    qsort(L.b, L.n, sizeof L.b[0], box_area_desc);
    imp_dlg_back(s->bg_dc, rc.right, rc.bottom, s->u, L.b, L.n);
    if (s->tab) imp_dlg_table(s->bg_dc, s->u, (const ImpTable *)s->tab);
    GdiFlush();
    s->bg_brush = CreatePatternBrush(s->bg_bmp);
    s->bw = rc.right; s->bh = rc.bottom; s->sig = L.sig;
    return 1;
}

static void skin_frame_paint(Skin *s)
{
    RECT wr, cr;
    HDC wdc, mdc;
    HBITMAP bmp, old;
    POINT o = { 0, 0 };
    int W, H;
    wchar_t title[96];
    real_GetWindowRect(s->hwnd, &wr);
    W = wr.right - wr.left; H = wr.bottom - wr.top;
    if (W < 1 || H < 1) return;
    GetWindowTextW(s->hwnd, title, 96);
    wdc = GetWindowDC(s->hwnd);
    if (!wdc) return;
    mdc = CreateCompatibleDC(wdc);
    bmp = dib32(W, H);
    if (mdc && bmp) {
        old = (HBITMAP)SelectObject(mdc, bmp);
        imp_dlg_frame(mdc, W, H, s->top, s->side, s->bottom, s->u, title, s->has_close ? s->close_state : -1);
        GdiFlush();
        real_GetClientRect(s->hwnd, &cr);
        real_ClientToScreen(s->hwnd, &o);
        OffsetRect(&cr, o.x - wr.left, o.y - wr.top);
        ExcludeClipRect(wdc, cr.left, cr.top, cr.right, cr.bottom);
        BitBlt(wdc, 0, 0, W, H, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, old);
    }
    if (bmp) DeleteObject(bmp);
    if (mdc) DeleteDC(mdc);
    ReleaseDC(s->hwnd, wdc);
}

static void skin_redraw_frame(Skin *s) { RedrawWindow(s->hwnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE | RDW_NOCHILDREN); }

/* the background behind a child, into its DC at 0,0 */
static void skin_under(Skin *s, HWND c, HDC dc, int w, int h)
{
    RECT r;
    skin_bg(s);
    child_rect(s->hwnd, c, &r);
    if (s->bg_dc) BitBlt(dc, 0, 0, w, h, s->bg_dc, r.left, r.top, SRCCOPY);
}

static LRESULT CALLBACK spin_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    WNDPROC old = (WNDPROC)GetPropA(h, PROP_SPIN);
    Skin *s = find_skin(GetParent(h));
    if (!old) return DefWindowProcA(h, m, wp, lp);
    if (m == WM_NCDESTROY) {
        SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)old);
        RemovePropA(h, PROP_SPIN);
        return CallWindowProcA(old, h, m, wp, lp);
    }
    if (s && (m == WM_PAINT || m == WM_PRINTCLIENT)) {
        PAINTSTRUCT ps;
        RECT rc;
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : (HDC)wp, mdc;
        HBITMAP bmp, ob;
        int horz = (GetWindowLongA(h, GWL_STYLE) & UDS_HORZ) != 0, pressed = 0;
        real_GetClientRect(h, &rc);
        if (GetCapture() == h && (GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
            POINT p;
            real_GetCursorPos(&p); real_ScreenToClient(h, &p);
            pressed = horz ? (p.x >= rc.right / 2 ? 1 : 2) : (p.y < rc.bottom / 2 ? 1 : 2);
        }
        mdc = CreateCompatibleDC(dc);
        bmp = dib32(rc.right, rc.bottom);
        if (mdc && bmp) {
            ob = (HBITMAP)SelectObject(mdc, bmp);
            skin_under(s, h, mdc, rc.right, rc.bottom);
            imp_dlg_spin(mdc, rc.right, rc.bottom, s->u, horz, pressed, !IsWindowEnabled(h));
            GdiFlush();
            BitBlt(dc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
            SelectObject(mdc, ob);
        }
        if (bmp) DeleteObject(bmp);
        if (mdc) DeleteDC(mdc);
        if (m == WM_PAINT) EndPaint(h, &ps);
        return 0;
    }
    if (s && m == WM_ERASEBKGND) return 1;
    if (s && (m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_CAPTURECHANGED)) {
        LRESULT r = CallWindowProcA(old, h, m, wp, lp);
        real_InvalidateRect(h, NULL, FALSE);
        return r;
    }
    return CallWindowProcA(old, h, m, wp, lp);
}

static LRESULT skin_button_draw(Skin *s, NMCUSTOMDRAW *cd)
{
    RECT rc;
    HDC mdc;
    HBITMAP bmp, ob;
    wchar_t t[64];
    int st = 0, w, h;
    if (cd->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
    rc = cd->rc; w = rc.right - rc.left; h = rc.bottom - rc.top;
    if (w < 1 || h < 1) return CDRF_DODEFAULT;
    GetWindowTextW(cd->hdr.hwndFrom, t, 64);
    if (cd->uItemState & CDIS_SELECTED) st |= IMPS_PRESSED;
    if (cd->uItemState & CDIS_HOT) st |= IMPS_HOT;
    if (cd->uItemState & CDIS_DISABLED) st |= IMPS_DISABLED;
    if (SendMessageA(cd->hdr.hwndFrom, BM_GETSTATE, 0, 0) & BST_PUSHED) st |= IMPS_PRESSED;
    if (GetWindowLongA(cd->hdr.hwndFrom, GWL_STYLE) & BS_DEFPUSHBUTTON) st |= IMPS_DEFAULT;
    if (GetPropA(cd->hdr.hwndFrom, PROP_WREATH)) st |= IMPS_WREATH;
    mdc = CreateCompatibleDC(cd->hdc);
    bmp = dib32(w, h);
    if (mdc && bmp) {
        ob = (HBITMAP)SelectObject(mdc, bmp);
        skin_under(s, cd->hdr.hwndFrom, mdc, w, h);
        imp_dlg_button(mdc, w, h, s->u, t, st);
        GdiFlush();
        BitBlt(cd->hdc, rc.left, rc.top, w, h, mdc, 0, 0, SRCCOPY);
        SelectObject(mdc, ob);
    }
    if (bmp) DeleteObject(bmp);
    if (mdc) DeleteDC(mdc);
    return CDRF_SKIPDEFAULT;
}

static void skin_size(Skin *s, int cw, int ch, int *W, int *H)   /* outer size for a real client size */
{
    *W = cw + 2 * s->side; *H = ch + s->top + s->bottom;
}

static LRESULT CALLBACK skin_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    Skin *s = find_skin(h);
    WNDPROC old;
    if (!s) return DefWindowProcA(h, m, wp, lp);
    old = s->old;
    switch (m) {
    case WM_NCCALCSIZE: {
        RECT *r = wp ? &((NCCALCSIZE_PARAMS *)lp)->rgrc[0] : (RECT *)lp;
        r->left += s->side; r->right -= s->side; r->top += s->top; r->bottom -= s->bottom;
        if (r->right < r->left) r->right = r->left;
        if (r->bottom < r->top) r->bottom = r->top;
        return 0;
    }
    case WM_NCPAINT:
        skin_frame_paint(s);
        return 0;
    case WM_C2HD_MERCH:   /* the game showed or hid a source picture */
        if (s->tab) {
            MSG mm;
            while (PeekMessageA(&mm, h, WM_C2HD_MERCH, WM_C2HD_MERCH, PM_REMOVE)) {}
            merch_rows(s);
            skin_free_bg(s);
            RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        }
        return 0;
    case WM_NCACTIVATE:
        return CallWindowProcA(old, h, m, wp, -1);   /* -1: no default frame painting */
    case WM_SETTEXT: {
        LRESULT r = CallWindowProcA(old, h, m, wp, lp);
        skin_redraw_frame(s);
        return r;
    }
    case WM_NCHITTEST: {
        RECT wr;
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        real_GetWindowRect(h, &wr);
        x -= wr.left; y -= wr.top;
        if (x < 0 || y < 0 || x >= wr.right - wr.left || y >= wr.bottom - wr.top) break;
        if (s->has_close && imp_dlg_close_hit(wr.right - wr.left, s->top, s->u, x, y)) return HTCLOSE;
        if (y < s->top) return HTCAPTION;
        if (x < s->side || x >= wr.right - wr.left - s->side || y >= wr.bottom - wr.top - s->bottom) return HTBORDER;
        break;
    }
    case WM_NCMOUSEMOVE: {
        int st = wp == HTCLOSE ? (s->close_state == 2 ? 2 : 1) : 0;
        if (st != s->close_state) { s->close_state = st; skin_redraw_frame(s); }
        if (st) {
            TRACKMOUSEEVENT te;
            te.cbSize = sizeof te; te.dwFlags = TME_LEAVE | TME_NONCLIENT; te.hwndTrack = h; te.dwHoverTime = 0;
#ifndef C2HD_TEST
            TrackMouseEvent(&te);
#endif
        }
        break;
    }
    case WM_NCMOUSELEAVE:
        if (s->close_state) { s->close_state = 0; skin_redraw_frame(s); }
        break;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (wp == HTCLOSE) { s->close_state = 2; skin_redraw_frame(s); return 0; }
        if (m == WM_NCLBUTTONDBLCLK && wp == HTCAPTION) return 0;
        break;
    case WM_NCLBUTTONUP:
        if (wp == HTCLOSE && s->close_state == 2) {
            s->close_state = 1; skin_redraw_frame(s);
            PostMessageA(h, WM_SYSCOMMAND, SC_CLOSE, 0);
            return 0;
        }
        if (s->close_state) { s->close_state = 0; skin_redraw_frame(s); }
        break;
    case WM_WINDOWPOSCHANGING: {   /* a size from the game (its own frame, logical): re-derive ours */
        WINDOWPOS *p = (WINDOWPOS *)lp;
        if (!s->sizing && !(p->flags & SWP_NOSIZE)) {
            int cw = (int)((p->cx - s->ncw) * s->k + 0.5), ch = (int)((p->cy - s->nch) * s->k + 0.5), W, H;
            if (cw < 1) cw = 1;
            if (ch < 1) ch = 1;
            skin_size(s, cw, ch, &W, &H);
            if (!(p->flags & SWP_NOMOVE)) { p->x -= (W - p->cx) / 2; p->y -= (H - p->cy) / 2; }
            p->cx = W; p->cy = H;
        }
        break;
    }
    case WM_ERASEBKGND:
        if (skin_bg(s)) RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
        if (s->bg_dc) {
            BitBlt((HDC)wp, 0, 0, s->bw, s->bh, s->bg_dc, 0, 0, SRCCOPY);
            return 1;
        }
        break;
    case WM_CTLCOLORDLG:
        skin_bg(s);
        if (s->bg_brush) { SetBrushOrgEx((HDC)wp, 0, 0, NULL); return (LRESULT)s->bg_brush; }
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        RECT r;
        skin_bg(s);
        if (!s->bg_brush) break;
        child_rect(h, (HWND)lp, &r);
        SetBkMode((HDC)wp, TRANSPARENT);
        SetTextColor((HDC)wp, IsWindowEnabled((HWND)lp) ? RGB(0x2E, 0x24, 0x18) : RGB(0x9A, 0x8A, 0x70));
        SetBrushOrgEx((HDC)wp, -r.left, -r.top, NULL);
        return (LRESULT)s->bg_brush;
    }
    case WM_CTLCOLOREDIT: {
        static HBRUSH cream;
        if (!cream) cream = CreateSolidBrush(RGB(0xFB, 0xF7, 0xEC));
        SetBkColor((HDC)wp, RGB(0xFB, 0xF7, 0xEC));
        SetTextColor((HDC)wp, RGB(0x2E, 0x24, 0x18));
        return (LRESULT)cream;
    }
    case WM_NOTIFY: {
        NMHDR *n = (NMHDR *)lp;
        char cls[16];
        if (n && n->code == NM_CUSTOMDRAW && GetClassNameA(n->hwndFrom, cls, sizeof cls) && !_stricmp(cls, "Button")) {
            LONG bs = GetWindowLongA(n->hwndFrom, GWL_STYLE) & BS_TYPEMASK;
            if (bs == BS_PUSHBUTTON || bs == BS_DEFPUSHBUTTON) return skin_button_draw(s, (NMCUSTOMDRAW *)lp);
        }
        break;
    }
    case WM_NCDESTROY:
        SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)old);
        skin_free_bg(s);
        free(s->tab);
        ZeroMemory(s, sizeof *s);
        if (g_nskin > 0) g_nskin--;
        return CallWindowProcA(old, h, m, wp, lp);
    }
    return CallWindowProcA(old, h, m, wp, lp);
}

typedef struct { HWND dlg; double k; } ScaleKids;

static BOOL CALLBACK skin_child(HWND c, LPARAM lp)
{
    ScaleKids *sk = (ScaleKids *)lp;
    RECT r;
    char cls[32];
    LONG st, ex;
    HFONT f;
    int kind = 0;
    if (GetParent(c) != sk->dlg) return TRUE;
    child_rect(sk->dlg, c, &r);
    real_SetWindowPos(c, NULL, (int)floor(r.left * sk->k + 0.5), (int)floor(r.top * sk->k + 0.5),
                      (int)floor(r.right * sk->k + 0.5) - (int)floor(r.left * sk->k + 0.5),
                      (int)floor(r.bottom * sk->k + 0.5) - (int)floor(r.top * sk->k + 0.5), SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
    if ((f = scaled_font((HFONT)SendMessageA(c, WM_GETFONT, 0, 0), sk->k)) != NULL) SendMessageA(c, WM_SETFONT, (WPARAM)f, FALSE);
    GetClassNameA(c, cls, sizeof cls);
    st = GetWindowLongA(c, GWL_STYLE); ex = GetWindowLongA(c, GWL_EXSTYLE);
    if (!_stricmp(cls, "Static")) {
        int t = st & SS_TYPEMASK;
        if (t == SS_ETCHEDFRAME || t == SS_ETCHEDHORZ || t == SS_ETCHEDVERT) kind = IMPB_CARD;
        else if (t == SS_BLACKFRAME || t == SS_GRAYFRAME || t == SS_WHITEFRAME || t == SS_BLACKRECT || t == SS_GRAYRECT || t == SS_WHITERECT) kind = IMPB_INSET;
        else if (t == SS_LEFT || t == SS_CENTER || t == SS_RIGHT || t == SS_SIMPLE || t == SS_LEFTNOWORDWRAP) {
            if (st & SS_SUNKEN) kind = IMPB_LABEL;
            else if ((st & WS_BORDER) || (ex & (WS_EX_STATICEDGE | WS_EX_CLIENTEDGE))) kind = IMPB_FIELD;
        }
        if (t == SS_SIMPLE) SetWindowLongA(c, GWL_STYLE, (st & ~SS_TYPEMASK) | SS_LEFTNOWORDWRAP);   /* SS_SIMPLE paints opaque */
        if (kind == IMPB_CARD) ShowWindow(c, SW_HIDE);   /* drawn on the parchment instead (the game draws into insets) */
        else if (kind) {
            SetWindowLongA(c, GWL_STYLE, st & ~(SS_SUNKEN | WS_BORDER));
            SetWindowLongA(c, GWL_EXSTYLE, ex & ~(WS_EX_STATICEDGE | WS_EX_CLIENTEDGE));
            real_SetWindowPos(c, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
        if (kind) SetPropA(c, PROP_BOX, (HANDLE)(INT_PTR)kind);
    } else if (!_stricmp(cls, "msctls_updown32")) {
        if (!GetPropA(c, PROP_SPIN)) {
            SetPropA(c, PROP_SPIN, (HANDLE)GetWindowLongPtrA(c, GWLP_WNDPROC));
            SetWindowLongPtrA(c, GWLP_WNDPROC, (LONG_PTR)spin_proc);
        }
    } else if (!_stricmp(cls, "Button") && (st & BS_TYPEMASK) == BS_GROUPBOX) {
        SetPropA(c, PROP_BOX, (HANDLE)(INT_PTR)IMPB_CARD);
    }
    return TRUE;
}

static int has_child(HWND h) { int kids = 0; EnumChildWindows(h, any_child, (LPARAM)&kids); return kids; }

/* ---- the Merchant (INDUSTRY_0) as a ruled table: Good | Production / Source | In storage | Status ----
 * The game draws each goods / source icon into its own 18 x 18 cell (GetDC on statics 1088..1103, a
 * 16 x 16 picture at 1,1), so the cells can move into table rows and the pictures follow. */
static const int merch_prod[8] = { 1021, 1027, 1028, 1035, 1036, 1037, 1038, 1039 };

/* an icon cell: the game paints the middle; the 1-pixel ring round it is the tile behind */
static LRESULT CALLBACK cell_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    WNDPROC old = (WNDPROC)GetPropA(h, PROP_CELL);
    Skin *s = find_skin(GetParent(h));
    if (!old) return DefWindowProcA(h, m, wp, lp);
    if (m == WM_NCDESTROY) {
        SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)old);
        RemovePropA(h, PROP_CELL);
        return CallWindowProcA(old, h, m, wp, lp);
    }
    if (s && m == WM_WINDOWPOSCHANGED && (((WINDOWPOS *)lp)->flags & (SWP_SHOWWINDOW | SWP_HIDEWINDOW)) && s->tab) {
        int id = GetDlgCtrlID(h);
        if (id >= 1096 && id <= 1103) PostMessageA(GetParent(h), WM_C2HD_MERCH, 0, 0);
    }
    if (s && m == WM_ERASEBKGND) return 1;
    if (s && m == WM_PAINT) {
        PAINTSTRUCT ps;
        RECT rc;
        HDC dc = BeginPaint(h, &ps), mdc = CreateCompatibleDC(dc);
        HBITMAP bmp, ob;
        double f = cf(h);
        real_GetClientRect(h, &rc);
        bmp = dib32(rc.right, rc.bottom);
        if (mdc && bmp) {
            ob = (HBITMAP)SelectObject(mdc, bmp);
            skin_under(s, h, mdc, rc.right, rc.bottom);
            ExcludeClipRect(dc, (int)floor(f + 0.5), (int)floor(f + 0.5), (int)floor(17 * f + 0.5), (int)floor(17 * f + 0.5));
            BitBlt(dc, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
            SelectObject(mdc, ob);
        }
        if (bmp) DeleteObject(bmp);
        if (mdc) DeleteDC(mdc);
        EndPaint(h, &ps);
        return 0;
    }
    return CallWindowProcA(old, h, m, wp, lp);
}

/* HD pictures for the Merchant's cells (Game\art\ui\<name>.png): a good by its row's name; a source
 * (camel = overland, ship = by sea) by the game's own 16 x 16 picture, known by a hash of its pixels */
static const struct { unsigned hash; const char *name; } g_src_art[] = {
    { 0xD63CC041u, "camel" },   /* overland (Cisalpine Gaul, Macedonia) */
    { 0xD9686E13u, "ship" },    /* by sea (Trade Route, Latium) */
    { 0, NULL }
};

static const char *cell_art(HWND c, char *name, int n)
{
    HWND dlg = GetParent(c);
    int id = GetDlgCtrlID(c), i, k;
    char t[32];
    name[0] = 0;
    if (id >= 1088 && id <= 1095) {
        k = GetWindowTextA(GetDlgItem(dlg, 1013 + id - 1088), t, sizeof t);
        _snprintf(name, n, "good_");
        for (i = 0; i < k && 5 + i < n - 1; i++) name[5 + i] = (char)tolower((unsigned char)t[i]);
        name[5 + i] = 0;
    } else if (id >= 1096 && id <= 1103) {
        unsigned hh = (unsigned)(UINT_PTR)GetPropA(c, "c2hd.hash");
        if (!hh) return imp_art_icon(NULL, 0, 0, 0, 0, "camel") && imp_art_icon(NULL, 0, 0, 0, 0, "ship") ? "?" : NULL;
        for (i = 0; g_src_art[i].name; i++) if (g_src_art[i].hash == hh) { _snprintf(name, n, "%s", g_src_art[i].name); break; }
    } else return NULL;
    name[n - 1] = 0;
    return name[0] && imp_art_icon(NULL, 0, 0, 0, 0, name) ? name : NULL;
}

static int cell_hd(HWND c, HDC dst, HDC src, int sx, int sy, int w, int h)
{
    Skin *s;
    DIBSECTION ds;
    HBITMAP hb;
    RECT rc;
    char name[40];
    int id;
    if (!GetPropA(c, PROP_CELL) || w != 16 || h != 16 || !(s = find_skin(GetParent(c))) || !s->tab) return 0;
    id = GetDlgCtrlID(c);
    if (id >= 1096 && id <= 1103) {   /* which source picture is it */
        unsigned hh = 2166136261u;
        int x, y, stride;
        hb = (HBITMAP)GetCurrentObject(src, OBJ_BITMAP);
        if (!hb || GetObjectA(hb, sizeof ds, &ds) != sizeof ds || ds.dsBm.bmBitsPixel != 8 || !ds.dsBm.bmBits) return 0;
        stride = (ds.dsBm.bmWidth + 3) & ~3;
        if (sx < 0 || sy < 0 || sx + 16 > ds.dsBm.bmWidth || sy + 16 > (ds.dsBm.bmHeight < 0 ? -ds.dsBm.bmHeight : ds.dsBm.bmHeight)) return 0;
        for (y = 0; y < 16; y++)
            for (x = 0; x < 16; x++) { hh ^= ((const unsigned char *)ds.dsBm.bmBits)[(sy + y) * stride + sx + x]; hh *= 16777619u; }
        if (!hh) hh = 1;
        if ((unsigned)(UINT_PTR)GetPropA(c, "c2hd.hash") != hh) {
            char t[64] = "";
            GetWindowTextA(GetDlgItem(GetParent(c), merch_prod[id - 1096]), t, sizeof t);
            log_line("merchant source picture %08X ('%s')", hh, t);
            SetPropA(c, "c2hd.hash", (HANDLE)(UINT_PTR)hh);
        }
    }
    if (!cell_art(c, name, sizeof name) || name[0] == '?') return 0;
    real_GetClientRect(c, &rc);
    {
        HDC mdc = CreateCompatibleDC(dst);
        HBITMAP bmp = dib32(rc.right, rc.bottom), ob;
        int pad = rc.right / 18, ok = 0;
        if (mdc && bmp) {
            ob = (HBITMAP)SelectObject(mdc, bmp);
            skin_under(s, c, mdc, rc.right, rc.bottom);
            ok = imp_art_icon(mdc, pad, pad, rc.right - 2 * pad, rc.bottom - 2 * pad, name);
            GdiFlush();
            if (ok) {
                SelectClipRgn(dst, NULL);
                BitBlt(dst, 0, 0, rc.right, rc.bottom, mdc, 0, 0, SRCCOPY);
            }
            SelectObject(mdc, ob);
        }
        if (bmp) DeleteObject(bmp);
        if (mdc) DeleteDC(mdc);
        return ok;
    }
}

static int text_px(HWND c)   /* width of a control's text in its font */
{
    char t[160];
    SIZE sz = { 0, 0 };
    HDC dc;
    HGDIOBJ o;
    int n = GetWindowTextA(c, t, sizeof t);
    if (n <= 0) return 0;
    dc = GetDC(c);
    o = SelectObject(dc, (HFONT)SendMessageA(c, WM_GETFONT, 0, 0));
    GetTextExtentPoint32A(dc, t, n, &sz);
    SelectObject(dc, o);
    ReleaseDC(c, dc);
    return sz.cx;
}

static void put(HWND c, int x, int y, int w, int h)
{
    real_SetWindowPos(c, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
}

/* a text static across a whole row, centred vertically (SS_CENTERIMAGE) */
static void put_text(HWND c, int x0, int x1, int y0, int y1, int centre)
{
    LONG st = GetWindowLongA(c, GWL_STYLE);
    SetWindowLongA(c, GWL_STYLE, (st & ~SS_TYPEMASK) | (centre ? SS_CENTER : SS_LEFTNOWORDWRAP) | SS_CENTERIMAGE | SS_NOPREFIX);
    put(c, x0, y0, x1 - x0, y1 - y0);
}

static void sub_cell(HWND c);
static const char *cell_art(HWND c, char *name, int n);
static void put_cell(HWND c, RECT t, int f)   /* centred in its tile, at a whole-number scale f */
{
    int n = 18 * f;
    char art[40];
    SetPropA(c, "c2hd.f", (HANDLE)(INT_PTR)(f * 100));
    put(c, (t.left + t.right - n) / 2, (t.top + t.bottom - n) / 2, n, n);
    if (cell_art(c, art, sizeof art)) SetWindowRgn(c, NULL, FALSE);   /* an HD picture fills the cell */
    else SetWindowRgn(c, CreateRectRgn(2 * f, 2 * f, 16 * f, 16 * f), FALSE);   /* the game's picture without its black edge */
    sub_cell(c);
}

static void sub_cell(HWND c)   /* no frame of its own; the ring is the tile; tells the dialog when the game hides it */
{
    if (!GetPropA(c, PROP_CELL)) {
        LONG st = GetWindowLongA(c, GWL_STYLE);
        SetWindowLongA(c, GWL_STYLE, (st & ~SS_TYPEMASK) | SS_OWNERDRAW);   /* no frame of its own */
        SetPropA(c, PROP_CELL, (HANDLE)GetWindowLongPtrA(c, GWLP_WNDPROC));
        SetWindowLongPtrA(c, GWLP_WNDPROC, (LONG_PTR)cell_proc);
    }
}

typedef struct {
    ImpTable T;                  /* first: the skin draws it */
    int ncol, fi, tile_w, tile_h, ic;
} Merch;

/* where everything in the rows goes; a source picture shows only while the game keeps its cell visible */
static void merch_rows(Skin *s)
{
    Merch *M = (Merch *)s->tab;
    ImpTable *T = &M->T;
    HWND h = s->hwnd, c;
    float u = s->u;
    int i;
    T->ntile = 0; T->nicon = 0;
    for (i = 0; i < 8; i++) {
        int y0 = T->row[i], y1 = T->row[i + 1], cy = (y0 + y1) / 2;
        HWND src = GetDlgItem(h, 1096 + i);
        RECT t;
        t.left = T->col[0] + (int)(u * 6); t.right = t.left + M->tile_w; t.top = cy - M->tile_h / 2; t.bottom = t.top + M->tile_h;
        T->tile[T->ntile++] = t;
        put_cell(GetDlgItem(h, 1088 + i), t, M->fi);
        put_text(GetDlgItem(h, 1013 + i), t.right + (int)(u * 6), T->col[1] - (int)(u * 3), y0, y1, 0);
        c = GetDlgItem(h, merch_prod[i]);
        sub_cell(src);
        if (!(GetWindowLongA(src, GWL_STYLE) & WS_VISIBLE)) {
            put_text(c, T->col[1] + (int)(u * 4), T->col[2] - (int)(u * 4), y0, y1, M->ncol == 4);
        } else {
            t.left = T->col[1] + (int)(u * 6); t.right = t.left + M->tile_w;
            T->tile[T->ntile++] = t;
            put_cell(src, t, M->fi);
            put_text(c, t.right + (int)(u * 6), T->col[2] - (int)(u * 3), y0, y1, 0);
        }
        if (M->ncol == 4) {
            int k;
            for (k = 0; k < 2; k++) {
                RECT *ic = &T->icon[T->nicon];
                int c0 = T->col[2 + k];
                ic->left = c0 + (int)(u * 8); ic->top = cy - M->ic / 2; ic->right = ic->left + M->ic; ic->bottom = ic->top + M->ic;
                T->icon_kind[T->nicon] = k ? IMPI_HOUSE : IMPI_CRATE;
                put_text(GetDlgItem(h, (k ? 1048 : 1040) + i), ic->right + (int)(u * 6), T->col[3 + k] - (int)(u * 3), y0, y1, 0);
                T->nicon++;
            }
        }
    }
}

static int merchant_layout(Skin *s, MONITORINFO *mi)
{
    HWND h = s->hwnd, cell0 = GetDlgItem(h, 1088), exitb = GetDlgItem(h, 2), c;
    Merch *M;
    ImpTable *T;
    RECT cr, wr, br, cell;
    float u = s->u;
    int i, nw = 0, pw = 0, sw = 0, xw = 0, ncol;
    int cs, rh, head_h, mx, my, colw[4] = { 0, 0, 0, 0 }, tw, cw, ch, W, H, x, y, bw, bh;
    if (!cell0 || !exitb) return 0;
    for (i = 0; i < 8; i++)
        if (!GetDlgItem(h, 1013 + i) || !GetDlgItem(h, merch_prod[i]) || !GetDlgItem(h, 1088 + i) || !GetDlgItem(h, 1096 + i)) return 0;
    ncol = 2;
    if (GetDlgItem(h, 1040) && GetDlgItem(h, 1048)) {
        ncol = 4;
        for (i = 0; i < 8; i++) if (!GetDlgItem(h, 1040 + i) || !GetDlgItem(h, 1048 + i)) ncol = 2;
    }
    M = (Merch *)calloc(1, sizeof *M);
    if (!M) return 0;
    T = &M->T;
    M->ncol = ncol;
    /* the pictures at a whole-number scale about two thirds of the dialog's (crisp pixels, rows not too tall) */
    real_GetClientRect(cell0, &cell);
    M->fi = (int)floor(cell.bottom / 18.0 * 0.7 + 0.5);
    if (M->fi < 1) M->fi = 1;
    cs = 14 * M->fi;   /* what shows of a picture */
    {   /* the text a little larger than the game's */
        HFONT big = scaled_font((HFONT)SendMessageA(GetDlgItem(h, 1013), WM_GETFONT, 0, 0), 1.2);
        for (i = 0; big && i < 8; i++) {
            SendMessageA(GetDlgItem(h, 1013 + i), WM_SETFONT, (WPARAM)big, FALSE);
            SendMessageA(GetDlgItem(h, merch_prod[i]), WM_SETFONT, (WPARAM)big, FALSE);
            if (ncol == 4) {
                SendMessageA(GetDlgItem(h, 1040 + i), WM_SETFONT, (WPARAM)big, FALSE);
                SendMessageA(GetDlgItem(h, 1048 + i), WM_SETFONT, (WPARAM)big, FALSE);
            }
        }
    }
    /* what the columns have to hold (a source picture may or may not come: room for both) */
    for (i = 0; i < 8; i++) {
        nw = max(nw, text_px(GetDlgItem(h, 1013 + i)));
        pw = max(pw, text_px(GetDlgItem(h, merch_prod[i])));
        if (ncol == 4) {
            sw = max(sw, text_px(GetDlgItem(h, 1040 + i)));
            xw = max(xw, text_px(GetDlgItem(h, 1048 + i)));
        }
    }
    M->tile_w = cs + (int)(u * 18); M->tile_h = cs + (int)(u * 7);
    rh = M->tile_h + (int)(u * 6);
    head_h = (int)(u * 22);
    M->ic = (int)(u * 15);
    colw[0] = (int)(u * 6) + M->tile_w + (int)(u * 6) + nw + (int)(u * 8);
    colw[1] = (int)(u * 6) + M->tile_w + (int)(u * 6) + pw + (int)(u * 8);
    colw[0] = max(colw[0], (int)(4 * head_h * 0.5 * 0.75) + (int)(u * 12));
    colw[1] = max(colw[1], (int)(19 * head_h * 0.5 * 0.68) + (int)(u * 12));
    if (ncol == 4) {
        colw[2] = (int)(u * 8) + M->ic + (int)(u * 6) + sw + (int)(u * 10);
        colw[3] = (int)(u * 8) + M->ic + (int)(u * 6) + xw + (int)(u * 10);
        colw[2] = max(colw[2], (int)(10 * head_h * 0.5 * 0.70) + (int)(u * 12));
        colw[3] = max(colw[3], (int)(19 * head_h * 0.5 * 0.68) + (int)(u * 12));
    }
    mx = (int)(u * 16); my = (int)(u * 14);
    tw = colw[0] + colw[1] + colw[2] + colw[3];
    real_GetClientRect(h, &cr);
    cw = max(cr.right, tw + 2 * mx);
    {   /* spare width goes to the columns in step with their size */
        int spare = cw - 2 * mx - tw, k, given = 0;
        for (k = 0; k < ncol; k++) { int add = (int)((double)spare * colw[k] / tw); colw[k] += add; given += add; }
        colw[ncol - 1] += spare - given;
    }
    real_GetClientRect(exitb, &br);
    bw = br.right + (int)(u * 26); bh = br.bottom + (int)(u * 8);
    ch = my + head_h + 8 * rh + (int)(u * 14) + bh + (int)(u * 8);
    /* the table */
    T->r.left = mx; T->r.top = my; T->ncol = ncol;
    T->col[0] = mx;
    for (i = 0; i < ncol; i++) T->col[i + 1] = T->col[i] + colw[i];
    T->r.right = T->col[ncol];
    T->head[0] = L"GOOD";
    if (ncol == 4) { T->head[1] = L"PRODUCTION / SOURCE"; T->head[2] = L"IN STORAGE"; T->head[3] = L"STATUS / FACILITIES"; }
    else T->head[1] = L"SOURCE / STATUS";
    T->head_h = head_h;
    T->nrow = 8;
    for (i = 0; i <= 8; i++) T->row[i] = my + head_h + i * rh;
    T->r.bottom = T->row[8];
    s->tab = (struct ImpTableTag *)M;
    merch_rows(s);
    /* the group frame round the table becomes the card; Exit below, in its wreath */
    for (c = GetWindow(h, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
        if ((int)(INT_PTR)GetPropA(c, PROP_BOX) == IMPB_CARD)
            put(c, mx - (int)(u * 7), my - (int)(u * 7), T->r.right - T->r.left + (int)(u * 14), T->r.bottom - T->r.top + (int)(u * 14));
    put(exitb, (cw - bw) / 2, T->r.bottom + (int)(u * 14), bw, bh);
    SetPropA(exitb, PROP_WREATH, (HANDLE)1);
    /* the dialog's new size, about the same centre */
    skin_size(s, cw, ch, &W, &H);
    real_GetWindowRect(h, &wr);
    x = (wr.left + wr.right) / 2 - W / 2; y = (wr.top + wr.bottom) / 2 - H / 2;
    if (x + W > mi->rcWork.right) x = mi->rcWork.right - W;
    if (y + H > mi->rcWork.bottom) y = mi->rcWork.bottom - H;
    if (x < mi->rcWork.left) x = mi->rcWork.left;
    if (y < mi->rcWork.top) y = mi->rcWork.top;
    s->sizing = 1;
    real_SetWindowPos(h, NULL, x, y, W, H, SWP_NOZORDER | SWP_NOACTIVATE);
    s->sizing = 0;
    log_line("merchant table: %d columns, %dx%d, widths %d %d %d %d, row %d, pictures x%d", ncol, cw, ch, colw[0], colw[1], colw[2], colw[3], rh, M->fi);
    return 1;
}

static void skin_attach(HWND h)
{
    Skin *s;
    RECT wr, cr;
    MONITORINFO mi;
    HWND own = GetWindow(h, GW_OWNER);
    ScaleKids sk;
    LONG st, ex;
    double k;
    int cw, ch, W, H, x, y, ww, wh, corner = 1;
    DWORD none = 0xFFFFFFFE;   /* DWMWA_COLOR_NONE */
    HFONT f;
    if (!g_skin_on || !g_theme || find_skin(h) || find_scaled(h) || !is_dialog(h) || !GetPropA(h, PROP_DLG)) return;
    if (h == g_imp_dlg && g_imp_wnd) return;          /* the Treasurer has its own view */
    if (!has_child(h)) return;                        /* picture-only windows (Forum ...) */
    if (!g_imp_ready) g_imp_ready = imp_init(g_dir, g_ini) ? 1 : -1;
    if (g_imp_ready < 0 || !(s = skin_slot())) return;
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoA(MonitorFromWindow(own ? own : h, MONITOR_DEFAULTTONEAREST), &mi)) return;
    ww = mi.rcWork.right - mi.rcWork.left; wh = mi.rcWork.bottom - mi.rcWork.top;
    real_GetWindowRect(h, &wr); real_GetClientRect(h, &cr);
    cw = cr.right; ch = cr.bottom;
    if (cw < 1 || ch < 1) return;
    st = GetWindowLongA(h, GWL_STYLE);
    ZeroMemory(s, sizeof *s);
    s->ncw = (wr.right - wr.left) - cw;   /* the Windows frame (real): a size the game sets includes it */
    s->nch = (wr.bottom - wr.top) - ch;
    for (k = g_skin_pct / 100.0; ; k -= 0.05) {
        if (k < 1) k = 1;
        s->u = (float)k;
        imp_dlg_metrics(s->u, &s->top, &s->side, &s->bottom);
        if (k <= 1 || (cw * k + 2 * s->side <= ww * 0.96 && ch * k + s->top + s->bottom <= wh * 0.96)) break;
    }
    s->k = k; s->has_close = (st & WS_SYSMENU) != 0;
    s->k = k;
    s->hwnd = h;
    g_nskin++;
    /* the controls and their fonts */
    sk.dlg = h; sk.k = k;
    EnumChildWindows(h, skin_child, (LPARAM)&sk);
    if ((f = scaled_font((HFONT)SendMessageA(h, WM_GETFONT, 0, 0), k)) != NULL) SendMessageA(h, WM_SETFONT, (WPARAM)f, FALSE);
    /* the frame */
    /* WS_CLIPCHILDREN: the parchment never paints over a control that has already drawn itself */
    SetWindowLongA(h, GWL_STYLE, (st & ~(WS_CAPTION | WS_THICKFRAME | WS_BORDER | WS_DLGFRAME | DS_MODALFRAME)) | WS_POPUP | WS_CLIPCHILDREN);
    ex = GetWindowLongA(h, GWL_EXSTYLE);
    SetWindowLongA(h, GWL_EXSTYLE, ex & ~(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE));
    s->old = (WNDPROC)SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)skin_proc);
    DwmSetWindowAttribute(h, C2_DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    DwmSetWindowAttribute(h, C2_DWMWA_BORDER_COLOR, &none, sizeof none);
    cw = (int)floor(cw * k + 0.5); ch = (int)floor(ch * k + 0.5);
    skin_size(s, cw, ch, &W, &H);
    x = (wr.left + wr.right) / 2 - W / 2; y = (wr.top + wr.bottom) / 2 - H / 2;
    if (x + W > mi.rcWork.right) x = mi.rcWork.right - W;
    if (y + H > mi.rcWork.bottom) y = mi.rcWork.bottom - H;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    s->sizing = 1;
    real_SetWindowPos(h, NULL, x, y, W, H, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    s->sizing = 0;
    if (!merchant_layout(s, &mi)) skin_unoverlap(s);
    RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    log_line("dialog skin: %dx%d client at %.2fx", cw, ch, k);
}

static LRESULT CALLBACK wndret_hook(int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION) {
        CWPRETSTRUCT *c = (CWPRETSTRUCT *)lp;
        if (c->message == WM_CREATE || c->message == WM_INITDIALOG) style_frame(c->hwnd);
        if (c->message == WM_INITDIALOG) {
            maybe_scale_dialog(c->hwnd, 1);   /* sized by the game's handler */
            if (!find_scaled(c->hwnd)) modern_font(c->hwnd);
            trend_attach(c->hwnd);
            skin_attach(c->hwnd);
        }
    }
    return CallNextHookEx(g_hook, code, wp, lp);
}

static LRESULT CALLBACK wndpre_hook(int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION) {
        CWPSTRUCT *c = (CWPSTRUCT *)lp;
        if (c->message == WM_INITDIALOG) maybe_scale_dialog(c->hwnd, 0);
        if (g_log_files > 1 && (c->message == WM_CLOSE || c->message == WM_DESTROY)) {
            char cls[64], what[128];
            GetClassNameA(c->hwnd, cls, sizeof cls);
            _snprintf(what, sizeof what, "sent %s to %s", c->message == WM_CLOSE ? "WM_CLOSE" : "WM_DESTROY", cls);
            what[sizeof what - 1] = 0;
            log_stack(what, 0);
        }
    }
    return CallNextHookEx(g_hook2, code, wp, lp);
}

/* ---- [Debug] LogFiles=1: log every file the game fails to open (c2hd.log) ------------------- */
typedef HANDLE (WINAPI *CreateFileA_t)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE (WINAPI *FindFirstFileA_t)(LPCSTR, LPWIN32_FIND_DATAA);
static CreateFileA_t real_CreateFileA;
static FindFirstFileA_t real_FindFirstFileA;

/* The game opens its files (cd.dat, media, data) relative to the current directory.  While the Load
 * or Save dialog is open that directory is the folder being browsed (SAVE\), and the game's timer
 * still runs its CD test: "Can't find Caesar II CD-ROM".  A relative read that fails there is tried
 * again from the game folder. */
static HANDLE WINAPI hook_CreateFileA(LPCSTR n, DWORD a, DWORD sh, LPSECURITY_ATTRIBUTES sa, DWORD cd, DWORD fl, HANDLE t)
{
    HANDLE r = real_CreateFileA(n, a, sh, sa, cd, fl, t);
    DWORD e = GetLastError();
    if (r == INVALID_HANDLE_VALUE && n && n[0] && n[0] != '\\' && n[0] != '/' && n[1] != ':' &&
        cd == OPEN_EXISTING && !(a & GENERIC_WRITE) && strlen(g_dir) + strlen(n) < MAX_PATH) {
        char cwd[MAX_PATH], full[MAX_PATH];
        DWORD k = GetCurrentDirectoryA(sizeof cwd, cwd);
        if (k && k < sizeof cwd) {
            strcat(cwd, "\\");
            if (_stricmp(cwd, g_dir)) {
                strcpy(full, g_dir); strcat(full, n);
                r = real_CreateFileA(full, a, sh, sa, cd, fl, t);
                if (r != INVALID_HANDLE_VALUE) {
                    if (g_log_files) log_line("CreateFileA(%s) found in the game folder (current: %s)", n, cwd);
                    trend_file(n, a, r);
                    return r;
                }
                SetLastError(e);
            }
        }
    }
    if (g_log_files > 1 || (g_log_files && r == INVALID_HANDLE_VALUE)) {
        char cwd[MAX_PATH] = "";
        GetCurrentDirectoryA(sizeof cwd, cwd);
        log_line("CreateFileA(%s, %s) -> %s (error %lu) in %s", n ? n : "(null)", (a & GENERIC_WRITE) ? "write" : "read",
                 r == INVALID_HANDLE_VALUE ? "FAILED" : "ok", r == INVALID_HANDLE_VALUE ? e : 0, cwd);
    }
    trend_file(n, a, r);
    SetLastError(e);
    return r;
}

/* Load / Save: the Open dialog leaves the current directory wherever the file was picked (SAVE\),
 * ignoring the game's OFN_NOCHANGEDIR, and the game then looks for .\cd.dat (its CD test) and its
 * media there: "Can't find Caesar II CD-ROM" after a load.  Put the directory back. */
static BOOL (WINAPI *real_GetOpenFileNameA)(LPOPENFILENAMEA);
static BOOL (WINAPI *real_GetSaveFileNameA)(LPOPENFILENAMEA);
static BOOL file_dialog(BOOL (WINAPI *fn)(LPOPENFILENAMEA), LPOPENFILENAMEA o)
{
    char cwd[MAX_PATH];
    DWORD n = GetCurrentDirectoryA(sizeof cwd, cwd);
    BOOL r = fn(o);
    if (n && n < sizeof cwd) SetCurrentDirectoryA(cwd);
    /* the game copies the name into an 80-byte stack buffer (0x462A74 load, 0x462AF2 save): a longer
     * path overwrites the return address.  Make it relative to the game folder, or use the 8.3 name. */
    if (r && o && o->lpstrFile && o->nMaxFile >= 80 && strlen(o->lpstrFile) >= 80) {
        size_t k = strlen(g_dir);
        char sh[MAX_PATH];
        if (!_strnicmp(o->lpstrFile, g_dir, k) && strlen(o->lpstrFile + k) < 80)
            memmove(o->lpstrFile, o->lpstrFile + k, strlen(o->lpstrFile + k) + 1);
        else if (GetShortPathNameA(o->lpstrFile, sh, sizeof sh) && strlen(sh) < 80)
            strcpy(o->lpstrFile, sh);
        else {
            log_line("file name too long for the game (%u chars): %s", (unsigned)strlen(o->lpstrFile), o->lpstrFile);
            MessageBoxA(o->hwndOwner, "The path of this file is too long for Caesar II (79 characters at most).\n"
                        "Move the game to a shorter folder, or pick a file in its SAVE folder.", "Caesar II", MB_OK | MB_ICONWARNING);
            r = FALSE;
        }
    }
    if (g_log_files > 1) log_line("file dialog -> %d %s", r, r && o && o->lpstrFile ? o->lpstrFile : "");
    return r;
}
static BOOL WINAPI hook_GetOpenFileNameA(LPOPENFILENAMEA o) { return file_dialog(real_GetOpenFileNameA, o); }
static BOOL WINAPI hook_GetSaveFileNameA(LPOPENFILENAMEA o) { return file_dialog(real_GetSaveFileNameA, o); }

static HANDLE WINAPI hook_FindFirstFileA(LPCSTR n, LPWIN32_FIND_DATAA fd)
{
    HANDLE r = real_FindFirstFileA(n, fd);
    DWORD e = GetLastError();
    if (g_log_files > 1 || r == INVALID_HANDLE_VALUE)
        log_line("FindFirstFileA(%s) -> %s", n ? n : "(null)", r == INVALID_HANDLE_VALUE ? "none" : "found");
    SetLastError(e);
    return r;
}

static __declspec(noinline) void log_stack(const char *what, void *ret)
{
    /* debug only: scan the stack for return addresses into the game's .text (after a call) */
    volatile DWORD marker = 0;
    DWORD *sp = (DWORD *)&marker;
    char buf[600]; int n, i, k = 0;
    n = _snprintf(buf, sizeof buf, " %p |", ret);
    for (i = 0; i < 4096 && k < 28 && !IsBadReadPtr(sp + i, 4); i++) {
        DWORD v = sp[i];
        const BYTE *c = (const BYTE *)v;
        if (v < 0x401006 || v >= 0x4D3000) continue;
        if (c[-5] == 0xE8 || (c[-6] == 0xFF && c[-5] == 0x15) || (c[-2] == 0xFF && (c[-1] & 0xF8) == 0xD0)) {
            n += _snprintf(buf + n, sizeof buf - n, " %08lX", v); k++;
            if (n >= (int)sizeof buf - 12) break;
        }
    }
    buf[sizeof buf - 1] = 0;
    log_line("%s stack:%s", what, buf);
}

/* ---- [Debug] Break=addr,addr,... : int3 probes that log registers (debug only) ------------- */
#define MAXBP 32
static DWORD g_bp[MAXBP]; static BYTE g_bp_orig[MAXBP]; static int g_nbp; static DWORD g_bp_rearm;
static void bp_write(DWORD a, BYTE b)
{
    DWORD old;
    VirtualProtect((void *)a, 1, PAGE_EXECUTE_READWRITE, &old);
    *(volatile BYTE *)a = b;
    VirtualProtect((void *)a, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)a, 1);
}
static LONG CALLBACK bp_handler(EXCEPTION_POINTERS *e)
{
    CONTEXT *c = e->ContextRecord;
    DWORD code = e->ExceptionRecord->ExceptionCode, a = (DWORD)e->ExceptionRecord->ExceptionAddress;
    int i;
    if (code == EXCEPTION_BREAKPOINT) {
        for (i = 0; i < g_nbp; i++) if (g_bp[i] == a) break;
        if (i == g_nbp) return EXCEPTION_CONTINUE_SEARCH;
        log_line("BP %08lX eax=%08lX ecx=%08lX edx=%08lX ebx=%08lX esi=%08lX edi=%08lX esp=%08lX ebp=%08lX",
                 a, c->Eax, c->Ecx, c->Edx, c->Ebx, c->Esi, c->Edi, c->Esp, c->Ebp);
        bp_write(a, g_bp_orig[i]);
        c->Eip = a; c->EFlags |= 0x100; g_bp_rearm = a;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code == EXCEPTION_SINGLE_STEP && g_bp_rearm) {
        bp_write(g_bp_rearm, 0xCC); g_bp_rearm = 0;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static void bp_setup(void)
{
    char list[512], *t; int i;
    GetPrivateProfileStringA("Debug", "Break", "", list, sizeof list, g_ini);
    for (t = strtok(list, ", "); t && g_nbp < MAXBP; t = strtok(NULL, ", ")) {
        DWORD a = strtoul(t, NULL, 16);
        if (a < 0x401000 || a >= 0x4D3000) continue;
        g_bp[g_nbp++] = a;
    }
    if (!g_nbp) return;
    AddVectoredExceptionHandler(1, bp_handler);
    for (i = 0; i < g_nbp; i++) { g_bp_orig[i] = *(BYTE *)g_bp[i]; bp_write(g_bp[i], 0xCC); }
    log_line("%d probes armed", g_nbp);
}

/* ---- [Debug] LogFiles=3: census of drawing calls by target window class -------------------- */
#define CENSUS 64
static struct { char key[80]; int n; } g_cen[CENSUS]; static int g_ncen;
static void census(const char *api, HDC dc)
{
    char key[80], cls[48] = "memDC"; int i;
    HWND w = dc ? WindowFromDC(dc) : 0;
    if (w) GetClassNameA(w, cls, sizeof cls);
    _snprintf(key, sizeof key, "%s on %s", api, cls); key[sizeof key - 1] = 0;
    for (i = 0; i < g_ncen; i++) if (!strcmp(g_cen[i].key, key)) { if ((++g_cen[i].n & (g_cen[i].n - 1)) == 0) log_line("census %s x%d", key, g_cen[i].n); return; }
    if (g_ncen < CENSUS) { strcpy(g_cen[g_ncen].key, key); g_cen[g_ncen++].n = 1; log_line("census %s x1", key); }
}

/* ---- help panel: the Query panel's Help / Tips / History without WinHelp ---------------------- */
/* The game calls WinHelpA(main window, "...\C2.hlp", HELP_CONTEXT, page) (launch_help, 0x4876C0).
 * Windows 11 has no WinHelp, so nothing happened.  Now a panel opens with the queried building's
 * manual entry and C2.HLP's own text, both read from c2info.txt (written by make_info.py).  The
 * Query panel asks for page city_mm_enties[bucket(q_type)] (+1 tips, +2 history, temples share
 * 236/237), so the building is found from q_type when the city is shown, else from the page. */
#define G_Q_TYPE        0x550F2C   /* byte: base_kind of the queried tile */
#define G_CITY_MM       0x4DA680   /* short city_mm_enties[136]: help page per query bucket */

typedef struct { int page; WCHAR *title, *head; int np; WCHAR **p; } InfoTopic;
typedef struct {
    int page, help, tips, hist, nf, np, nn;
    WCHAR *name, *fk[8], *fv[8], **p, *nk[32], *nv[32], *nhead;
    char picture[48], link[96];
} InfoBld;
static InfoTopic *g_tp; static int g_ntp;
static InfoBld *g_bl; static int g_nbl;
static int g_info_state;                /* 0 not loaded, 1 ready, -1 missing */
static int g_help_panel = 1;
static BOOL (WINAPI *real_WinHelpA)(HWND, LPCSTR, UINT, ULONG_PTR);

static WCHAR *wdup(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    WCHAR *w = (WCHAR *)malloc((n ? n : 1) * sizeof(WCHAR));
    if (!w) return NULL;
    if (!n || !MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n)) w[0] = 0;
    return w;
}
static void push_p(WCHAR ***arr, int *n, const char *s)
{
    WCHAR **a = (WCHAR **)realloc(*arr, (*n + 1) * sizeof(WCHAR *));
    if (!a) return;
    *arr = a; a[(*n)++] = wdup(s);
}

static int info_load(void)
{
    char path[MAX_PATH], *buf, *line, *next;
    FILE *fp;
    long len;
    InfoTopic *t = NULL;
    InfoBld *b = NULL;
    if (g_info_state) return g_info_state > 0;
    g_info_state = -1;
    _snprintf(path, sizeof path, "%sc2info.txt", g_dir); path[sizeof path - 1] = 0;
    if (!(fp = fopen(path, "rb"))) { log_line("no %s: Help goes to WinHelp", path); return 0; }
    fseek(fp, 0, SEEK_END); len = ftell(fp); fseek(fp, 0, SEEK_SET);
    buf = (char *)malloc(len + 1);
    if (!buf || fread(buf, 1, len, fp) != (size_t)len) { fclose(fp); free(buf); return 0; }
    fclose(fp);
    buf[len] = 0;
    for (line = buf; line && *line; line = next) {
        char *v, *bar;
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        if ((v = strchr(line, '\r')) != NULL) *v = 0;
        if (line[0] == ';' || !line[0]) continue;
        if (!strncmp(line, "[topic ", 7)) {
            InfoTopic *a = (InfoTopic *)realloc(g_tp, (g_ntp + 1) * sizeof *a);
            if (!a) break;
            g_tp = a; t = &g_tp[g_ntp++]; b = NULL;
            memset(t, 0, sizeof *t); t->page = atoi(line + 7);
            continue;
        }
        if (!strncmp(line, "[building ", 10)) {
            InfoBld *a = (InfoBld *)realloc(g_bl, (g_nbl + 1) * sizeof *a);
            if (!a) break;
            g_bl = a; b = &g_bl[g_nbl++]; t = NULL;
            memset(b, 0, sizeof *b); b->page = atoi(line + 10);
            continue;
        }
        if (!(v = strchr(line, '='))) continue;
        *v++ = 0;
        if (t) {
            if (!strcmp(line, "title")) t->title = wdup(v);
            else if (!strcmp(line, "head")) t->head = wdup(v);
            else if (!strcmp(line, "p")) push_p(&t->p, &t->np, v);
        } else if (b) {
            bar = strchr(v, '|');
            if (!strcmp(line, "name")) b->name = wdup(v);
            else if (!strcmp(line, "picture")) { strncpy(b->picture, v, sizeof b->picture - 1); }
            else if (!strcmp(line, "link")) { strncpy(b->link, v, sizeof b->link - 1); }
            else if (!strcmp(line, "fact") && bar && b->nf < 8) { *bar = 0; b->fk[b->nf] = wdup(v); b->fv[b->nf++] = wdup(bar + 1); }
            else if (!strcmp(line, "need") && bar && b->nn < 32) { *bar = 0; b->nk[b->nn] = wdup(v); b->nv[b->nn++] = wdup(bar + 1); }
            else if (!strcmp(line, "needhead")) b->nhead = wdup(v);
            else if (!strcmp(line, "p")) push_p(&b->p, &b->np, v);
            else if (!strcmp(line, "help")) b->help = atoi(v);
            else if (!strcmp(line, "tips")) b->tips = atoi(v);
            else if (!strcmp(line, "history")) b->hist = atoi(v);
        }
    }
    free(buf);
    log_line("c2info.txt: %d help topics, %d buildings", g_ntp, g_nbl);
    g_info_state = g_ntp || g_nbl ? 1 : -1;
    return g_info_state > 0;
}
static InfoTopic *topic_of(int page)
{
    int i;
    for (i = 0; i < g_ntp; i++) if (g_tp[i].page == page) return &g_tp[i];
    return NULL;
}

/* the panel window */
enum { TAB_MANUAL, TAB_HELP, TAB_TIPS, TAB_HISTORY, NTAB };
static const WCHAR *const g_tab_name[NTAB] = { L"Manual", L"Help", L"Tips", L"History" };
static RECT g_info_pos;                 /* last place (screen), empty = not yet placed */
static InfoBld *g_ib;                   /* building shown, or NULL */
static InfoTopic *g_it[NTAB];           /* topic behind each text tab (NULL = no tab) */
static int g_itab, g_scroll, g_content_h, g_hover = -1;
static DWORD *g_pic; static int g_pic_w, g_pic_h;
static RECT g_tab_rc[NTAB], g_link_rc, g_body_rc;
static HFONT g_f_title, g_f_head, g_f_body, g_f_bold, g_f_small;
static double g_u = 1.0;                /* panel units -> real pixels */

#define INFO_W 500
#define INFO_H 600
#define U(v) ((int)((v) * g_u + 0.5))
#define C_RED     RGB(0x6E, 0x1A, 0x14)
#define C_GOLD    RGB(0xF0, 0xD0, 0x8A)
#define C_GOLDDK  RGB(0xA8, 0x80, 0x1F)
#define C_PAPER   RGB(0xFF, 0xFD, 0xF8)
#define C_BG      RGB(0xF4, 0xEF, 0xE4)
#define C_INK     RGB(0x2B, 0x24, 0x20)
#define C_MUTED   RGB(0x6B, 0x5F, 0x55)
#define C_LINE    RGB(0xDD, 0xD2, 0xBF)

static void info_fonts(void)
{
    int i;
    HFONT *f[5] = { &g_f_title, &g_f_head, &g_f_body, &g_f_bold, &g_f_small };
    for (i = 0; i < 5; i++) if (*f[i]) { DeleteObject(*f[i]); *f[i] = NULL; }
    g_f_title = CreateFontW(-U(25), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Palatino Linotype");
    g_f_head = CreateFontW(-U(19), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Palatino Linotype");
    g_f_body = CreateFontW(-U(14.5), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_f_bold = CreateFontW(-U(14.5), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_f_small = CreateFontW(-U(12.5), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
}

/* the manual folder: Manual\ in the game folder, else ..\Manual (the build tree) */
static int manual_path(const char *rel, WCHAR *out, int n)
{
    char p[MAX_PATH], file[MAX_PATH], *hash;
    strncpy(file, rel, sizeof file - 1); file[sizeof file - 1] = 0;
    if ((hash = strchr(file, '#')) != NULL) *hash = 0;
    _snprintf(p, sizeof p, "%sManual\\%s", g_dir, file); p[sizeof p - 1] = 0;
    if (GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES) {
        _snprintf(p, sizeof p, "%s..\\Manual\\%s", g_dir, file); p[sizeof p - 1] = 0;
        if (GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES) return 0;
    }
    if (!GetFullPathNameA(p, sizeof file, file, NULL)) return 0;
    return MultiByteToWideChar(CP_ACP, 0, file, -1, out, n) > 0;
}

/* open a manual page in the browser, keeping the #anchor (a plain ShellExecute of a file drops it) */
static void open_manual(const char *rel)
{
    WCHAR path[MAX_PATH], url[MAX_PATH * 3], exe[MAX_PATH], args[MAX_PATH * 3 + 4];
    DWORD n = MAX_PATH;
    const char *hash = strchr(rel, '#');
    WCHAR *s;
    if (!manual_path(rel, path, MAX_PATH)) { MessageBoxA(g_info_wnd, "The manual (Manual\\index.html) is not in the game folder.", "Caesar II", MB_OK | MB_ICONINFORMATION); return; }
    _snwprintf(url, MAX_PATH * 3, L"file:///%s", path); url[MAX_PATH * 3 - 1] = 0;
    for (s = url; *s; s++) if (*s == L'\\') *s = L'/';
    if (hash) {
        size_t k = wcslen(url);
        MultiByteToWideChar(CP_ACP, 0, hash, -1, url + k, (int)(MAX_PATH * 3 - k));
    }
    if (hash && SUCCEEDED(AssocQueryStringW(0, ASSOCSTR_EXECUTABLE, L".html", L"open", exe, &n))) {
        _snwprintf(args, MAX_PATH * 3 + 4, L"\"%s\"", url); args[MAX_PATH * 3 + 3] = 0;
        if ((INT_PTR)ShellExecuteW(NULL, L"open", exe, args, NULL, SW_SHOWNORMAL) > 32) return;
    }
    ShellExecuteW(NULL, L"open", path, NULL, NULL, SW_SHOWNORMAL);
}

/* draw (or with draw = 0 just measure) the body from y; returns the y after it */
static int body_text(HDC dc, const WCHAR *s, HFONT f, COLORREF col, int x0, int x1, int y, int gap, int draw)
{
    RECT r;
    SetRect(&r, x0, y, x1, y);
    SelectObject(dc, f);
    DrawTextW(dc, s, -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    r.right = x1;
    if (draw) { SetTextColor(dc, col); DrawTextW(dc, s, -1, &r, DT_WORDBREAK | DT_NOPREFIX); }
    return r.bottom + gap;
}

static int info_body(HDC dc, int x0, int x1, int y, int draw)
{
    int i;
    if (g_itab == TAB_MANUAL && g_ib) {
        InfoBld *b = g_ib;
        for (i = 0; i < b->nf; i++) {
            RECT box;
            if (wcscmp(b->fk[i], L"Reach")) continue;
            if (draw) {   /* the reach, as a note box */
                int h = body_text(dc, b->fv[i], g_f_body, C_INK, x0 + U(12), x1 - U(10), 0, 0, 0) + U(30);
                HBRUSH br = CreateSolidBrush(RGB(0xEE, 0xF4, 0xEA));
                SetRect(&box, x0, y, x1, y + h);
                FillRect(dc, &box, br); DeleteObject(br);
                SetRect(&box, x0, y, x0 + U(4), y + h);
                br = CreateSolidBrush(RGB(0x9B, 0xB5, 0x8A)); FillRect(dc, &box, br); DeleteObject(br);
            }
            y = body_text(dc, L"Reach", g_f_bold, RGB(0x3E, 0x5C, 0x30), x0 + U(12), x1 - U(10), y + U(6), U(1), draw);
            y = body_text(dc, b->fv[i], g_f_body, C_INK, x0 + U(12), x1 - U(10), y, U(18), draw);
        }
        for (i = 0; i < b->np; i++) y = body_text(dc, b->p[i], g_f_body, C_INK, x0, x1, y, U(10), draw);
        if (b->nn) {
            y = body_text(dc, b->nhead ? b->nhead : L"Houses that need it", g_f_head, C_RED, x0, x1, y + U(8), U(6), draw);
            for (i = 0; i < b->nn; i++) {
                WCHAR lv[96];
                _snwprintf(lv, 96, L"Level %s", b->nk[i]); lv[95] = 0;
                y = body_text(dc, lv, g_f_bold, C_INK, x0, x1, y, 0, draw);
                y = body_text(dc, b->nv[i], g_f_body, C_MUTED, x0 + U(14), x1, y, U(8), draw);
            }
        }
        if (g_it[TAB_HELP] || g_it[TAB_TIPS] || g_it[TAB_HISTORY])
            y = body_text(dc, L"The Help, Tips and History tabs hold the game's original help text.", g_f_small, C_MUTED, x0, x1, y + U(8), 0, draw);
        return y;
    }
    if (g_it[g_itab]) {
        InfoTopic *t = g_it[g_itab];
        if (t->head && t->head[0]) y = body_text(dc, t->head, g_f_head, C_RED, x0, x1, y, U(8), draw);
        for (i = 0; i < t->np; i++) y = body_text(dc, t->p[i], g_f_body, C_INK, x0, x1, y, U(10), draw);
        return y;
    }
    return body_text(dc, L"There is no help page for this.", g_f_body, C_MUTED, x0, x1, y, 0, draw);
}

static int info_header_h(void) { return g_ib ? U(164) : U(64); }

static void info_layout(HWND h)
{
    RECT c;
    HDC dc;
    int x, i, hh = info_header_h();
    GetClientRect(h, &c);
    dc = GetDC(h);
    SelectObject(dc, g_f_bold);
    x = U(16);
    for (i = 0; i < NTAB; i++) {
        SIZE sz;
        if (!(i == TAB_MANUAL ? g_ib != NULL : g_it[i] != NULL)) { SetRectEmpty(&g_tab_rc[i]); continue; }
        GetTextExtentPoint32W(dc, g_tab_name[i], (int)wcslen(g_tab_name[i]), &sz);
        SetRect(&g_tab_rc[i], x, hh, x + sz.cx + U(28), hh + U(36));
        x = g_tab_rc[i].right + U(2);
    }
    SetRect(&g_body_rc, 0, hh + U(36), c.right, c.bottom - U(40));
    g_content_h = info_body(dc, U(22), c.right - U(26), 0, 0) + U(16);
    SelectObject(dc, g_f_small);
    {
        SIZE sz;
        GetTextExtentPoint32W(dc, L"Open in the full manual \x2197", 25, &sz);
        if (!g_ib || g_ib->link[0]) SetRect(&g_link_rc, U(16), c.bottom - U(30), U(16) + sz.cx, c.bottom - U(10));
        else SetRectEmpty(&g_link_rc);
    }
    ReleaseDC(h, dc);
    if (g_scroll > g_content_h - (g_body_rc.bottom - g_body_rc.top)) g_scroll = g_content_h - (g_body_rc.bottom - g_body_rc.top);
    if (g_scroll < 0) g_scroll = 0;
}

static void info_paint(HWND h, HDC wdc)
{
    RECT c, r;
    HDC dc;
    HBITMAP bm, obm;
    HBRUSH br;
    HPEN pen, open;
    int i, hh = info_header_h(), bh;
    GetClientRect(h, &c);
    dc = CreateCompatibleDC(wdc);
    bm = CreateCompatibleBitmap(wdc, c.right, c.bottom);
    obm = (HBITMAP)SelectObject(dc, bm);
    SetBkMode(dc, TRANSPARENT);
    br = CreateSolidBrush(C_PAPER); FillRect(dc, &c, br); DeleteObject(br);

    /* header: red band with the picture, name and facts */
    SetRect(&r, 0, 0, c.right, hh);
    br = CreateSolidBrush(C_RED); FillRect(dc, &r, br); DeleteObject(br);
    SetRect(&r, 0, hh - U(3), c.right, hh);
    br = CreateSolidBrush(C_GOLDDK); FillRect(dc, &r, br); DeleteObject(br);
    if (g_ib) {
        int px = U(16), py = U(16), tx;
        if (g_pic) {
            BITMAPINFO bi;
            ZeroMemory(&bi, sizeof bi);
            bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = g_pic_w; bi.bmiHeader.biHeight = -g_pic_h;
            bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
            SetRect(&r, px - 2, py - 2, px + g_pic_w + 2, py + g_pic_h + 2);
            br = CreateSolidBrush(C_GOLDDK); FillRect(dc, &r, br); DeleteObject(br);
            SetDIBitsToDevice(dc, px, py, g_pic_w, g_pic_h, 0, 0, 0, g_pic_h, g_pic, &bi, DIB_RGB_COLORS);
            tx = px + g_pic_w + U(16);
        } else tx = px;
        SetRect(&r, tx, py - U(4), c.right - U(12), py + U(34));
        SelectObject(dc, g_f_title); SetTextColor(dc, C_GOLD);
        DrawTextW(dc, g_ib->name, -1, &r, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        {
            int y = py + U(38);
            for (i = 0; i < g_ib->nf; i++) {
                RECT k, v;
                if (!wcscmp(g_ib->fk[i], L"Reach")) continue;
                SetRect(&k, tx, y, tx + U(70), y + U(20));
                SetRect(&v, tx + U(72), y, c.right - U(12), hh - U(8));
                SelectObject(dc, g_f_small); SetTextColor(dc, RGB(0xD9, 0xB8, 0x8A));
                DrawTextW(dc, g_ib->fk[i], -1, &k, DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(dc, g_f_bold); SetTextColor(dc, RGB(0xFB, 0xF3, 0xE4));
                DrawTextW(dc, g_ib->fv[i], -1, &v, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
                v.right = c.right - U(12);
                DrawTextW(dc, g_ib->fv[i], -1, &v, DT_WORDBREAK | DT_NOPREFIX);
                y = v.bottom + U(3);
                if (y > hh - U(14)) break;
            }
        }
    } else {
        const WCHAR *t = g_it[g_itab] && g_it[g_itab]->title ? g_it[g_itab]->title : L"Caesar II";
        SetRect(&r, U(18), 0, c.right - U(12), hh - U(3));
        SelectObject(dc, g_f_title); SetTextColor(dc, C_GOLD);
        DrawTextW(dc, t, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    /* tabs */
    SetRect(&r, 0, hh, c.right, hh + U(36));
    br = CreateSolidBrush(C_BG); FillRect(dc, &r, br); DeleteObject(br);
    pen = CreatePen(PS_SOLID, 1, C_LINE); open = (HPEN)SelectObject(dc, pen);
    MoveToEx(dc, 0, hh + U(36) - 1, NULL); LineTo(dc, c.right, hh + U(36) - 1);
    SelectObject(dc, open); DeleteObject(pen);
    for (i = 0; i < NTAB; i++) {
        if (IsRectEmpty(&g_tab_rc[i])) continue;
        r = g_tab_rc[i];
        if (i == g_itab) {
            br = CreateSolidBrush(C_PAPER); FillRect(dc, &r, br); DeleteObject(br);
            SetRect(&r, g_tab_rc[i].left, g_tab_rc[i].bottom - U(3), g_tab_rc[i].right, g_tab_rc[i].bottom);
            br = CreateSolidBrush(C_GOLDDK); FillRect(dc, &r, br); DeleteObject(br);
            r = g_tab_rc[i];
        }
        SelectObject(dc, g_f_bold);
        SetTextColor(dc, i == g_itab ? C_RED : i == g_hover ? C_INK : C_MUTED);
        DrawTextW(dc, g_tab_name[i], -1, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
    }

    /* body, scrolled */
    bh = g_body_rc.bottom - g_body_rc.top;
    {
        HRGN rg = CreateRectRgnIndirect(&g_body_rc);
        SelectClipRgn(dc, rg);
        info_body(dc, U(22), c.right - U(26), g_body_rc.top + U(14) - g_scroll, 1);
        SelectClipRgn(dc, NULL);
        DeleteObject(rg);
    }
    if (g_content_h > bh) {   /* scroll thumb */
        int th = bh * bh / g_content_h, ty = g_body_rc.top + (bh - th) * g_scroll / (g_content_h - bh);
        if (th < U(24)) th = U(24);
        if (ty + th > g_body_rc.bottom) ty = g_body_rc.bottom - th;
        SetRect(&r, c.right - U(9), ty + U(2), c.right - U(4), ty + th - U(2));
        br = CreateSolidBrush(RGB(0xC4, 0xB6, 0x9E)); FillRect(dc, &r, br); DeleteObject(br);
    }

    /* footer */
    SetRect(&r, 0, c.bottom - U(40), c.right, c.bottom);
    br = CreateSolidBrush(C_BG); FillRect(dc, &r, br); DeleteObject(br);
    pen = CreatePen(PS_SOLID, 1, C_LINE); open = (HPEN)SelectObject(dc, pen);
    MoveToEx(dc, 0, c.bottom - U(40), NULL); LineTo(dc, c.right, c.bottom - U(40));
    SelectObject(dc, open); DeleteObject(pen);
    SelectObject(dc, g_f_small);
    if (!IsRectEmpty(&g_link_rc)) {
        SetTextColor(dc, g_hover == 99 ? C_RED : RGB(0x8C, 0x2A, 0x1F));
        DrawTextW(dc, g_ib ? L"Open in the full manual \x2197" : L"Open the full manual \x2197", -1, &g_link_rc, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    }
    SetRect(&r, U(16), c.bottom - U(30), c.right - U(16), c.bottom - U(10));
    SetTextColor(dc, C_MUTED);
    DrawTextW(dc, L"Esc closes \x00B7 wheel scrolls", -1, &r, DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_NOPREFIX);

    BitBlt(wdc, 0, 0, c.right, c.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, obm);
    DeleteObject(bm);
    DeleteDC(dc);
}

static int info_hit(int x, int y)
{
    POINT p = { x, y };
    int i;
    for (i = 0; i < NTAB; i++) if (PtInRect(&g_tab_rc[i], p)) return i;
    if (PtInRect(&g_link_rc, p)) return 99;
    return -1;
}

static void info_scroll(HWND h, int dy)
{
    int bh = g_body_rc.bottom - g_body_rc.top, old = g_scroll;
    g_scroll += dy;
    if (g_scroll > g_content_h - bh) g_scroll = g_content_h - bh;
    if (g_scroll < 0) g_scroll = 0;
    if (g_scroll != old) InvalidateRect(h, NULL, FALSE);
}

static void info_set_tab(HWND h, int t)
{
    if (t < 0 || t >= NTAB || IsRectEmpty(&g_tab_rc[t]) || t == g_itab) return;
    g_itab = t; g_scroll = 0;
    info_layout(h);
    InvalidateRect(h, NULL, FALSE);
}

static LRESULT CALLBACK info_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        info_paint(h, dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_SIZE: info_layout(h); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO *)lp)->ptMinTrackSize.x = U(360); ((MINMAXINFO *)lp)->ptMinTrackSize.y = U(380); return 0;
    case WM_MOUSEWHEEL: info_scroll(h, -GET_WHEEL_DELTA_WPARAM(wp) * U(60) / WHEEL_DELTA); return 0;
    case WM_MOUSEMOVE: {
        int k = info_hit((short)LOWORD(lp), (short)HIWORD(lp));
        if (k != g_hover) {
            TRACKMOUSEEVENT te = { sizeof te, TME_LEAVE, h, 0 };
            g_hover = k; TrackMouseEvent(&te);
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE: if (g_hover != -1) { g_hover = -1; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && g_hover >= 0) { SetCursor(LoadCursor(NULL, IDC_HAND)); return TRUE; }
        break;
    case WM_LBUTTONDOWN: {
        int k = info_hit((short)LOWORD(lp), (short)HIWORD(lp));
        if (k == 99) open_manual(g_ib && g_ib->link[0] ? g_ib->link : "index.html");
        else if (k >= 0) info_set_tab(h, k);
        else {   /* click in the body: page down / up on the scroll track */
            RECT c;
            GetClientRect(h, &c);
            if ((short)LOWORD(lp) > c.right - U(14) && (short)HIWORD(lp) >= g_body_rc.top && (short)HIWORD(lp) < g_body_rc.bottom) {
                int bh = g_body_rc.bottom - g_body_rc.top;
                int ty = g_body_rc.top + (g_content_h > bh ? (bh - bh * bh / g_content_h) * g_scroll / (g_content_h - bh) : 0);
                info_scroll(h, (short)HIWORD(lp) < ty ? -bh * 9 / 10 : bh * 9 / 10);
            }
        }
        return 0;
    }
    case WM_KEYDOWN:
        switch (wp) {
        case VK_ESCAPE: DestroyWindow(h); return 0;
        case VK_PRIOR: info_scroll(h, -(g_body_rc.bottom - g_body_rc.top) * 9 / 10); return 0;
        case VK_NEXT: case VK_SPACE: info_scroll(h, (g_body_rc.bottom - g_body_rc.top) * 9 / 10); return 0;
        case VK_HOME: info_scroll(h, -g_content_h); return 0;
        case VK_END: info_scroll(h, g_content_h); return 0;
        case VK_UP: info_scroll(h, -U(40)); return 0;
        case VK_DOWN: info_scroll(h, U(40)); return 0;
        case VK_TAB: {
            int k, t = g_itab;
            for (k = 0; k < NTAB; k++) {
                t = (t + (GetKeyState(VK_SHIFT) < 0 ? NTAB - 1 : 1)) % NTAB;
                if (!IsRectEmpty(&g_tab_rc[t])) { info_set_tab(h, t); break; }
            }
            return 0;
        }
        }
        break;
    case WM_DESTROY:
        GetWindowRect(h, &g_info_pos);
        g_info_wnd = NULL;
        free(g_pic); g_pic = NULL;
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void info_show(InfoBld *b, int topic_page, int tab)
{
    static int registered;
    HWND owner = *(HWND *)0x51B9B4;     /* the game's main window */
    WCHAR title[160];
    int i;
    if (!registered) {
        WNDCLASSW wc;
        ZeroMemory(&wc, sizeof wc);
        wc.lpfnWndProc = info_proc; wc.hInstance = g_inst; wc.lpszClassName = L"C2HD_Help";
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hIcon = LoadIconA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(1));
        registered = RegisterClassW(&wc) != 0;
    }
    g_u = g_s > 1.0 ? g_s * 0.8 : 1.0;  /* the game's own enlargement, a little smaller */
    if (g_u < 1.0) g_u = 1.0;
    g_ib = b;
    memset(g_it, 0, sizeof g_it);
    if (b) {
        g_it[TAB_HELP] = b->help ? topic_of(b->help) : NULL;
        g_it[TAB_TIPS] = b->tips ? topic_of(b->tips) : NULL;
        g_it[TAB_HISTORY] = b->hist ? topic_of(b->hist) : NULL;
    } else g_it[TAB_HELP] = topic_of(topic_page);
    if (tab != TAB_MANUAL && !g_it[tab]) tab = b ? TAB_MANUAL : TAB_HELP;
    if (tab == TAB_MANUAL && !b) tab = TAB_HELP;
    g_itab = tab; g_scroll = 0; g_hover = -1;
    free(g_pic); g_pic = NULL;
    if (b && b->picture[0]) {
        char rel[96];
        WCHAR wp[MAX_PATH];
        _snprintf(rel, sizeof rel, "img\\illus\\%s.png", b->picture); rel[sizeof rel - 1] = 0;
        if (manual_path(rel, wp, MAX_PATH)) {
            char ap[MAX_PATH];
            WideCharToMultiByte(CP_ACP, 0, wp, -1, ap, MAX_PATH, NULL, NULL);
            g_pic_w = U(182) * 3 / 4; g_pic_h = U(132) * 3 / 4;
            g_pic = load_picture(ap, g_pic_w, g_pic_h, 50, 50);
        }
    }
    if (b) _snwprintf(title, 160, L"Caesar II \x2014 %s", b->name);
    else _snwprintf(title, 160, L"Caesar II \x2014 %s", g_it[TAB_HELP] && g_it[TAB_HELP]->title ? g_it[TAB_HELP]->title : L"Help");
    title[159] = 0;
    info_fonts();
    if (!g_info_wnd) {
        RECT o;
        int w = U(INFO_W), hgt = U(INFO_H), x, y;
        if (!IsRectEmpty(&g_info_pos)) { x = g_info_pos.left; y = g_info_pos.top; w = g_info_pos.right - x; hgt = g_info_pos.bottom - y; }
        else {
            HMONITOR mon = MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi = { sizeof mi };
            GetMonitorInfoA(mon, &mi);
            if (!owner || !real_GetWindowRect(owner, &o)) o = mi.rcWork;
            if (o.left < mi.rcWork.left) o.left = mi.rcWork.left;
            if (o.right > mi.rcWork.right) o.right = mi.rcWork.right;
            if (o.top < mi.rcWork.top) o.top = mi.rcWork.top;
            if (o.bottom > mi.rcWork.bottom) o.bottom = mi.rcWork.bottom;
            if (hgt > o.bottom - o.top - U(40)) hgt = o.bottom - o.top - U(40);
            x = o.right - w - U(24); y = o.top + (o.bottom - o.top - hgt) / 2;
        }
        g_info_wnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"C2HD_Help", title,
                                     WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN,
                                     x, y, w, hgt, owner, NULL, g_inst, NULL);
        if (!g_info_wnd) { log_line("help panel: CreateWindow failed (%lu)", GetLastError()); return; }
        style_frame(g_info_wnd);
    } else SetWindowTextW(g_info_wnd, title);
    for (i = 0; i < NTAB; i++) SetRectEmpty(&g_tab_rc[i]);
    SetRectEmpty(&g_link_rc);
    info_layout(g_info_wnd);
    InvalidateRect(g_info_wnd, NULL, FALSE);
    ShowWindow(g_info_wnd, SW_SHOW);
    SetForegroundWindow(g_info_wnd);
    SetFocus(g_info_wnd);
}

static InfoBld *bld_of(int page)
{
    int i;
    for (i = 0; i < g_nbl; i++) if (g_bl[i].page == page) return &g_bl[i];
    return NULL;
}

/* bucket of show_query_panel_heading (screens.c) */
static int query_bucket(int q)
{
    if (q < 8) return 7;
    if (q < 0x1E) return 8;
    if (q < 0x4E) return 6;
    if (q < 0x78) return 1;
    if (q < 0x7C) return 0;
    if (q < 0x7D) return 4;
    if (q < 0x82) return 5;
    if (q == 0xFA) return 2;
    return q - 0x78;
}

static void info_open_page(int page)
{
    InfoBld *b = NULL;
    int i, tab = TAB_HELP;
    if (*(volatile BYTE *)G_MAP_MODE == 0) {         /* the building being queried */
        int bucket = query_bucket(*(volatile BYTE *)G_Q_TYPE);
        if (bucket >= 0 && bucket < 136) {
            InfoBld *q = bld_of(((const short *)G_CITY_MM)[bucket]);
            if (q && (page == q->page || page == q->page + 1 || page == q->page + 2 || page == q->help ||
                      page == q->tips || page == q->hist)) b = q;
        }
    }
    for (i = 0; !b && i < g_nbl; i++) {
        InfoBld *q = &g_bl[i];
        if (page == q->page || page == q->help || page == q->tips || page == q->hist) b = q;
    }
    if (b) {
        if (page == b->tips || (page == b->page + 1 && page != b->help)) tab = TAB_TIPS;
        else if (page == b->hist || (page == b->page + 2 && page != b->help)) tab = TAB_HISTORY;
        else tab = TAB_MANUAL;
    }
    if (g_log_files) log_line("WinHelp page %d -> %ls tab %d", page, b && b->name ? b->name : L"(topic)", tab);
    info_show(b, page, tab);
}

static BOOL WINAPI hook_WinHelpA(HWND h, LPCSTR file, UINT cmd, ULONG_PTR data)
{
    log_line("WinHelp(%s, %u, %lu)", file ? file : "", cmd, (unsigned long)data);
    if (!g_help_panel || !info_load()) return real_WinHelpA(h, file, cmd, data);
    switch (cmd) {
    case HELP_CONTEXT: case HELP_CONTEXTPOPUP: info_open_page((int)data); break;
    case HELP_QUIT: if (g_info_wnd) DestroyWindow(g_info_wnd); break;
    case HELP_CONTENTS: case HELP_FINDER: case HELP_KEY: case HELP_PARTIALKEY: open_manual("index.html"); break;
    default: break;
    }
    return TRUE;
}

/* ---- setup ------------------------------------------------------------------------------------- */
static void *patch_iat(DWORD slot, void *fn)
{
    void **p = (void **)(ULONG_PTR)slot;
    DWORD old;
    void *prev;
    if (!VirtualProtect(p, sizeof *p, PAGE_READWRITE, &old)) return NULL;
    prev = *p;
    *p = fn;
    VirtualProtect(p, sizeof *p, old, &old);
    return prev;
}
#define HOOK(slot, name) (*(void **)&real_##name = patch_iat(slot, (void *)hook_##name))

static double choose_scale(void)
{
    char v[32], exe[MAX_PATH];
    int wide, mw, mh, W, H;
    double s;
    GetPrivateProfileStringA("Display", "Scale", "auto", v, sizeof v, g_ini);
    if (v[0] && _stricmp(v, "auto") && strcmp(v, "0")) {
        s = atof(v);
        return s < 1.0 ? 1.0 : s > 8.0 ? 8.0 : s;
    }
    GetModuleFileNameA(NULL, exe, sizeof exe);
    _strupr(exe);
    wide = strstr(exe, "WIDE") != NULL;
    mw = GetPrivateProfileIntA("Display", "MinWidth", wide ? 1280 : 800, g_ini);
    mh = GetPrivateProfileIntA("Display", "MinHeight", wide ? 720 : 600, g_ini);
    if (mw < 640) mw = 640;
    if (mh < 480) mh = 480;
    W = GetSystemMetrics(SM_CXSCREEN); H = GetSystemMetrics(SM_CYSCREEN);
    s = (double)W / mw < (double)H / mh ? (double)W / mw : (double)H / mh;
    s = floor(s * 4 + 1e-9) / 4;            /* quarter steps */
    /* CAESAR2_WIDE.EXE draws into 1280 x 1024 buffers and its city view stops at 1200 pixels, so
     * on very wide (or tall) screens enlarge more rather than show more */
    mw = GetPrivateProfileIntA("Display", "MaxWidth", wide ? 1366 : 0, g_ini);
    mh = GetPrivateProfileIntA("Display", "MaxHeight", wide ? 1000 : 0, g_ini);
    if (mw > 0 && W / s > mw) s = ceil((double)W / mw * 4 - 1e-9) / 4;
    if (mh > 0 && H / s > mh) s = ceil((double)H / mh * 4 - 1e-9) / 4;
    return s < 1.0 ? 1.0 : s;
}

static void setup(void)
{
    char *sl, th[32], flt[32];
    GetModuleFileNameA(NULL, g_dir, sizeof g_dir);
    sl = strrchr(g_dir, '\\');
    if (sl) sl[1] = 0;
    _snprintf(g_ini, sizeof g_ini, "%sc2hd.ini", g_dir);
    g_game = GetModuleHandleA(NULL);
    GetPrivateProfileStringA("Window", "Theme", "imperial", th, sizeof th, g_ini);
    g_theme = !_stricmp(th, "off") ? 0 : !_stricmp(th, "dark") ? 1 : 2;
    GetPrivateProfileStringA("Display", "Filter", "sharp", flt, sizeof flt, g_ini);
    g_filter = !_stricmp(flt, "nearest") ? 0 : !_stricmp(flt, "smooth") ? 2 : 1;
    g_log_files = GetPrivateProfileIntA("Debug", "LogFiles", 0, g_ini);
    {
        char k[8];
        GetPrivateProfileStringA("Overlay", "Key", "O", k, sizeof k, g_ini);
        g_water_key = isalnum((unsigned char)k[0]) ? toupper((unsigned char)k[0]) : 0;
        g_water = GetPrivateProfileIntA("Overlay", "Water", 0, g_ini) != 0;
        g_cover = GetPrivateProfileIntA("Overlay", "Coverage", 1, g_ini) != 0;
        GetPrivateProfileStringA("Overlay", "CoverKey", "V", k, sizeof k, g_ini);
        g_cover_key = isalnum((unsigned char)k[0]) ? toupper((unsigned char)k[0]) : 0;
        g_help_panel = GetPrivateProfileIntA("Help", "Panel", 1, g_ini) != 0;
        {
            char sty[16];
            GetPrivateProfileStringA("Style", "Treasurer", "imperial", sty, sizeof sty, g_ini);
            g_imp = _stricmp(sty, "classic") != 0;
            GetPrivateProfileStringA("Style", "Dialogs", "imperial", sty, sizeof sty, g_ini);
            g_skin_on = _stricmp(sty, "classic") != 0;
            g_skin_pct = GetPrivateProfileIntA("Style", "DialogScale", 150, g_ini);
            GetPrivateProfileStringA("Style", "Toolbox", "imperial", sty, sizeof sty, g_ini);
            g_tb_style = _stricmp(sty, "classic") != 0;
            GetPrivateProfileStringA("Style", "Layout", "docked", sty, sizeof sty, g_ini);
            g_dock = g_tb_style && _stricmp(sty, "classic") != 0;
            {   /* the standard CAESAR2.EXE draws maps of 640 x 480 at most: too small to fill the screen */
                char exe[MAX_PATH];
                GetModuleFileNameA(NULL, exe, sizeof exe);
                if (!strstr(_strupr(exe), "WIDE")) g_dock = 0;
            }
            GetPrivateProfileStringA("Style", "ToolboxKey", "Tab", sty, sizeof sty, g_ini);
            g_dock_key = !_stricmp(sty, "Tab") ? VK_TAB : sty[0] && !sty[1] && isalnum((unsigned char)sty[0]) ? toupper((unsigned char)sty[0]) : 0;
            GetPrivateProfileStringA("Style", "ToolboxSide", "left", sty, sizeof sty, g_ini);
            g_dock_side = !_stricmp(sty, "right");
            if (g_skin_pct < 100) g_skin_pct = 100;
            if (g_skin_pct > 300) g_skin_pct = 300;
        }
    }
    /* only touch an image we recognise: the v1.01 IAT holds the WING32 entry here */
    if (*(DWORD *)IAT_WinGBitBlt != (DWORD)(ULONG_PTR)GetProcAddress(GetModuleHandleA("WING32.DLL"), "WinGBitBlt")) {
        log_line("unexpected exe layout; c2hd disabled");
        return;
    }
    g_s = choose_scale();
    HOOK(IAT_WinGBitBlt, WinGBitBlt);
    hds_setup(g_dir, g_ini, log_line);
    zm_setup(g_ini, g_s, log_line);
    HOOK(IAT_WinGStretchBlt, WinGStretchBlt);
    {   /* the slot must hold SMACKW32's SmackBufferBlit (ordinal 1) */
        HMODULE sm = GetModuleHandleA("SMACKW32.DLL");
        if (sm && *(DWORD *)IAT_SmackBufferBlit == (DWORD)(ULONG_PTR)GetProcAddress(sm, (LPCSTR)1))
            HOOK(IAT_SmackBufferBlit, SmackBufferBlit);
        else
            log_line("SmackBufferBlit not found; videos are not scaled");
    }
    HOOK(IAT_ScreenToClient, ScreenToClient);
    HOOK(IAT_ClientToScreen, ClientToScreen);
    HOOK(IAT_GetClientRect, GetClientRect);
    HOOK(IAT_GetWindowRect, GetWindowRect);
    HOOK(IAT_SetWindowPos, SetWindowPos);
    HOOK(IAT_GetCursorPos, GetCursorPos);
    HOOK(IAT_SetScrollRange, SetScrollRange);
    HOOK(IAT_SetCursorPos, SetCursorPos);
    HOOK(IAT_TrackPopupMenu, TrackPopupMenu);
    HOOK(IAT_InvalidateRect, InvalidateRect);
    HOOK(IAT_BeginPaint, BeginPaint);
    HOOK(IAT_GetSystemMetrics, GetSystemMetrics);
    HOOK(IAT_CreateWindowExA, CreateWindowExA);
    HOOK(IAT_DialogBoxParamA, DialogBoxParamA);
    HOOK(IAT_DefWindowProcA, DefWindowProcA);
    HOOK(IAT_PeekMessageA, PeekMessageA);
    HOOK(IAT_FillRect, FillRect);
    HOOK(IAT_DrawTextA, DrawTextA);
    HOOK(IAT_PatBlt, PatBlt);
    HOOK(IAT_TextOutA, TextOutA);
    HOOK(IAT_GetDeviceCaps, GetDeviceCaps);
    HOOK(IAT_GetOpenFileNameA, GetOpenFileNameA);
    HOOK(IAT_GetSaveFileNameA, GetSaveFileNameA);
    HOOK(IAT_CreateFileA, CreateFileA);
    trend_setup();
    if (*(DWORD *)IAT_WinHelpA == (DWORD)(ULONG_PTR)GetProcAddress(GetModuleHandleA("USER32.DLL"), "WinHelpA"))
        HOOK(IAT_WinHelpA, WinHelpA);
    else
        log_line("WinHelpA not found; Help stays with WinHelp");
    if (g_log_files) {
        HOOK(IAT_FindFirstFileA, FindFirstFileA);
        bp_setup();
    }
    g_hook = SetWindowsHookExA(WH_CALLWNDPROCRET, wndret_hook, NULL, GetCurrentThreadId());
    g_hook2 = SetWindowsHookExA(WH_CALLWNDPROC, wndpre_hook, NULL, GetCurrentThreadId());
    g_hook_cbt = SetWindowsHookExA(WH_CBT, cbt_hook, NULL, GetCurrentThreadId());
    log_line("c2hd loaded: scale=%.2f (screen %dx%d -> logical %dx%d) filter=%d theme=%d", g_s,
             GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
             R2L(GetSystemMetrics(SM_CXSCREEN), g_s), R2L(GetSystemMetrics(SM_CYSCREEN), g_s), g_filter, g_theme);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID res)
{
    (void)res;
    if (reason == DLL_PROCESS_ATTACH) {
        g_inst = inst;
        DisableThreadLibraryCalls(inst);
        setup();
    }
    return TRUE;
}
