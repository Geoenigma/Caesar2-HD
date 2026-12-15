/* zoom.c - smooth zoom of the city view (Caesar II Win95 v1.01).
 *
 * The game knows three zoom levels, each with its own small sprites.  Here the level is only an
 * internal matter: it decides how many tiles the game draws into its 8-bit buffer.  What the window
 * shows is a camera over that frame: g_P real pixels per tile (any value) and the map point at the
 * window's top left corner, g_cx (tiles) and g_cy (rows, four to a tile's width).  hdsprites.c draws
 * the recorded frame through it, always from the most detailed pictures.
 *
 *   g_P changes smoothly towards g_Pt while a zoom motion runs, the map point under the pointer
 *   staying put.  When the frame the game drew no longer holds all the window shows, the game is
 *   given another level, size and corner (region_for) and draws again.  The level taken is the most
 *   detailed one whose tiles still fit the game's buffer.
 *   The game goes on scrolling by its own pm_x, pm_y: zm_frame moves the camera with them.
 *   Its view size (pm_screen_width, pm_screen_height) is the window's part of the map plus a tile of
 *   margin, so its scroll limits, scroll bars and overview map stay right at every zoom.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include "hdsprites.h"
#include "zoom.h"

#define G_MAP_MODE      0x4D3030
#define G_ZOOM          0x54F440
#define G_PM_X          0x52C244
#define G_PM_Y          0x52C24C
#define G_PM_COLS       0x558390
#define G_PM_ROWS       0x54CC30
#define G_CITY_HWND     0x51B4F0
#define G_BACKBUF       0x4F2F44
#define G_INTERNAL      0x523CA0   /* the city / province back buffer's pixels */
#define G_POINTER_MODE  0x519301
#define G_UPDATE_MAP    0x52C198
#define FN_RESIZE_PM    0x46928A   /* resize_pm_screen */
#define FN_REFRESH_ZOOM 0x449202   /* refresh_zoom_mode(level) */
#define FN_ACT_ZOOM_IN  0x445666   /* the Toolbox / menu zoom-in button */
#define FN_DO_ZOOM_IN   0x4457CC   /* do_act_zoom_in(all the way) */
#define FN_DO_ZOOM_OUT  0x4454D1   /* do_act_zoom_out(all the way) */
#define FN_SWAP_CIRCUS  0x495FBA   /* swap_circus_gfx(): at year's end, the circuses with / without a crowd */
#define FN_LOAD_GFX     0x495A8C   /* load_map_graphics(map, level): does nothing when it is loaded */
#define FN_SHOW_CITY    0x476AE0   /* show_citymap: draws the whole frame */
#define PATCH_MENU_IN   0x43B6D8   /* je: the zoom-in key stops at the closest level */

#define GI(a) (*(volatile int *)(ULONG_PTR)(a))
#define GB(a) (*(volatile BYTE *)(ULONG_PTR)(a))
#define GP(a) (*(BYTE *volatile *)(ULONG_PTR)(a))

static const int g_w[3] = { 60, 28, 12 };                 /* buffer pixels per tile at each level */
static int g_capc[3], g_capr[3];                          /* the exe's largest view at each level */
static void (*g_log)(const char *fmt, ...);
static int g_enabled;
static double g_scale = 1;

static double g_P, g_cx, g_cy;                            /* the camera */
static double g_Pt;                                       /* where the motion goes */
static double g_ax, g_ay; static int g_sx, g_sy;          /* map point g_a stays at client pixel g_s */
static int g_moving;
static LARGE_INTEGER g_last, g_freq;
static int g_lpx = -1, g_lpy;                             /* pm_x, pm_y as we left them */
static int g_own;                                         /* inside our own call of the game */
static int g_W, g_H;                                      /* city client, real pixels */
static int g_n_redraw, g_n_tick; static double g_redraw_ms, g_paint_ms;

typedef struct { int L, px, py, cols, rows; } Region;

int zm_on(void) { return g_enabled && hds_on(); }
int zm_moving(void) { return g_moving; }
int zm_is_city(HWND h) { return h && h == *(HWND *)G_CITY_HWND; }

static int client(void)
{
    RECT rc;
    HWND h = *(HWND *)G_CITY_HWND;
    if (!h || !IsWindow(h) || !GetClientRect(h, &rc) || rc.right < 8 || rc.bottom < 8) return g_W > 0;
    g_W = rc.right; g_H = rc.bottom;
    return 1;
}

static double round4(double p) { return floor(p / 4 + 0.5) * 4; }
static double p_min(void)
{
    double a = (double)g_W / (g_capc[2] >= 80 ? 80 : g_capc[2] - 2), b = 4.0 * g_H / (g_capr[2] - 2);
    double p = ceil((a > b ? a : b) / 4 - 1e-6) * 4, old = round4(12 * g_scale);
    return old >= 8 && old < p ? old : p;                 /* as far out as the game itself goes */
}
static double p_max(void)
{
    double p = 120 * g_scale;                             /* one step closer than the game's closest, */
    if (p < 240) p = 240;                                 /* and at least the HD pictures' own size, */
    p *= 1.1;                                             /* and 10 % more (2026-12-14) */
    if (p < p_min()) p = p_min();
    return ceil(p / 4) * 4;
}
static double clampd(double v, double lo, double hi) { return hi < lo ? (lo + hi) / 2 : v < lo ? lo : v > hi ? hi : v; }

static void clamp_cam(double P, double *cx, double *cy)
{
    *cx = clampd(*cx, 0, 80 - g_W / P);
    *cy = clampd(*cy, 0, 160 - 4 * g_H / P);
}

/* the tiles the game must draw so that the window at P, cx, cy is covered */
static void region_for(double P, double cx, double cy, Region *r)
{
    double vc = g_W / P, vr = 4 * g_H / P;
    int L, c = (int)ceil(vc) + 1, w = (int)ceil(vr) + 2;
    c += c & 1; w += w & 1;
    for (L = 0; L < 2; L++) if (c <= g_capc[L] && w <= g_capr[L]) break;
    if (c > g_capc[L]) c = g_capc[L];
    if (w > g_capr[L]) w = g_capr[L];
    if (c > 80) c = 80;
    if (c < 2) c = 2;
    if (w < 4) w = 4;
    r->L = L; r->cols = c; r->rows = w;
    r->px = (int)floor(cx + 1e-9); r->py = (int)floor(cy + 1e-9) & ~1;
    if (r->px > 80 - c) r->px = 80 - c;
    if (r->py > 160 - w) r->py = 160 - w;
    if (r->px < 0) r->px = 0;
    if (r->py < 0) r->py = 0;
}

static int holds(int px, int py, int cols, int rows, double P, double cx, double cy)
{
    double x1 = cx + g_W / P, y1 = cy + 4 * g_H / P;
    if (cx < 0) cx = 0;                                   /* the window can be larger than the map */
    if (cy < 0) cy = 0;
    if (x1 > 80) x1 = 80;
    if (y1 > 160) y1 = 160;
    if (rows >= g_capr[2] && y1 - cy > g_capr[2]) y1 = cy = py;   /* nearly all of it: the last rows are only its tip */
    return cx >= px - 1e-6 && cy >= py - 1e-6 && x1 <= px + cols + 1e-6 && y1 <= py + rows + 1e-6;
}
static int region_has(double P, double cx, double cy)
{
    return holds(GI(G_PM_X), GI(G_PM_Y), GI(G_PM_COLS), GI(G_PM_ROWS), P, cx, cy);
}

/* first use, or the game chose a level of its own: start at that level's old look */
static void adopt(int L)
{
    g_P = g_Pt = clampd(round4(g_w[L] * g_scale), p_min(), p_max());
    g_cx = GI(G_PM_X); g_cy = GI(G_PM_Y);
    clamp_cam(g_P, &g_cx, &g_cy);
    g_lpx = GI(G_PM_X); g_lpy = GI(G_PM_Y);
    g_moving = 0;
}

/* move the camera by what the game scrolled since we last looked */
static void follow(void)
{
    int dx = GI(G_PM_X) - g_lpx, dy = GI(G_PM_Y) - g_lpy;
    if (!dx && !dy) return;
    g_cx += dx; g_cy += dy; g_ax += dx; g_ay += dy;
    /* the game stops at its own limits: there the camera goes to the very edge of the map */
    if (dx < 0 && GI(G_PM_X) <= 0) g_cx = 0;
    if (dy < 0 && GI(G_PM_Y) <= 0) g_cy = 0;
    if (dx > 0 && GI(G_PM_X) >= 80 - GI(G_PM_COLS)) g_cx = 80;
    if (dy > 0 && GI(G_PM_Y) >= 160 - GI(G_PM_ROWS)) g_cy = 160;
    clamp_cam(g_P, &g_cx, &g_cy);
    if (!g_moving) {
        g_cx = floor(g_cx * g_P + 0.5) / g_P;
        g_cy = floor(g_cy * g_P / 4 + 0.5) * 4 / g_P;
    }
    g_lpx = GI(G_PM_X); g_lpy = GI(G_PM_Y);
}

static void put_region(const Region *r)
{
    GI(G_PM_COLS) = r->cols; GI(G_PM_ROWS) = r->rows;
    GI(G_PM_X) = g_lpx = r->px; GI(G_PM_Y) = g_lpy = r->py;
}

static Region g_want; static int g_have_want;

static void (__cdecl *real_resize)(void);
static void __cdecl hk_resize(void)
{
    int px = GI(G_PM_X), py = GI(G_PM_Y);
    Region r;
    real_resize();
    if (!zm_on() || GB(G_MAP_MODE) != 0 || GB(G_ZOOM) > 2 || !client()) return;
    if (g_own && g_have_want) { put_region(&g_want); return; }
    GI(G_PM_X) = px; GI(G_PM_Y) = py;                     /* the real one limits them for its own view size */
    if (g_P <= 0 || g_lpx < 0) adopt(GB(G_ZOOM));
    follow();
    clamp_cam(g_P, &g_cx, &g_cy);
    region_for(g_P, g_cx, g_cy, &r);
    if (r.L != GB(G_ZOOM)) {
        /* called for another level than the one the camera needs (a game loaded at that level, the
         * window's size changed): draw what this level holds now, zm_tick puts the level right */
        if (r.cols > g_capc[GB(G_ZOOM)]) r.cols = g_capc[GB(G_ZOOM)];
        if (r.rows > g_capr[GB(G_ZOOM)]) r.rows = g_capr[GB(G_ZOOM)];
    }
    put_region(&r);
}

void zm_frame(void)
{
    Region r;
    if (!zm_on() || g_own || !client()) return;
    if (g_P <= 0) return;
    follow();
    if (g_moving) return;
    region_for(g_P, g_cx, g_cy, &r);
    if (r.L == GB(G_ZOOM)) put_region(&r);
}

void zm_view(int z, int px, int py, double *P, double *F, int *Sx, int *Sy)
{
    *P = g_P; *F = g_P / g_w[z];
    *Sx = (int)floor((px - g_cx) * g_P + 0.5);
    *Sy = (int)floor((py - g_cy) * g_P / 4 + 0.5);
}

void zm_to_buf(int x, int y, int *bx, int *by)
{
    double P, F; int Sx, Sy;
    zm_view(GB(G_ZOOM) > 2 ? 0 : GB(G_ZOOM), g_lpx, g_lpy, &P, &F, &Sx, &Sy);
    *bx = (int)floor((x + 0.5 - Sx) / F - 1); *by = (int)floor((y + 0.5 - Sy) / F);
}
void zm_to_real(int bx, int by, int *x, int *y)
{
    double P, F; int Sx, Sy;
    zm_view(GB(G_ZOOM) > 2 ? 0 : GB(G_ZOOM), g_lpx, g_lpy, &P, &F, &Sx, &Sy);
    *x = (int)floor((bx + 1.5) * F + Sx); *y = (int)floor((by + 0.5) * F + Sy);
}

static int usable(void)
{
    HWND h = *(HWND *)G_CITY_HWND;
    return zm_on() && GB(G_MAP_MODE) == 0 && h && IsWindow(h) && IsWindowVisible(h) && GP(G_INTERNAL) && client() && g_lpx >= 0;
}

static double now_ms(void)
{
    LARGE_INTEGER t;
    if (!g_freq.QuadPart) QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&t);
    return t.QuadPart * 1000.0 / g_freq.QuadPart;
}

/* give the game this region and let it draw the frame now */
static void redraw(const Region *r)
{
    BYTE *bb = GP(G_BACKBUF), *to = hds_frame_bits();
    double t = now_ms();
    int other = GB(G_ZOOM) != r->L, grey;
    BYTE map[256];
    grey = hds_grey_table(map);
    g_own = 1; g_want = *r; g_have_want = 1;
    /* the buffer the city on show was drawn in; with a message up that is not always G_INTERNAL, and the
     * window would go on showing the old frame */
    GP(G_BACKBUF) = to ? to : GP(G_INTERNAL);
    ((void (__cdecl *)(int))(ULONG_PTR)FN_REFRESH_ZOOM)(r->L);
    ((void (__cdecl *)(int, int))(ULONG_PTR)FN_LOAD_GFX)(0, r->L);
    if (other) ((void (__cdecl *)(void))(ULONG_PTR)FN_SWAP_CIRCUS)();      /* that loaded the empty ones: keep this year's crowd */
    put_region(r);
    GB(G_UPDATE_MAP) = 1;
    ((void (__cdecl *)(void))(ULONG_PTR)FN_SHOW_CITY)();
    if (grey) hds_grey_apply(map);
    GP(G_BACKBUF) = bb;
    g_have_want = 0; g_own = 0;
    g_n_redraw++;
    g_redraw_ms = g_redraw_ms * 0.8 + (now_ms() - t) * 0.2;
}

static void paint(void)
{
    HWND h = *(HWND *)G_CITY_HWND;
    double t = now_ms();
    InvalidateRect(h, NULL, FALSE);
    UpdateWindow(h);
    g_paint_ms = g_paint_ms * 0.8 + (now_ms() - t) * 0.2;
}

static void set_target(double Pt, int x, int y)
{
    Pt = clampd(round4(Pt), p_min(), p_max());
    if (Pt == g_Pt && !g_moving) return;
    g_ax = g_cx + x / g_P; g_ay = g_cy + 4 * y / g_P; g_sx = x; g_sy = y;
    g_Pt = Pt;
    if (!g_moving) { g_moving = 1; QueryPerformanceCounter(&g_last); }
}

void zm_wheel(int delta, int x, int y)
{
    double P, Q;
    if (!usable() || !delta) return;
#ifndef C2HD_TEST   /* test builds are driven in the background */
    {   /* Windows also sends the wheel to a window in the background, where the game draws nothing */
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (pid != GetCurrentProcessId()) return;
    }
#endif
    P = g_moving ? g_Pt : g_P;
    Q = P * pow(1.16, delta / 120.0);
    if (fabs(Q - P) < 4) Q = P + (delta > 0 ? 4 : -4);
    set_target(Q, x, y);
}

static void step(int dir, int all)
{
    double P;
    if (!usable()) return;
    P = g_moving ? g_Pt : g_P;
    if (all) P = dir > 0 ? (P < 60 * g_scale - 2 ? 60 * g_scale : p_max()) : p_min();
    else P *= dir > 0 ? 1.4 : 1 / 1.4;
    set_target(P, g_W / 2, g_H / 2);
    GB(G_POINTER_MODE) = 0;
}

void zm_tick(void)
{
    static double last;
    double t, dt, P, cx, cy, k;
    int done = 0;
    Region r;
    if (!g_enabled || g_own || !usable() || g_P <= 0) return;
    t = now_ms();
    if (!g_moving) {
        /* the window's size changed, or a game was loaded: the level may not be the right one */
        if (t - last < 50) return;
        last = t;
        follow();
        {
            double lo = p_min(), hi = p_max();
            if (g_P < lo || g_P > hi) { set_target(g_P < lo ? lo : hi, g_W / 2, g_H / 2); return; }
        }
        clamp_cam(g_P, &g_cx, &g_cy);
        region_for(g_P, g_cx, g_cy, &r);
        if (r.L != GB(G_ZOOM) || !region_has(g_P, g_cx, g_cy)) { redraw(&r); paint(); return; }
        {   /* the frame was lost, or the window's size changed and the frame on show does not fill it, and
             * the game, paused, in the background or with a message up, draws no new one: do it once */
            static double since;
            int a, b, c, d;
            if (!hds_lost() && (!hds_region(&a, &b, &c, &d) || holds(a, b, c, d, g_P, g_cx, g_cy))) since = 0;
            else if (since == 0) since = t;
            else if (since > 0 && t - since > 400) { redraw(&r); paint(); since = -1; }
        }
        return;
    }
    dt = t - g_last.QuadPart * 1000.0 / g_freq.QuadPart;
    if (dt < 8) return;
    QueryPerformanceCounter(&g_last);
    if (dt > 60) dt = 60;
    g_n_tick++;
    follow();
    k = 1 - exp(-dt / 70.0);
    P = g_P * pow(g_Pt / g_P, k);
    if (fabs(P / g_Pt - 1) < 0.004) { P = g_Pt; done = 1; }
    cx = g_ax - g_sx / P; cy = g_ay - 4 * g_sy / P;
    clamp_cam(P, &cx, &cy);
    if (done) {
        double mx = 80 - g_W / P, my = 160 - 4 * g_H / P;
        /* closer to the edge than the game can scroll: go to the edge */
        if (cx < 1) cx = mx < 0 ? mx / 2 : 0;
        if (cy < 2) cy = my < 0 ? my / 2 : 0;
        cx = floor(cx * P + 0.5) / P;
        cy = floor(cy * P / 4 + 0.5) * 4 / P;
    }
    g_P = P; g_cx = cx; g_cy = cy;
    if (done) g_moving = 0;
    if (done) { region_for(P, cx, cy, &r); redraw(&r); }
    else if (!region_has(P, cx, cy)) {
        /* zooming out: draw what the end of the motion needs, if that holds the way there */
        double ex = g_ax - g_sx / g_Pt, ey = g_ay - 4 * g_sy / g_Pt;
        clamp_cam(g_Pt, &ex, &ey);
        region_for(g_Pt, ex, ey, &r);
        if (g_Pt > P || cx < r.px || cy < r.py || cx + g_W / P > r.px + r.cols || cy + 4 * g_H / P > r.py + r.rows) region_for(P, cx, cy, &r);
        redraw(&r);
    }
    paint();
}

/* the game's own zoom buttons, menu items and keys */
static void (__cdecl *real_act_in)(void);
static void (__cdecl *real_do_in)(int);
static void (__cdecl *real_do_out)(int);
static void __cdecl hk_act_in(void) { if (usable()) step(1, 0); else real_act_in(); }
static void __cdecl hk_do_in(int all) { if (usable()) step(1, all == 1); else real_do_in(all); }
static void __cdecl hk_do_out(int all) { if (usable()) step(-1, all); else real_do_out(all); }

void zm_stats(char *buf, int n)
{
    _snprintf(buf, n, "zoom: %d x %d, P %.2f -> %.0f (%.0f..%.0f) at %.3f, %.3f; level %d, view %d x %d at %d, %d; %d redraws (%.1f ms), %d steps, paint %.1f ms",
              g_W, g_H, g_P, g_Pt, p_min(), p_max(), g_cx, g_cy, GB(G_ZOOM), GI(G_PM_COLS), GI(G_PM_ROWS), GI(G_PM_X), GI(G_PM_Y),
              g_n_redraw, g_redraw_ms, g_n_tick, g_paint_ms);
}

void zm_setup(const char *ini, double scale, void (*log)(const char *fmt, ...))
{
    static const DWORD cap_at[3][2] = { { 0x469331, 0x469372 }, { 0x4693C8, 0x469409 }, { 0x46945F, 0x4694A3 } };
    static const BYTE h10[6] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10 }, h18[6] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x18 };
    DWORD old;
    int i;
    g_log = log; g_scale = scale;
    g_enabled = 0;
    if (!hds_on() || !GetPrivateProfileIntA("Style", "SmoothZoom", 1, ini)) return;
    QueryPerformanceFrequency(&g_freq);
    for (i = 0; i < 3; i++) {       /* mov dword ptr [pm_screen_width / height], limit */
        const BYTE *a = (const BYTE *)(ULONG_PTR)cap_at[i][0], *b = (const BYTE *)(ULONG_PTR)cap_at[i][1];
        if (a[0] != 0xC7 || a[1] != 5 || *(const DWORD *)(a + 2) != G_PM_COLS || b[0] != 0xC7 || b[1] != 5 || *(const DWORD *)(b + 2) != G_PM_ROWS) {
            log("smooth zoom: unexpected code; off"); return;
        }
        g_capc[i] = *(const int *)(a + 6); g_capr[i] = *(const int *)(b + 6);
    }
    if (memcmp((void *)FN_RESIZE_PM, h10, 6) || memcmp((void *)FN_DO_ZOOM_IN, h10, 6) || memcmp((void *)FN_DO_ZOOM_OUT, h10, 6) ||
        memcmp((void *)FN_ACT_ZOOM_IN, h18, 6) || GB(PATCH_MENU_IN) != 0x0F || GB(PATCH_MENU_IN + 1) != 0x84) {
        log("smooth zoom: unexpected code; off"); return;
    }
    if (*(const BYTE *)FN_SWAP_CIRCUS != 0x55) { log("smooth zoom: unexpected code; off"); return; }
    *(void **)&real_resize = hds_hook_code(FN_RESIZE_PM, h10, 6, (void *)hk_resize);
    *(void **)&real_do_in = hds_hook_code(FN_DO_ZOOM_IN, h10, 6, (void *)hk_do_in);
    *(void **)&real_do_out = hds_hook_code(FN_DO_ZOOM_OUT, h10, 6, (void *)hk_do_out);
    *(void **)&real_act_in = hds_hook_code(FN_ACT_ZOOM_IN, h18, 6, (void *)hk_act_in);
    if (VirtualProtect((void *)PATCH_MENU_IN, 6, PAGE_EXECUTE_READWRITE, &old)) {
        memset((void *)PATCH_MENU_IN, 0x90, 6);          /* at the closest level do_act_zoom_in is asked too */
        VirtualProtect((void *)PATCH_MENU_IN, 6, old, &old);
    }
    g_enabled = 1;
    log("smooth zoom: on (views up to %dx%d, %dx%d, %dx%d)", g_capc[0], g_capr[0], g_capc[1], g_capr[1], g_capc[2], g_capr[2]);
}
