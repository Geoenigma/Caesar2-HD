/* hdsprites.c - the city view of Caesar II Win95 v1.01 drawn with HD art at screen resolution.
 *
 * The game keeps drawing its 8-bit city frame exactly as before.  While it does, every call of its
 * city blitters is recorded (an op: what it drew, where, which pixels it covered).  When c2hd copies
 * the frame to the window, scaled_blit enlarges it as always and then hds_composite() re-draws, over
 * that, the ops that have HD art: CITYFIXT diamonds (terrain, rivers, paving, aqueduct pieces) and
 * LTLMEN1B people and HOUSES1 houses, scaled from the one HD sheet for every zoom level.  Ops without HD art (other
 * buildings, their tops, markers, overlays) stay as the enlarged 8-bit pixels and still hide what the
 * game drew before them.  The method, the game's routines and their addresses are in
 * design\city_hd_sprites.md.
 *
 * c2hd.ini  [Style] HDSprites=1   ; 0 = off (no hooks at all: the game's own look)
 *                   HDArt=hd       ; folder (in the game folder) with CITYFIXT\NNN.png, LTLMEN1B\NNN.png
 */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <wincodec.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hdsprites.h"
#include "zoom.h"
#include "crowd.h"
#include "water.h"

/* ---- game addresses (v1.01) ---------------------------------------------------------------------- */
#define G_BACKBUF       0x4F2F44   /* unsigned char *internal_screen: where the blitters write */
#define G_STRIDE        0x509180   /* int screen_width */
#define G_SPRITE_X      0x4FD598
#define G_SPRITE_Y      0x4FD59C
#define G_SPRITE_START  0x519294
#define G_IMAGE_NO      0x509110   /* sprite_image_no */
#define G_SPRITE_W      0x4FD948   /* sprite_width */
#define G_Y_LENGTH      0x4F2FA4
#define G_X_LENGTH      0x5192F0
#define G_X_OFSET       0x4FD56C
#define G_PEOPLE        0x4D3050   /* people_data[2] (city, province) */
#define G_FIXT          0x4D3058   /* fixt_data[2] */
#define G_HOUSES        0x4D3060   /* house_data[2] */
#define G_BUILD1        0x4D3068   /* building_data1..4[2]: 0x4D3068, 70, 78, 80 */
#define G_TOPS          0x4D3088   /* tops_data[2] */
#define G_PM_X          0x52C244
#define G_PM_Y          0x52C24C
#define G_HAT_START     0x50F190   /* sprite_hat_start */
#define G_ZOOM          0x54F440   /* byte zoom_level 0..2 */
#define G_MAP_MODE      0x4D3030   /* byte: 0 city */
#define G_OVERLAYS_ON   0x55106C   /* int: 1 while a report overlay is held (people bank = overlay art) */
#define G_CITY_MAP      0x52C2E0   /* 80 x 80 squares of 20 bytes: +7, +8 the walkers on it */
#define G_WALKERS       0x568800   /* citizen_list[201], 58 bytes each: +0x34 short image_id */
#define G_PM_SHOWN      0x52C0B8   /* pm_shown_ptr: byte offset into city_map of the square being drawn */
#define G_PM_SHOWN_Y    0x54F8A0
#define G_PM_HALF_W     0x558220   /* half a diamond: 30 / 14 / 6, 15 / 7 / 3 */
#define G_PM_HALF_H     0x54B6F8
#define FN_PLACE_SPRITE 0x479C8C   /* place_sprite(edge): the walkers of one square */
#define FN_CITY_BASE    0x476C14   /* show_citymap_base: first pass of a city frame */
#define FN_CITY_TOP     0x477174   /* show_citymap_top: last pass */

#define GI(a) (*(volatile int *)(ULONG_PTR)(a))
#define GB(a) (*(volatile BYTE *)(ULONG_PTR)(a))
#define GP(a) (*(BYTE *volatile *)(ULONG_PTR)(a))

#define BUF_H   1024               /* the tallest back buffer (CAESAR2_WIDE.EXE: 1280 x 1024) */
#define PAD     320                /* scratch rows above and below (hats reach up from sprite_y) */

static void (*g_log)(const char *fmt, ...);
static int g_enabled;              /* [Style] HDSprites */
static int g_water;                /* [Style] WaterAnim */
static int g_smooth;               /* [Style] HDSmoothEdges: tile edges on the true diamond, not the 1x staircase */
static int g_shadow = 1;
static double g_pscale = 0.75;     /* [Style] PeopleSize: people drawn at this share of their height, standing where they stood */           /* [Style] PeopleShadow: people cast a soft shadow and take a little of the ground's colour */
static int g_on = 1;               /* re-draw (test builds toggle it) */
#ifdef C2HD_TEST
static volatile int g_phase;   /* where a crash happened: 1 frame_begin 2 base pass 4 top pass 5 frame_end 6 composite */
static LONG CALLBACK hds_crash(EXCEPTION_POINTERS *e)
{
    static int n;
    DWORD c = e->ExceptionRecord->ExceptionCode;
    if ((c == EXCEPTION_ACCESS_VIOLATION || c == EXCEPTION_ILLEGAL_INSTRUCTION || c == EXCEPTION_INT_DIVIDE_BY_ZERO) && n++ < 4) {
        HMODULE m = NULL; char mod[MAX_PATH] = "?";
        void *ip = e->ExceptionRecord->ExceptionAddress;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)ip, &m);
        if (m) GetModuleFileNameA(m, mod, sizeof mod);
        g_log("hd sprites: exception %08lX at %p (%s +%lX) addr %p phase %d eax %08lX ebx %08lX ecx %08lX edx %08lX esi %08lX edi %08lX esp %08lX",
              c, ip, mod, (DWORD)((BYTE *)ip - (BYTE *)m), (void *)e->ExceptionRecord->ExceptionInformation[1], g_phase,
              e->ContextRecord->Eax, e->ContextRecord->Ebx, e->ContextRecord->Ecx, e->ContextRecord->Edx,
              e->ContextRecord->Esi, e->ContextRecord->Edi, e->ContextRecord->Esp);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#define PHASE(n) (g_phase = (n))
#define DBG(i, n) (g_dbg[i] += (n))
#else
#define PHASE(n) ((void)0)
#define DBG(i, n) ((void)0)
#endif
static char g_dir[MAX_PATH], g_art[MAX_PATH];

/* ---- the blitters ------------------------------------------------------------------------------ */
enum { K_DIA, K_DIAL, K_DIAR, K_HAT, K_ROOF, K_SPR, K_SPRL, K_SPRR };
typedef void (__cdecl *Blit)(BYTE *bank, int a, int b);
typedef struct { DWORD addr; BYTE kind, zoom; Blit fn; } Prim;
static Prim g_prim[] = {
    { 0x48D6F2, K_DIA, 0 }, { 0x48E244, K_DIAL, 0 }, { 0x48E7B6, K_DIAR, 0 },
    { 0x48ED28, K_HAT, 0 }, { 0x49063B, K_HAT, 0 }, { 0x49134B, K_HAT, 0 }, { 0x492058, K_HAT, 0 }, { 0x492E5C, K_HAT, 0 },
    { 0x46F151, K_ROOF, 0 }, { 0x470948, K_ROOF, 0 }, { 0x471569, K_ROOF, 0 }, { 0x47218A, K_ROOF, 0 }, { 0x472FA1, K_ROOF, 0 },
    { 0x469D64, K_DIA, 1 }, { 0x469FF6, K_DIAL, 1 }, { 0x46A12E, K_DIAR, 1 },
    { 0x46A263, K_HAT, 1 }, { 0x46A876, K_HAT, 1 }, { 0x46ABC6, K_HAT, 1 }, { 0x46AF13, K_HAT, 1 }, { 0x46B2DF, K_HAT, 1 },
    { 0x46B672, K_ROOF, 1 }, { 0x46BC09, K_ROOF, 1 }, { 0x46BEF2, K_ROOF, 1 }, { 0x46C1DB, K_ROOF, 1 }, { 0x46C5BE, K_ROOF, 1 },
    { 0x4B0B84, K_DIA, 2 }, { 0x4B0C38, K_DIAL, 2 }, { 0x4B0C92, K_DIAR, 2 },
    { 0x4B0CEC, K_HAT, 2 }, { 0x4B0E5F, K_HAT, 2 }, { 0x4B0F3B, K_HAT, 2 }, { 0x4B1014, K_HAT, 2 }, { 0x4B1130, K_HAT, 2 },
    { 0x4B124F, K_ROOF, 2 }, { 0x4B1396, K_ROOF, 2 }, { 0x4B1447, K_ROOF, 2 }, { 0x4B14F8, K_ROOF, 2 }, { 0x4B162B, K_ROOF, 2 },
    { 0x45E57C, K_SPR, 0 }, { 0x45E60A, K_SPRL, 0 }, { 0x45E661, K_SPRR, 0 },
};
#define NPRIM ((int)(sizeof g_prim / sizeof *g_prim))

static const int g_dia_w[3] = { 58, 26, 10 }, g_dia_h[3] = { 30, 14, 6 };   /* CITYFIXT / 2 / 3 */
static const int g_man[3] = { 16, 8, 4 };                                    /* LTLMEN1B / 2B / 3B */
static const int g_pitch[3] = { 60, 28, 12 };

/* ---- one recorded frame ------------------------------------------------------------------------ */
enum { OP_NH, OP_TILE, OP_MAN, OP_HAT };   /* a diamond; a person or building-top effect; the part of a building above its diamond */
typedef struct {
    BYTE kind, zoom, sheet;        /* sheet: S_FIXT .. S_OVL */
    short idx;
    int x, y, w, h;                /* logical box of the art (unclipped) */
    int cx0, cy0, cx1, cy1;        /* walkers: logical clip */
    int rx, ry, rw, rh;            /* walkers: drawn rectangle, with rw*rh bytes under + rw*rh flags */
    int pool;
    int ox, oy;                    /* composite: box origin in the output (real pixels) */
    const struct Cached_ *c;       /* composite: its picture */
    BYTE trans;                    /* the extra people: 0 = solid .. 255 = invisible */
    BYTE late;                     /* a person on a building: drawn after the hat of his tile (nb: its x, y, sheet, idx) */
    int nb[4];                     /* tiles: the ops of the NW, NE, SW, SE neighbours (-1 none) */
    BYTE hide;                     /* a building-top effect our own picture replaces (industry icon, goods) */
    int kref;                      /* a hat of ours: 1 + the op it is drawn just before (its place in the game's order) */
} Op;

static DWORD *g_lastnh, *g_own, *g_tile;    /* per logical pixel: op numbers (see design note) */
static BYTE *g_fc0;                         /* the same in colour, while g_fc holds its grey version (regrey) */
static BYTE *g_fc;                          /* the 8-bit frame as the city render left it */
static BYTE *g_kb;                          /* per pixel: the byte the last recorded draw left there */
static const struct Mask_ *g_pend_m;        /* a diamond whose bytes go to g_kb once it is drawn */
static int g_pend_x, g_pend_y;
static BYTE *g_scr, *g_scr0;                /* zeroed scratch with the back buffer's layout */
static int g_stride;                        /* of the arrays */
static DWORD g_next = 1, g_ff;              /* next op number, first op of the frame */
static Op *g_ops; static int g_nops, g_capops;
static BYTE *g_pool; static int g_npool, g_cappool;
static int g_rec, g_valid, g_fzoom, g_fstride;
static double g_grey;
static int g_fpx, g_fpy, g_fcols, g_frows;   /* pm_x, pm_y and view size of the recorded frame */
static int *g_spr, g_nspr, g_capspr;        /* the frame's OP_MAN and OP_HAT, in drawing order */
static const BYTE *g_fbits;
static int g_tx0, g_ty0, g_tx1, g_ty1;      /* what the diamonds cover: the map view (clips the HD hats) */
static int g_vx0, g_vy0, g_vx1, g_vy1;      /* bounding box of the frame's ops */
static int g_stat_hathd, g_stat_hatmiss, g_stat_built;
static int g_stat_ops[4], g_stat_hat, g_stat_frames, g_stat_foreign;
static double g_stat_ms;
static unsigned g_dbg[8];   /* composite: tile px, out of range, under a later draw, changed since, no picture, man px, early returns, calls */

/* diamond masks: per zoom, kind (full / left / right) and style (0 full, 1 top, 2 bottom), as row
 * runs relative to sprite_x, sprite_y */
#define MASK_W 80
#define MASK_H 48
#define MASK_M 40                                                    /* scanned before sprite_x / sprite_y too */
typedef struct Mask_ { int done, nrun, ox; short run[MASK_H * 4][3]; } Mask;    /* y, x0, x1; ox = column of the diamond at sprite_x */
static Mask g_mask[3][3][3];

/* ---- art ------------------------------------------------------------------------------------------ */
typedef struct { DWORD *px; int w, h, orig; } Img;      /* premultiplied 0xAARRGGBB; orig: a hat made by orig_picture, 60 units wide */
#define NSPR 256
/* the game's sprite banks, each with one file per zoom level; only the most detailed one is used here */
#define NIND 16                    /* industry types (city_cell.business & 15) */
#define NIST 4                     /* how full: 0 idle or empty .. 3 full */
enum { S_FIXT, S_MEN, S_HOUSE, S_B1A, S_B1B, S_B1C, S_B1D, S_TOP, S_OVL, S_B1F, S_PEO, S_IND, NSHEET = S_IND + NIND * NIST };
/* S_B1F: the circuses with a crowd, in bank 4 in some years; S_PEO: ours only (crowd.c); S_IND..: ours only,
 * the industry building of each type and fill (hd\INDUSTRY\TT\F\062..070.png), read when first needed */
static const char *g_sheet[NSHEET] = { "CITYFIXT", "LTLMEN1B", "HOUSES1", "BUILD1A", "BUILD1B", "BUILD1C", "BUILD1D", "CITYTOP1", "OVERLAY1", "BUILD1F", "PEOPLE" };
static char g_indname[NIND * NIST][16];
static BYTE g_indf[NIND * NIST][9];        /* 1: the file is there, 2: read */
static int g_nind;                         /* [Style] IndustryArt and how many types have pictures */
enum { F_PIC, F_HAT, NFORM };

/* people standing about on buildings (crowd.c, [Style] Bustle): hd\crowds.txt, one spot a line,
 *   SHEET NNN dx dy [people [stroll]]
 * dx, dy = the spot in pixels of the HD picture NNN.png (232 wide = 4 x the game's), from the centre of its
 * ground diamond (x to the right, y down); people = how many stand there (1); stroll = how far they walk
 * about, in the same pixels (24).  SHEET IND_TT_F = our industry building of type TT at fill F
 * (AssetExport\industry\kit\spots.txt, so that more people work there the fuller it is). */
typedef struct { short dx, dy; BYTE n, r; WORD stay0, stay1, away; } Spot;   /* times in game ticks */
#ifdef C2HD_TEST
static int g_tw[NIST], g_twmax[NIST], g_twsum[NIST], g_twfr;   /* industry workers drawn a frame, by fill */
#endif
#define NSPOT 4096
static Spot *g_spot;
static short g_spot0[NSHEET][NSPR], g_spotn[NSHEET][NSPR];      /* first spot of a picture, how many */
static int g_nspot;                            /* a sprite's diamond (or whole picture), its hat */
static Img g_hd[NSHEET][NSPR];                           /* the HD files, native size */
typedef struct { Img im; DWORD pal; } Orig;
static Orig g_orig[NFORM][NSHEET][NSPR];                 /* zoom-0 originals in colour, enlarged 4x */
/* the water in an HD picture (NNN_w.png): how much of each pixel is water, and the painted ripples as steps
 * along dir (the water's light colour less its dark one; 64 = all of it).  The picture itself then holds
 * the water without them, so that they can be drawn where they have moved to (wat_px). */
typedef struct { BYTE *w; signed char *r; int dir[3]; } Pool;
static Pool g_pool_hd[NSHEET][NSPR];
static int g_nwater;
typedef struct Cached_ { DWORD *px; int w, h; double P; DWORD pal; BYTE *ww; signed char *wr; int dir[3]; } Cached;
static Cached g_cache[NFORM][NSHEET][NSPR];              /* scaled for P real pixels per tile */
static BYTE *g_pl8[NSHEET]; static int g_pl8n[NSHEET];   /* the zoom-0 files */
static int g_art_loaded;
static BYTE g_keep[NSHEET][NSPR];                        /* [Style] HDKeep..: numbers that keep the original */

static int is_tile_sheet(int s) { return s != S_MEN && s != S_TOP && s != S_PEO; }

/* "46-97,112-135" -> keep[i] = 1 */
static void parse_keep(const char *t, BYTE *keep)
{
    while (*t) {
        char *e;
        long a = strtol(t, &e, 10), b = a;
        if (e == t) { t++; continue; }
        t = e;
        while (*t == ' ') t++;
        if (*t == '-') { t++; b = strtol(t, &e, 10); if (e == t) b = a; t = e; }
        for (; a <= b; a++) if (a >= 0 && a < NSPR) keep[a] = 1;
    }
}

static int has_orig(int s, int i)
{
    const BYTE *d = g_pl8[s];
    int o = 8 + i * 16, w, h, st;
    if (!d || i < 0 || i >= NSPR || o + 16 > g_pl8n[s] || i >= (d[2] | d[3] << 8)) return 0;
    w = d[o] | d[o + 1] << 8; h = d[o + 2] | d[o + 3] << 8; st = d[o + 4] | d[o + 5] << 8 | d[o + 6] << 16;
    if (is_tile_sheet(s)) return w == 58 && h == 30 && st + 900 <= g_pl8n[s];
    return w > 0 && h > 0 && w <= 256 && h <= 256 && st + w * h <= g_pl8n[s];
}
static DWORD *load_png(IWICImagingFactory *fac, const char *path, int *w, int *h);

/* an industry picture of ours, read the first time it is wanted (the game's thread, inside its drawing) */
static int ind_ready(int s, int i)
{
    int v = s - S_IND, k = i - 62;
    if (v < 0 || v >= NIND * NIST || k < 0 || k >= 9 || !g_indf[v][k]) return 0;
    if (g_indf[v][k] == 1) {
        IWICImagingFactory *fac = NULL;
        char p[MAX_PATH];
        int w, h;
        DWORD *px = NULL;
        g_indf[v][k] = 3;                                  /* tried */
        CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
        if (SUCCEEDED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&fac))) {
            _snprintf(p, sizeof p, "%s%s\\%03d.png", g_art, g_sheet[s], i);
            px = load_png(fac, p, &w, &h);
            IWICImagingFactory_Release(fac);
        }
        if (px && w == 232 && h >= 120) { g_hd[s][i].px = px; g_hd[s][i].w = w; g_hd[s][i].h = h; g_indf[v][k] = 2; }
        else { free(px); g_log("hd sprites: cannot use %s%s\\%03d.png", g_art, g_sheet[s], i); }
    }
    return g_indf[v][k] == 2;
}

/* the sheet the industry square being drawn now takes picture i (62..70) from: ours for its type and how
 * full it is, else BUILD1C.  The building's first square (the one the game keeps its type and output
 * in, with the next one marked as well) is found among the three by three ending here. */
/* the industry building the square being drawn now is part of: its type and how full (0..3); 0 = none */
static int ind_here(int *type, int *fill)
{
    const BYTE *M = (const BYTE *)(ULONG_PTR)G_CITY_MAP, *c = NULL;
    int off = GI(G_PM_SHOWN), x, y, dx, dy, t, lv, f;
    if (!g_nind || off < 0 || off >= 80 * 80 * 20 || off % 20) return 0;
    x = off / 20 % 80; y = off / 20 / 80;
    for (dy = 0; dy < 3 && !c; dy++)
        for (dx = 0; dx < 3 && !c; dx++) {
            const BYTE *q;
            if (x - dx < 0 || y - dy < 0 || x - dx + 1 >= 80) continue;
            q = M + ((size_t)(y - dy) * 80 + (x - dx)) * 20;
            if (q[0] == 0xFA && (q[3] & 0x80) && q[20] == 0xFA && (q[23] & 0x80)) c = q;
        }
    if (!c) return 0;
    t = c[0x13] & 15; lv = c[9] >> 4;
    f = !((c[5] | c[25]) & 15) || !lv ? 0 : lv <= 2 ? 1 : lv <= 5 ? 2 : 3;
#ifdef C2HD_TEST
    {   /* each building once: where, what, how full */
        static int seen[64], ns;
        int o = (int)(c - M), k;
        for (k = 0; k < ns && seen[k] != o; k++) ;
        if (k == ns && ns < 64) {
            seen[ns++] = o;
            g_log("industry at %d,%d: type %d, output %d, active %d/%d -> fill %d", o / 20 % 80, o / 20 / 80, t, lv, c[5] & 15, c[25] & 15, f);
        }
    }
#endif
    *type = t; *fill = f;
    return 1;
}

static int ind_sheet(int i)
{
    int t, f;
    if (i < 62 || i > 70 || !ind_here(&t, &f)) return S_B1C;
    for (; f >= 0; f--) if (ind_ready(S_IND + t * NIST + f, i)) return S_IND + t * NIST + f;
    return S_B1C;
}

/* sheet s, sprite i can be drawn in detail: the HD file or the zoom-0 original */
static int has_art(int s, int i)
{
    if (i < 0 || i >= NSPR) return 0;
    return g_hd[s][i].px != NULL || has_orig(s, i);
}

/* Bank 4 holds BUILDnD (empty seats) or BUILDnF (a crowd), read anew when the year changes.  Told apart by
 * places where the two files differ, for each zoom level. */
#define NDIFF 16
static struct { int n, at[NDIFF]; BYTE d[NDIFF], f[NDIFF]; } g_df[3];
static BYTE *read_file(const char *name, int *n);
static void find_df(void)
{
    int z, i, last;
    for (z = 0; z < 3; z++) {
        char a[16], b[16];
        int na = 0, nb = 0;
        BYTE *d, *f;
        _snprintf(a, sizeof a, "BUILD%dD.PL8", z + 1); _snprintf(b, sizeof b, "BUILD%dF.PL8", z + 1);
        d = read_file(a, &na); f = read_file(b, &nb);
        g_df[z].n = 0;
        if (d && f)
            for (i = 0, last = -64; i < na && i < nb && g_df[z].n < NDIFF; i++)
                if (d[i] != f[i] && i - last >= 64) {
                    int k = g_df[z].n++;
                    g_df[z].at[k] = last = i; g_df[z].d[k] = d[i]; g_df[z].f[k] = f[i];
                }
        free(d); free(f);
    }
}
static int bank4_sheet(const BYTE *bank)
{
    int z = GB(G_ZOOM), k, d = 0, f = 0;
    if (z > 2) return S_B1D;
    for (k = 0; k < g_df[z].n; k++) { d += bank[g_df[z].at[k]] == g_df[z].d[k]; f += bank[g_df[z].at[k]] == g_df[z].f[k]; }
    return f > d ? S_B1F : S_B1D;
}

/* the sheet of a bank the city is drawn from now, or -1 */
static int bank_sheet(const BYTE *bank)
{
    int k;
    if (!bank) return -1;
    if (bank == GP(G_FIXT)) return S_FIXT;
    if (bank == GP(G_HOUSES)) return S_HOUSE;
    for (k = 0; k < 4; k++) if (bank == GP(G_BUILD1 + 8 * k)) return k == 3 ? bank4_sheet(bank) : S_B1A + k;
    if (bank == GP(G_TOPS)) return S_TOP;
    if (bank == GP(G_PEOPLE)) return GI(G_OVERLAYS_ON) == 1 ? S_OVL : S_MEN;
    return -1;
}

static DWORD *load_png(IWICImagingFactory *fac, const char *path, int *w, int *h)
{
    WCHAR wp[MAX_PATH];
    IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *frm = NULL;
    IWICFormatConverter *cnv = NULL;
    DWORD *px = NULL;
    UINT W, H;
    MultiByteToWideChar(CP_ACP, 0, path, -1, wp, MAX_PATH);
    if (FAILED(IWICImagingFactory_CreateDecoderFromFilename(fac, wp, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) return NULL;
    if (SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, 0, &frm)) && SUCCEEDED(IWICImagingFactory_CreateFormatConverter(fac, &cnv)) &&
        SUCCEEDED(IWICFormatConverter_Initialize(cnv, (IWICBitmapSource *)frm, &GUID_WICPixelFormat32bppPBGRA,
                                                 WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(IWICBitmapFrameDecode_GetSize(frm, &W, &H)) && W > 0 && H > 0 && W <= 1024 && H <= 1024 &&
        (px = (DWORD *)malloc((size_t)W * H * 4)) != NULL) {
        if (FAILED(IWICFormatConverter_CopyPixels(cnv, NULL, W * 4, W * H * 4, (BYTE *)px))) { free(px); px = NULL; }
        else { *w = (int)W; *h = (int)H; }
    }
    if (cnv) IWICFormatConverter_Release(cnv);
    if (frm) IWICBitmapFrameDecode_Release(frm);
    IWICBitmapDecoder_Release(dec);
    return px;
}

static BYTE *read_file(const char *name, int *n)
{
    char p[MAX_PATH];
    FILE *f;
    BYTE *d = NULL;
    long len;
    _snprintf(p, sizeof p, "%s%s", g_dir, name);
    if ((f = fopen(p, "rb")) == NULL) {
        _snprintf(p, sizeof p, "%sdata\\%s", g_dir, name);
        if ((f = fopen(p, "rb")) == NULL) return NULL;
    }
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    if (len > 16 && len < (1 << 24) && (d = (BYTE *)malloc(len)) != NULL && fread(d, 1, len, f) != (size_t)len) { free(d); d = NULL; }
    fclose(f);
    if (d) *n = (int)len;
    return d;
}

/* blur an n-channel picture of floats with a box, three times: near enough a Gaussian of radius * 1.1 */
static void blur3(float *a, int w, int h, int n, int rad)
{
    int m = w > h ? w : h, pass, i, k, c;
    float *t = (float *)malloc((size_t)m * sizeof *t);
    if (!t) return;
    for (pass = 0; pass < 6; pass++) {
        int len = pass & 1 ? h : w, lines = pass & 1 ? w : h, step = (pass & 1 ? w : 1) * n, next = (pass & 1 ? 1 : w) * n;
        for (i = 0; i < lines; i++)
            for (c = 0; c < n; c++) {
                float *p = a + (size_t)i * next + c, sum = 0;
                for (k = 0; k < len; k++) t[k] = p[(size_t)k * step];
                for (k = 0; k <= rad && k < len; k++) sum += t[k];
                for (k = 0; k < len; k++) {
                    p[(size_t)k * step] = sum / (2 * rad + 1);
                    if (k + rad + 1 < len) sum += t[k + rad + 1];
                    if (k - rad >= 0) sum -= t[k - rad];
                }
            }
    }
    free(t);
}

/* take the painted ripples out of a picture's water (see Pool) */
static int *g_wlist, g_nwlist;
static void split_water(int n)
{
    int s = g_wlist[n] / NSPR, i = g_wlist[n] % NSPR, k, c, x, y, pass;
    Img *im = &g_hd[s][i];
    Pool *p = &g_pool_hd[s][i];
    int W = im->w, H = im->h, sz = W * H, hist[256] = { 0 }, cnt = 0, lo = 0, hi = 255, m;
    float *f = (float *)malloc((size_t)sz * 4 * sizeof *f), sl[3] = { 0 }, sh[3] = { 0 }, nl = 0, nh = 0, L;
    BYTE *have = (BYTE *)calloc(sz, 1);
    p->r = (signed char *)calloc(sz, 1);
    if (!f || !have || !p->r) { free(f); free(have); free(p->w); free(p->r); p->w = NULL; p->r = NULL; return; }
#define LUMA(q) ((int)(((q) >> 16 & 255) * 77 + ((q) >> 8 & 255) * 151 + ((q) & 255) * 28) >> 8)
    /* 2 px along the bank keep (most of) the picture as it is: its stones and foam would sway into the
     * water.  The picture's own border is no bank, there the next tile goes on. */
    for (k = 0; k < sz; k++) have[k] = im->px[k] >> 24 >= 250 && p->w[k] < 128 ? 1 : 0;
    for (pass = 1; pass <= 2; pass++)
        for (k = 0; k < sz; k++) {
            x = k % W; y = k / W;
            if (!have[k] && ((x > 0 && have[k - 1] == pass) || (x < W - 1 && have[k + 1] == pass) ||
                             (y > 0 && have[k - W] == pass) || (y < H - 1 && have[k + W] == pass))) have[k] = (BYTE)(pass + 1);
        }
    for (k = 0; k < sz; k++) if (have[k] > 1 && p->w[k] >= 128) p->w[k] = (BYTE)(have[k] == 2 ? 60 : 127);
    for (k = 0; k < sz; k++) {
        DWORD q = im->px[k];
        int in = p->w[k] >= 128 && q >> 24 >= 250;
        have[k] = (BYTE)in;
        f[4 * k] = in ? (float)(q & 255) : 0; f[4 * k + 1] = in ? (float)(q >> 8 & 255) : 0;
        f[4 * k + 2] = in ? (float)(q >> 16 & 255) : 0; f[4 * k + 3] = (float)in;
        if (in) { hist[LUMA(q)]++; cnt++; }
    }
    if (cnt < 20) { free(f); free(have); free(p->w); free(p->r); p->w = NULL; p->r = NULL; return; }
    for (m = 0, k = 0; k < 256; k++) { m += hist[k]; if (m >= cnt / 5) { lo = k; break; } }
    for (m = 0, k = 255; k >= 0; k--) { m += hist[k]; if (m >= cnt / 12 + 1) { hi = k; break; } }
    for (k = 0; k < sz; k++)
        if (have[k]) {
            DWORD q = im->px[k];
            int l = LUMA(q);
            if (l <= lo) { for (c = 0; c < 3; c++) sl[c] += q >> (8 * c) & 255; nl++; }
            if (l >= hi) { for (c = 0; c < 3; c++) sh[c] += q >> (8 * c) & 255; nh++; }
        }
    for (c = 0; c < 3; c++) p->dir[c] = (int)(sh[c] / nh - sl[c] / nl + 0.5f);
    L = (p->dir[2] * 77 + p->dir[1] * 151 + p->dir[0] * 28) / 256.0f;
    if (L < 12) L = 12;
    blur3(f, W, H, 4, W / 46 > 1 ? W / 46 : 1);
    for (k = 0; k < sz; k++) {
        DWORD q = im->px[k], o = q & 0xFF000000u;
        float a = f[4 * k + 3], b[3];
        int w = p->w[k], v;
        if (!w || a < 1e-4f) { if (!have[k]) continue; }
        for (c = 0; c < 3; c++) b[c] = f[4 * k + c] / a;
        if (have[k]) {
            v = (int)floor((LUMA(q) - (b[2] * 77 + b[1] * 151 + b[0] * 28) / 256) * 64 / L + 0.5);
            p->r[k] = (signed char)(v > 127 ? 127 : v < -127 ? -127 : v);
        }
        for (c = 0; c < 3; c++) {
            int old = q >> (8 * c) & 255, al = q >> 24;
            v = (int)(old + (b[c] * al / 255 - old) * w / 255 + 0.5f);
            o |= (DWORD)(v < 0 ? 0 : v > al ? al : v) << (8 * c);
        }
        im->px[k] = o;
    }
    /* towards the picture's border the ripples fade: what sways there comes from the next tile, which this
     * one does not know (the pattern of water.c runs on across the join) */
    for (k = 0; k < sz; k++) f[k] = im->px[k] >> 24 >= 250 ? 1.0f : 0.0f;
    blur3(f, W, H, 1, W / 77 > 1 ? W / 77 : 1);
    for (k = 0; k < sz; k++)
        if (p->r[k]) {
            float e = (f[k] - 0.55f) * 2.6f;       /* 0.5 on a straight border, 1 well inside */
            x = k % W; y = k / W;
            if (x < 6 || y < 6 || x >= W - 6 || y >= H - 6) e = e < 0.4f ? e : 0.4f;
            p->r[k] = (signed char)(p->r[k] * (e < 0 ? 0 : e > 1 ? 1 : e));
        }
    /* carry the ripples a little past the bank, for what sways in from there */
    for (pass = 0; pass < W / 29 + 1; pass++) {
        for (y = 0; y < H; y++)
            for (x = 0; x < W; x++) {
                int sum = 0, num = 0;
                k = y * W + x;
                if (have[k]) continue;
                if (x > 0 && have[k - 1] == 1) { sum += p->r[k - 1]; num++; }
                if (x < W - 1 && have[k + 1] == 1) { sum += p->r[k + 1]; num++; }
                if (y > 0 && have[k - W] == 1) { sum += p->r[k - W]; num++; }
                if (y < H - 1 && have[k + W] == 1) { sum += p->r[k + W]; num++; }
                if (num) { p->r[k] = (signed char)(sum * 3 / (num * 4)); have[k] = 2; }
            }
        for (k = 0; k < sz; k++) if (have[k] == 2) have[k] = 1;
    }
    free(f); free(have);
}

static void par_for(int n, void (*fn)(int));

static void load_art(void)
{
    IWICImagingFactory *fac = NULL;
    int s, i, n[NSHEET] = { 0 }, all = 0, o = 0;
    char t[400];
    static int list[NSHEET * NSPR];
    g_art_loaded = 1;
    for (s = 0; s < S_IND; s++) {
        char f[32];
        _snprintf(f, sizeof f, "%s.PL8", g_sheet[s]);
        g_pl8[s] = read_file(f, &g_pl8n[s]);
    }
    find_df();
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&fac))) {
        g_log("hd sprites: no WIC");
        return;
    }
    for (s = 0; s < S_IND; s++) {
        char d[MAX_PATH];
        _snprintf(d, sizeof d, "%s%s", g_art, g_sheet[s]);
        if (GetFileAttributesA(d) != INVALID_FILE_ATTRIBUTES)
            for (i = 0; i < NSPR; i++) {
                char p[MAX_PATH];
                int w, h;
                DWORD *px;
                _snprintf(p, sizeof p, "%s%s\\%03d.png", g_art, g_sheet[s], i);
                if (g_keep[s][i] || GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES) continue;
                if ((px = load_png(fac, p, &w, &h)) == NULL) { g_log("hd sprites: cannot read %s", p); continue; }
                g_hd[s][i].px = px; g_hd[s][i].w = w; g_hd[s][i].h = h;
                n[s]++; all++;
                if (!g_water) continue;
                _snprintf(p, sizeof p, "%s%s\\%03d_w.png", g_art, g_sheet[s], i);
                if (GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES) {
                    int mw, mh, k;
                    if ((px = load_png(fac, p, &mw, &mh)) == NULL) continue;
                    if (mw == w && mh == h && (g_pool_hd[s][i].w = (BYTE *)malloc((size_t)w * h)) != NULL) {
                        for (k = 0; k < w * h; k++) g_pool_hd[s][i].w[k] = (BYTE)(px[k] >> 8);
                        list[g_nwater++] = s * NSPR + i;
                    }
                    free(px);
                }
            }
        o += _snprintf(t + o, sizeof t - o, " %s %d%s", g_sheet[s], n[s], g_pl8[s] || s == S_PEO ? "" : " (no original)");
    }
    for (i = 0; i < NSPR && g_hd[S_PEO][i].px; i++) ;
    crowd_people(i / 24);          /* whole persons only */
    IWICImagingFactory_Release(fac);
    if (g_nind) {   /* the industry pictures are only looked for now; read when a building needs them */
        int t, f, nt = 0;
        for (t = 0; t < NIND; t++) {
            int any = 0;
            for (f = 0; f < NIST; f++)
                for (i = 0; i < 9; i++) {
                    char p[MAX_PATH];
                    _snprintf(g_indname[t * NIST + f], sizeof g_indname[0], "INDUSTRY\\%02d\\%d", t, f);
                    g_sheet[S_IND + t * NIST + f] = g_indname[t * NIST + f];
                    _snprintf(p, sizeof p, "%s%s\\%03d.png", g_art, g_indname[t * NIST + f], 62 + i);
                    if (GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES) { g_indf[t * NIST + f][i] = 1; any = 1; }
                }
            nt += any;
        }
        g_nind = nt;
        g_log("hd sprites: industry buildings of our own for %d of the 16 types", nt);
    }
    g_log("hd sprites: pictures from %s:%s", g_art, t);
    if (g_nwater && wat_alloc()) {
        LARGE_INTEGER a, b, fq;
        QueryPerformanceCounter(&a);
        par_for(WAT_FRAMES, wat_make);
        g_wlist = list; g_nwlist = g_nwater;
        par_for(g_nwater, split_water);
        QueryPerformanceCounter(&b); QueryPerformanceFrequency(&fq);
        g_log("water: %d pictures move, %d steps; made in %d ms", g_nwater, WAT_FRAMES, (int)((b.QuadPart - a.QuadPart) * 1000 / fq.QuadPart));
    }
    if (!all) {   /* no HD art installed: keep the game's own look */
        g_log("hd sprites: no pictures in %s; off", g_art);
        g_enabled = 0;
    }
}

/* ---- a few worker threads --------------------------------------------------------------------- */
#define MAXWORK 7
static HANDLE g_wsem, g_wdone;
static int g_nwork = -1;
static void (*g_wfn)(int);
static volatile LONG g_wnext, g_wleft;
static LONG g_wn;
static DWORD WINAPI worker(LPVOID p)
{
    (void)p;
    for (;;) {
        LONG i;
        WaitForSingleObject(g_wsem, INFINITE);
        while ((i = InterlockedIncrement(&g_wnext) - 1) < g_wn) g_wfn(i);
        if (InterlockedDecrement(&g_wleft) == 0) SetEvent(g_wdone);
    }
}
/* fn(0) .. fn(n - 1), spread over the threads; returns when all are done */
static void par_for(int n, void (*fn)(int))
{
    LONG i;
    if (n <= 0) return;
    if (g_nwork < 0) {
        SYSTEM_INFO si;
        int k;
        GetSystemInfo(&si);
        g_nwork = 0;
        g_wsem = CreateSemaphoreA(NULL, 0, 64, NULL); g_wdone = CreateEventA(NULL, FALSE, FALSE, NULL);
        if (g_wsem && g_wdone)
            for (k = 0; k < MAXWORK && k < (int)si.dwNumberOfProcessors - 1; k++) {
                HANDLE t = CreateThread(NULL, 1 << 18, worker, NULL, 0, NULL);
                if (!t) break;
                CloseHandle(t); g_nwork++;
            }
    }
    if (n == 1 || g_nwork == 0) { for (i = 0; i < n; i++) fn(i); return; }
    g_wfn = fn; g_wn = n; g_wnext = 0; g_wleft = g_nwork;
    ReleaseSemaphore(g_wsem, g_nwork, NULL);      /* (every thread takes exactly one: it cannot take a
                                                     second while another has not finished its first) */
    while ((i = InterlockedIncrement(&g_wnext) - 1) < n) fn(i);
    WaitForSingleObject(g_wdone, INFINITE);
}

/* weights of dw samples over the source positions a0 .. a0 + span (source pixels); past the ends: the
 * edge pixel, or with `open` nothing */
#define MAXTAP 40
typedef struct { int i0, n; float w[MAXTAP]; } Tap;
static Tap *taps(int sw, double a0, double span, int dw, int open)
{
    Tap *t = (Tap *)malloc((size_t)dw * sizeof *t);
    double r = span / dw;
    int x, i;
    if (!t) return NULL;
    for (x = 0; x < dw; x++) {
        double a, b, sum = 0;
        int i0, i1;
        if (r < 1) { a = a0 + (x + 0.5) * r - 0.5; i0 = (int)floor(a); i1 = i0 + 2; b = a; }
        else { a = a0 + x * r; b = a + r; i0 = (int)floor(a); i1 = (int)ceil(b); }
        if (i1 - i0 > MAXTAP) i1 = i0 + MAXTAP;
        t[x].i0 = i0; t[x].n = i1 - i0;
        for (i = i0; i < i1; i++) {
            double g = r < 1 ? 1 - fabs(i - a) : (i + 1 < b ? i + 1 : b) - (i > a ? i : a);
            if (g < 0) g = 0;
            sum += g;
            t[x].w[i - i0] = (float)(open && (i < 0 || i >= sw) ? 0 : g);
        }
        for (i = 0; i < t[x].n; i++) t[x].w[i] = sum > 0 ? (float)(t[x].w[i] / sum) : 0;
    }
    return t;
}
/* scale a premultiplied picture sw x sh: source rectangle ax, ay, aw, ah to dw x dh (area average) */
static void resample(const DWORD *src, int sw, int sh, double ax, double ay, double aw, double ah,
                     DWORD *dst, int dw, int dh, int open)
{
    Tap *tx = taps(sw, ax, aw, dw, open), *ty = taps(sh, ay, ah, dh, open);
    float *tmp = (float *)malloc((size_t)dw * sh * 4 * sizeof(float)), *acc = (float *)malloc((size_t)dw * 4 * sizeof(float));
    int x, y, i, c;
    if (!tx || !ty || !tmp || !acc) { memset(dst, 0, (size_t)dw * dh * 4); goto out; }
    for (y = 0; y < sh; y++) {
        const DWORD *s = src + (size_t)y * sw;
        float *o = tmp + (size_t)y * dw * 4;
        for (x = 0; x < dw; x++, o += 4) {
            const Tap *t = &tx[x];
            float b = 0, g = 0, r = 0, a = 0;
            for (i = 0; i < t->n; i++) {
                int ii = t->i0 + i;
                DWORD p = s[ii < 0 ? 0 : ii >= sw ? sw - 1 : ii];
                float w = t->w[i];
                b += w * (int)(p & 255); g += w * (int)(p >> 8 & 255); r += w * (int)(p >> 16 & 255); a += w * (int)(p >> 24);
            }
            o[0] = b; o[1] = g; o[2] = r; o[3] = a;
        }
    }
    for (y = 0; y < dh; y++) {
        const Tap *t = &ty[y];
        memset(acc, 0, (size_t)dw * 4 * sizeof(float));
        for (i = 0; i < t->n; i++) {
            int ii = t->i0 + i;
            const float *s = tmp + (size_t)(ii < 0 ? 0 : ii >= sh ? sh - 1 : ii) * dw * 4;
            float w = t->w[i];
            if (w == 0) continue;
            for (x = 0; x < dw * 4; x++) acc[x] += w * s[x];
        }
        for (x = 0; x < dw; x++) {
            DWORD o = 0;
            for (c = 0; c < 4; c++) { int v = (int)(acc[x * 4 + c] + 0.5f); o |= (DWORD)(v > 255 ? 255 : v) << (8 * c); }
            dst[(size_t)y * dw + x] = o;
        }
    }
out:
    free(tx); free(ty); free(tmp); free(acc);
}

/* a terrain tile is drawn opaque inside the game's own diamond mask: take colour where the HD
 * diamond is (partly) transparent from its neighbours */
static void make_opaque(DWORD *px, int w, int h)
{
    int x, y, pass, i;
    BYTE *have = (BYTE *)malloc((size_t)w * h);
    if (!have) return;
    for (i = 0; i < w * h; i++) {
        DWORD p = px[i], a = p >> 24;
        have[i] = a >= 8;
        if (a >= 8 && a < 255) {
            DWORD r = (p >> 16 & 255) * 255 / a, g = (p >> 8 & 255) * 255 / a, b = (p & 255) * 255 / a;
            px[i] = (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
        } else if (a >= 8) px[i] = p & 0xFFFFFF;
    }
    for (pass = 0; pass < 8; pass++) {
        int changed = 0;
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++) {
                int dx, dy, n = 0;
                DWORD r = 0, g = 0, b = 0;
                if (have[y * w + x]) continue;
                for (dy = -1; dy <= 1; dy++)
                    for (dx = -1; dx <= 1; dx++) {
                        int X = x + dx, Y = y + dy;
                        if (X < 0 || Y < 0 || X >= w || Y >= h || have[Y * w + X] != 1) continue;
                        r += px[Y * w + X] >> 16 & 255; g += px[Y * w + X] >> 8 & 255; b += px[Y * w + X] & 255; n++;
                    }
                if (n) { px[y * w + x] = (r / n) << 16 | (g / n) << 8 | (b / n); have[y * w + x] = 2; changed = 1; }
            }
        for (i = 0; i < w * h; i++) if (have[i] == 2) have[i] = 1;
        if (!changed) break;
    }
    for (i = 0; i < w * h; i++) px[i] |= 0xFF000000u;
    free(have);
}

/* An original picture, 4 times the size.  First its dither is evened out (each pixel averaged with the
 * neighbours of nearly its own colour), then it is enlarged smoothly (cubic).  The outline stays hard,
 * on the pixel edges, so the parts of a building still join.  Frees the source. */
static DWORD *enlarge4(DWORD *s, int *w, int *h)
{
    static float k[4][4];
    int W = *w, H = *h, x, y, i, j, c;
    float *f = (float *)malloc((size_t)W * H * 4 * sizeof *f);      /* b, g, r, a */
    DWORD *d = (DWORD *)calloc((size_t)W * H * 16, 4);
    if (!f || !d) { free(f); free(d); return s; }
    for (i = 0; i < 4; i++) {        /* Catmull-Rom at 5/8, 7/8, 1/8, 3/8 past the pixel centre to the left */
        float t = ((i + 2) % 4 * 2 + 1) / 8.0f, t2 = t * t, t3 = t2 * t;
        k[i][0] = (-t3 + 2 * t2 - t) / 2; k[i][1] = (3 * t3 - 5 * t2 + 2) / 2;
        k[i][2] = (-3 * t3 + 4 * t2 + t) / 2; k[i][3] = (t3 - t2) / 2;
    }
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            DWORD e = s[y * W + x];
            float *o = f + ((size_t)y * W + x) * 4, n[3] = { 0 }, den = 0;
            o[0] = o[1] = o[2] = o[3] = 0;
            if (!(e >> 24)) continue;
            for (j = -1; j <= 1; j++)
                for (i = -1; i <= 1; i++) {
                    int xx = x + i, yy = y + j, db, dg, dr;
                    DWORD q;
                    float g;
                    if (xx < 0 || yy < 0 || xx >= W || yy >= H || !((q = s[yy * W + xx]) >> 24)) continue;
                    db = (int)(q & 255) - (int)(e & 255); dg = (int)(q >> 8 & 255) - (int)(e >> 8 & 255); dr = (int)(q >> 16 & 255) - (int)(e >> 16 & 255);
                    g = (float)exp(-(db * db + dg * dg + dr * dr) / (2.0 * 38 * 38)) * (i && j ? 0.5f : i || j ? 0.7f : 1.0f);
                    n[0] += g * (q & 255); n[1] += g * (q >> 8 & 255); n[2] += g * (q >> 16 & 255); den += g;
                }
            for (c = 0; c < 3; c++) o[c] = n[c] / den;
            o[3] = 1;
        }
    for (y = 0; y < 4 * H; y++)
        for (x = 0; x < 4 * W; x++) {
            int x0 = (x + 2) / 4 - 2, y0 = (y + 2) / 4 - 2;
            float v[4] = { 0 };
            DWORD o = 0;
            for (j = 0; j < 4; j++)
                for (i = 0; i < 4; i++) {
                    int xx = x0 + i, yy = y0 + j;
                    const float *q;
                    float g = k[x & 3][i] * k[y & 3][j];
                    xx = xx < 0 ? 0 : xx >= W ? W - 1 : xx; yy = yy < 0 ? 0 : yy >= H ? H - 1 : yy;
                    q = f + ((size_t)yy * W + xx) * 4;
                    for (c = 0; c < 4; c++) v[c] += g * q[c];
                }
            if (v[3] < 0.5f) continue;
            for (c = 0; c < 3; c++) { int t = (int)(v[c] / v[3] + 0.5f); o |= (DWORD)(t < 0 ? 0 : t > 255 ? 255 : t) << (8 * c); }
            d[(size_t)y * 4 * W + x] = 0xFF000000u | o;
        }
    free(f); free(s);
    *w = 4 * W; *h = 4 * H;
    return d;
}

#define HAT_W 128
#define HAT_H 288
#define HAT_X 32
#define HAT_Y 216
typedef struct { int done; BYTE *px; } Hat;
static Hat g_hat[3][NSHEET][NSPR];     /* hats as the game's blitter draws them at each zoom (hat_px) */

/* the zoom-0 original of sprite i as a premultiplied picture: its diamond (58 x 30) or sprite, or its
 * hat over its diamond (the whole 60-wide cell, the diamond's 30 rows last) */
static DWORD *orig_picture(int form, int s, int i, const DWORD *pal, int *w, int *h)
{
    const BYTE *d = g_pl8[s], *p;
    int o = 8 + i * 16, x, y, W, H;
    DWORD *px;
    if (form == F_HAT) {
        const BYTE *q = g_hat[0][s][i].px;
        int top = 0;
        if (!q) return NULL;
        for (; top < HAT_Y; top++) { for (x = 0; x < HAT_W; x++) if (q[top * HAT_W + x]) break; if (x < HAT_W) break; }
        top = top > 1 ? top - 1 : 0;
        W = 60; H = HAT_Y + 30 - top;
        if ((px = (DWORD *)calloc((size_t)W * H, 4)) == NULL) return NULL;
        for (y = 0; y < H; y++)
            for (x = 0; x < 58; x++) { BYTE b = q[(top + y) * HAT_W + HAT_X + x]; if (b) px[y * W + 1 + x] = 0xFF000000u | pal[b]; }
        /* its own ground under it, so that it joins that without a seam (build() cuts it off) */
        p = d + (d[o + 4] | d[o + 5] << 8 | d[o + 6] << 16);
        for (y = 0; y < 30; y++) {
            int rw = y < 15 ? 2 + 4 * y : 2 + 4 * (29 - y), x0 = (58 - rw) / 2;
            for (x = 0; x < rw; x++, p++) {
                DWORD *t = &px[(H - 30 + y) * W + 1 + x0 + x];
                if (!*t) *t = 0xFF000000u | pal[*p];
            }
        }
        /* the straight sides, where the next column of the building goes on: one pixel further, so that
         * no line of the ground shows through the joint */
        {
            int kind = d[o + 12], l = kind == 4 ? 29 : 1, r = kind == 3 ? 30 : 58;
            for (y = 0; y < H - 15; y++) {
                DWORD *t = px + y * W;
                if (t[l] && !t[l - 1]) t[l - 1] = t[l];
                if (t[r] && !t[r + 1]) t[r + 1] = t[r];
            }
        }
    } else {
        int tile = is_tile_sheet(s);
        W = d[o] | d[o + 1] << 8; H = d[o + 2] | d[o + 3] << 8;
        if ((px = (DWORD *)calloc((size_t)W * H, 4)) == NULL) return NULL;
        p = d + (d[o + 4] | d[o + 5] << 8 | d[o + 6] << 16);
        for (y = 0; y < H; y++) {
            int rw = tile ? (y < H / 2 ? 2 + 4 * y : 2 + 4 * (H - 1 - y)) : W, x0 = (W - rw) / 2;
            for (x = 0; x < rw; x++, p++)
                if (tile || *p) px[y * W + x0 + x] = 0xFF000000u | pal[*p];
            if (tile)       /* the row's end pixels go on to the corners: no outline inside the ground */
                for (x = 0; x < x0; x++) { px[y * W + x] = px[y * W + x0]; px[y * W + W - 1 - x] = px[y * W + x0 + rw - 1]; }
        }
    }
    *w = W; *h = H;
    return enlarge4(px, w, h);
}

/* An HD file of a tile sheet is 58 units wide; its lowest 30 units are the ground diamond, what is
 * above is the hat. */
static double pic_rows(const Img *im) { return im->h * (im->orig ? 60.0 : 58.0) / im->w; }      /* zoom-0 rows in the picture */
static int hd_has(int form, int s, int i) { const Img *im = &g_hd[s][i]; return im->px && (form == F_PIC || pic_rows(im) > 31); }

/* the source picture of a form of sprite i: the HD file, or the original in this palette */
static const Img *source(int form, int s, int i, const DWORD *pal, DWORD palsum)
{
    Orig *o = &g_orig[form][s][i];
    if (hd_has(form, s, i)) return &g_hd[s][i];
    if (s >= S_IND) return NULL;                         /* ours only: no original */
    if (!o->im.px || o->pal != palsum) {
        free(o->im.px); o->im.px = NULL;
        if (form == F_PIC && !has_orig(s, i)) return NULL;
        o->im.px = orig_picture(form, s, i, pal, &o->im.w, &o->im.h);
        o->pal = palsum; o->im.orig = form == F_HAT;
    }
    return o->im.px ? &o->im : NULL;
}

/* Build the cached picture for P real pixels per tile.  A tile is 60 units wide and 30 high, its art 58
 * wide in the middle of it.  A diamond becomes P x P/2, opaque to its corners; a hat P wide with the
 * diamond's P/2 rows last, transparent below the diamond's upper edges (the base pass has drawn that
 * part, under the people); a person or effect its own size. */
/* the water of picture s, i for a Cached whose px is ready: resampled the same way */
static void build_water(Cached *c, int s, int i, double ax, double ay, double aw, double ah, int open)
{
    const Img *im = &g_hd[s][i];
    const Pool *p = &g_pool_hd[s][i];
    size_t k, n = (size_t)im->w * im->h, m = (size_t)c->w * c->h, any = 0;
    DWORD *src = (DWORD *)malloc(n * 4), *dst = (DWORD *)malloc(m * 4);
    c->ww = (BYTE *)malloc(m); c->wr = (signed char *)malloc(m);
    if (src && dst && c->ww && c->wr) {
        for (k = 0; k < n; k++) src[k] = 0xFF000000u | (DWORD)p->w[k] << 8 | (DWORD)(BYTE)(p->r[k] + 128);
        resample(src, im->w, im->h, ax, ay, aw, ah, dst, c->w, c->h, open);
        for (k = 0; k < m; k++) {
            DWORD a = dst[k] >> 24;
            c->ww[k] = (BYTE)((dst[k] >> 8 & 255) * (c->px[k] >> 24) / 255);
            c->wr[k] = (signed char)((int)(dst[k] & 255) - (int)(128 * a / 255));
            any |= c->ww[k];
        }
        memcpy(c->dir, p->dir, sizeof c->dir);
    }
    if (!any) { free(c->ww); free(c->wr); c->ww = NULL; c->wr = NULL; }
    free(src); free(dst);
}

static void build(Cached *c, int form, int s, int i, double P, const DWORD *pal, DWORD palsum)
{
    int dw, dh, dd, x, y;
    const Img *im = source(form, s, i, pal, palsum);
    int wet = im && im == &g_hd[s][i] && g_pool_hd[s][i].w != NULL;
    double ax, ay, aw, ah;
    free(c->px); c->px = NULL;
    free(c->ww); free(c->wr); c->ww = NULL; c->wr = NULL;
    if (!im) return;
    if (!is_tile_sheet(s)) {
        double uw = 16, uh = 16.0 * im->h / im->w;
        if (has_orig(s, i)) {
            const BYTE *d = g_pl8[s] + 8 + i * 16;
            uw = d[0] | d[1] << 8; uh = d[2] | d[3] << 8;
        }
        dw = (int)floor(uw * P / 60 + 0.5); dh = (int)floor(uh * P / 60 + 0.5);
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
        if ((c->px = (DWORD *)malloc((size_t)dw * dh * 4)) == NULL) return;
        if ((s == S_MEN || s == S_PEO) && g_pscale < 0.999) {
            /* smaller, on the same feet: the bottom middle of the box */
            int sw = (int)floor(dw * g_pscale + 0.5), sh2 = (int)floor(dh * g_pscale + 0.5), x0;
            DWORD *t;
            if (sw < 1) sw = 1;
            if (sh2 < 1) sh2 = 1;
            memset(c->px, 0, (size_t)dw * dh * 4);
            if ((t = (DWORD *)malloc((size_t)sw * sh2 * 4)) != NULL) {
                resample(im->px, im->w, im->h, 0, 0, im->w, im->h, t, sw, sh2, 0);
                x0 = (dw - sw) / 2;
                for (y = 0; y < sh2; y++) memcpy(c->px + (size_t)(dh - sh2 + y) * dw + x0, t + (size_t)y * sw, (size_t)sw * 4);
                free(t);
            }
        } else resample(im->px, im->w, im->h, 0, 0, im->w, im->h, c->px, dw, dh, 0);
        c->w = dw; c->h = dh;
        if (wet) build_water(c, s, i, 0, 0, im->w, im->h, 0);
        return;
    }
    dw = (int)floor(P + 0.5); dd = (int)floor(P / 2 + 0.5);
    if (dw < 2) dw = 2;
    if (dd < 1) dd = 1;
    {
        int cell = im->orig && form == F_HAT;                       /* 60 wide already */
        double u = im->w / (cell ? 60.0 : 58.0), rows = 30;                         /* source pixels per unit; units */
        dh = dd;
        if (form == F_HAT) { dh = (int)ceil(pic_rows(im) * dd / 30); rows = dh * 30.0 / dd; }
        if ((c->px = (DWORD *)malloc((size_t)dw * dh * 4)) == NULL) return;
        ax = cell ? 0 : -u; ay = im->h - rows * u; aw = 60 * u; ah = rows * u;
        resample(im->px, im->w, im->h, ax, ay, aw, ah, c->px, dw, dh, form == F_HAT);
    }
    if (form == F_PIC) make_opaque(c->px, dw, dh);
    else {
        double hw = dw * 0.5, hh = dd * 0.5, nn = hw * hh / sqrt(hw * hw + hh * hh);
        for (y = dh - dd; y < dh; y++)
            for (x = 0; x < dw; x++) {
                double dv = hh - (y + 0.5 - (dh - dd));                          /* up from the diamond's middle */
                double in = (1 - fabs(x + 0.5 - hw) / hw - dv / hh) * nn;        /* > 0: below an upper edge */
                DWORD *t = &c->px[(size_t)y * dw + x], k;
                if (in <= 0.5) continue;
                if (in >= 1.5) { *t = 0; continue; }
                k = (DWORD)((1.5 - in) * 256);
                *t = ((*t >> 24) * k >> 8) << 24 | ((*t >> 16 & 255) * k >> 8) << 16 | ((*t >> 8 & 255) * k >> 8) << 8 | ((*t & 255) * k >> 8);
            }
    }
    c->w = dw; c->h = dh;
    if (wet) build_water(c, s, i, ax, ay, aw, ah, form == F_HAT);
}

/* ---- recording ------------------------------------------------------------------------------------ */
static int arrays_for(int stride)
{
    size_t n;
    if (stride == g_stride && g_lastnh) return 1;
    if (stride < 320 || stride > 4096) return 0;
    free(g_lastnh); free(g_own); free(g_tile); free(g_fc); free(g_scr0); free(g_kb); free(g_fc0); g_fc0 = NULL;
    n = (size_t)stride * BUF_H;
    g_lastnh = (DWORD *)calloc(n, 4); g_own = (DWORD *)calloc(n, 4); g_tile = (DWORD *)calloc(n, 4);
    g_fc = (BYTE *)calloc(n, 1);
    g_kb = (BYTE *)calloc(n, 1);
    g_scr0 = (BYTE *)calloc((size_t)stride * (BUF_H + 2 * PAD), 1);
    memset(g_mask, 0, sizeof g_mask);
    if (!g_lastnh || !g_own || !g_tile || !g_fc || !g_scr0 || !g_kb) {
        free(g_lastnh); free(g_own); free(g_tile); free(g_fc); free(g_scr0); free(g_kb);
        g_lastnh = g_own = g_tile = NULL; g_fc = g_scr0 = g_scr = g_kb = NULL; g_stride = 0;
        return 0;
    }
    g_scr = g_scr0 + (size_t)PAD * stride;
    g_stride = stride;
    g_next = 1;
    return 1;
}

static Op *new_op(void)
{
    if (g_nops == g_capops) {
        int n = g_capops ? g_capops * 2 : 8192;
        Op *o = (Op *)realloc(g_ops, (size_t)n * sizeof *o);
        if (!o) return NULL;
        g_ops = o; g_capops = n;
    }
    memset(&g_ops[g_nops], 0, sizeof *g_ops);
    g_next = g_ff + (DWORD)g_nops + 1;
    return &g_ops[g_nops++];
}

static int pool_alloc(int n)
{
    if (g_npool + n > g_cappool) {
        int c = g_cappool ? g_cappool : 1 << 16;
        BYTE *p;
        while (c < g_npool + n) c *= 2;
        if ((p = (BYTE *)realloc(g_pool, c)) == NULL) return -1;
        g_pool = p; g_cappool = c;
    }
    g_npool += n;
    return g_npool - n;
}

static void grow_box(int x0, int y0, int x1, int y1)
{
    if (x0 < g_vx0) g_vx0 = x0;
    if (y0 < g_vy0) g_vy0 = y0;
    if (x1 > g_vx1) g_vx1 = x1;
    if (y1 > g_vy1) g_vy1 = y1;
}

/* the pixels a diamond blitter covers: run it once on the scratch buffer with a source of 0xFF */
static const Mask *dia_mask(const Prim *P, int style)
{
    static BYTE src[2048];
    int kind = P->kind - K_DIA, st = style == 1 || style == 2 ? style : 0, x, y, sx, sy, ss;
    Mask *m = &g_mask[P->zoom][kind][kind ? 0 : st];
    BYTE *bb;
    if (m->done) return m;
    memset(src, 0xFF, sizeof src);
    sx = GI(G_SPRITE_X); sy = GI(G_SPRITE_Y); ss = GI(G_SPRITE_START); bb = GP(G_BACKBUF);
    GI(G_SPRITE_X) = 64; GI(G_SPRITE_Y) = 64; GI(G_SPRITE_START) = 0; GP(G_BACKBUF) = g_scr;
    P->fn(src, kind ? 0 : st, 0);
    GI(G_SPRITE_X) = sx; GI(G_SPRITE_Y) = sy; GI(G_SPRITE_START) = ss; GP(G_BACKBUF) = bb;
    m->nrun = 0;
    for (y = -MASK_M; y < MASK_H; y++) {          /* relative to sprite_x, sprite_y, both ways */
        BYTE *row = g_scr + (size_t)(64 + y) * g_stride + 64;
        for (x = -MASK_M; x < MASK_W; x++) {
            if (row[x] != 0xFF) continue;
            {
                int x0 = x;
                while (x < MASK_W && row[x] == 0xFF) x++;
                if (m->nrun < MASK_H * 4) { m->run[m->nrun][0] = (short)y; m->run[m->nrun][1] = (short)x0; m->run[m->nrun][2] = (short)x; m->nrun++; }
            }
        }
        memset(row - MASK_M - 8, 0, MASK_M + MASK_W + 16);
    }
    /* the "left" blitters draw the diamond's right part with its straight edge at sprite_x */
    m->ox = 0;
    if (P->kind == K_DIAL) {
        int r, mw = 0;
        for (r = 0; r < m->nrun; r++) if (m->run[r][2] - m->run[r][1] > mw) mw = m->run[r][2] - m->run[r][1];
        m->ox = g_dia_w[P->zoom] - mw;
    }
    m->done = 1;
#ifdef C2HD_TEST
    {
        int r, x0 = 999, y0 = 999, x1 = -999, y1 = -999, px = 0;
        for (r = 0; r < m->nrun; r++) {
            if (m->run[r][0] < y0) y0 = m->run[r][0];
            if (m->run[r][0] > y1) y1 = m->run[r][0];
            if (m->run[r][1] < x0) x0 = m->run[r][1];
            if (m->run[r][2] > x1) x1 = m->run[r][2];
            px += m->run[r][2] - m->run[r][1];
        }
        g_log("hd sprites: mask zoom %d kind %d style %d: x %d..%d y %d..%d, %d px in %d runs", P->zoom, kind, st, x0, x1, y0, y1, px, m->nrun);
        if (kind) {
            char t[1200]; int o = 0;
            for (r = 0; r < m->nrun && o < 1100; r++) o += _snprintf(t + o, sizeof t - o, " %d:%d-%d", m->run[r][0], m->run[r][1], m->run[r][2]);
            g_log("hd sprites:   runs%s", t);
        }
    }
#endif
    return m;
}

/* the index of the diamond that starts at byte st of a bank (0 .. count-1), or -1 */
static int dia_index(const BYTE *bank, int st, int z)
{
    int n = bank[2] | bank[3] << 8, lo = 0, hi, i;
    if (n <= 0 || n > NSPR) return -1;
    hi = n - 1;
    while (lo <= hi) {          /* the starts rise with the index */
        int o, s;
        i = (lo + hi) / 2;
        o = 8 + i * 16;
        s = bank[o + 4] | bank[o + 5] << 8 | bank[o + 6] << 16;
        if (s == st) {
            int w = bank[o] | bank[o + 1] << 8, h = bank[o + 2] | bank[o + 3] << 8;
            return w == g_dia_w[z] && h == g_dia_h[z] ? i : -1;
        }
        if (s < st) lo = i + 1; else hi = i - 1;
    }
    return -1;
}

static void rec_diamond(const Prim *P, BYTE *bank, int style)
{
    const Mask *m = dia_mask(P, style);
    int sx = GI(G_SPRITE_X), sy = GI(G_SPRITE_Y), z = P->zoom, idx = -1, r, sh = z == GB(G_ZOOM) ? bank_sheet(bank) : -1;
    Op *op = new_op();
    DWORD k;
    if (!op) return;
    k = g_ff + (DWORD)(op - g_ops);
    if (sh >= 0 && is_tile_sheet(sh)) idx = dia_index(bank, GI(G_SPRITE_START), z);
    if (sh == S_B1C && idx >= 62 && idx <= 70) sh = ind_sheet(idx);
    op->kind = idx >= 0 && has_art(sh, idx) ? OP_TILE : OP_NH;
    op->sheet = (BYTE)sh;
    op->zoom = (BYTE)z; op->idx = (short)idx;
    op->x = sx - m->ox; op->y = sy; op->w = g_dia_w[z]; op->h = g_dia_h[z];
    g_stat_ops[op->kind]++;
    for (r = 0; r < m->nrun; r++) {
        int y = sy + m->run[r][0], x0 = sx + m->run[r][1], x1 = sx + m->run[r][2], x;
        size_t q;
        if (y < 0 || y >= BUF_H) continue;
        if (x0 < 0) x0 = 0;
        if (x1 > g_stride) x1 = g_stride;
        if (x0 >= x1) continue;
        q = (size_t)y * g_stride;
        if (op->kind == OP_TILE) for (x = x0; x < x1; x++) { g_tile[q + x] = k; g_own[q + x] = k; }
        else for (x = x0; x < x1; x++) { g_lastnh[q + x] = k; g_own[q + x] = k; }
        grow_box(x0, y, x1, y + 1);
        if (x0 < g_tx0) g_tx0 = x0;
        if (x1 > g_tx1) g_tx1 = x1;
        if (y < g_ty0) g_ty0 = y;
        if (y >= g_ty1) g_ty1 = y + 1;
    }
    g_pend_m = m; g_pend_x = sx; g_pend_y = sy;
}

static void rec_sprite(const Prim *P, BYTE *bank)
{
    int sx = GI(G_SPRITE_X), sy = GI(G_SPRITE_Y), st = GI(G_SPRITE_START), ylen = GI(G_Y_LENGTH);
    int xlen = P->kind == K_SPR ? GI(G_SPRITE_W) : GI(G_X_LENGTH), skip = P->kind == K_SPR ? 0 : GI(G_X_OFSET);
    int z = GB(G_ZOOM), sh = bank_sheet(bank), man = -1, x, y, ux = sx, uy = sy, W = 0, H = 0;
    DWORD k;
    const BYTE *src;
    BYTE *under = NULL, *flag = NULL;
    Op *op;
    if (!bank || xlen <= 0 || xlen > 640 || ylen <= 0 || ylen > 480 || skip < 0 || skip > 640) return;
    if ((op = new_op()) == NULL) return;
    k = g_ff + (DWORD)(op - g_ops);
    src = bank + st;
    /* a person or a building-top effect: sprite_image_no agrees with what is drawn */
    if (sh == S_MEN || sh == S_TOP) {
        int i = GI(G_IMAGE_NO), n = bank[2] | bank[3] << 8;
        if (i >= 0 && i < n && i < NSPR) {
            int o = 8 + i * 16, s0 = bank[o + 4] | bank[o + 5] << 8 | bank[o + 6] << 16, d = st - s0;
            W = bank[o] | bank[o + 1] << 8; H = bank[o + 2] | bank[o + 3] << 8;
            if (W > 0 && H > 0 && d >= 0 && d < W * H && xlen + skip == W &&
                d % W + xlen <= W && d / W + ylen <= H && has_art(sh, i)) {
                man = i; ux = sx - d % W; uy = sy - d / W;
            }
        }
    }
    op->kind = man >= 0 ? OP_MAN : OP_NH;
    op->zoom = (BYTE)z; op->idx = (short)man; op->sheet = (BYTE)(man >= 0 ? sh : 0);
    if (sh == S_TOP && man >= 9 && man <= 32 && g_nind) {
        int off = GI(G_PM_SHOWN);
        if (off >= 0 && off < 80 * 80 * 20 && GB(G_CITY_MAP + off) == 0xFA && ind_sheet(62) != S_B1C) op->hide = 1;
    }
    g_stat_ops[op->kind]++;
    if (man >= 0) {
        int p = pool_alloc(2 * xlen * ylen);
        if (p < 0) { op->kind = OP_NH; man = -1; }
        else {
            op = &g_ops[g_nops - 1];
            op->x = ux; op->y = uy; op->w = W; op->h = H;
            op->rx = sx; op->ry = sy; op->rw = xlen; op->rh = ylen; op->pool = p;
            /* a clipped side is cut where the game cut it; an unclipped one ends at the box */
            op->cx0 = sx > ux ? sx : -100000; op->cy0 = sy > uy ? sy : -100000;
            op->cx1 = sx + xlen < ux + W ? sx + xlen : 100000; op->cy1 = sy + ylen < uy + H ? sy + ylen : 100000;
            under = g_pool + p; flag = under + xlen * ylen;
        }
    }
    for (y = 0; y < ylen; y++) {
        int yy = sy + y;
        const BYTE *s = src + (size_t)y * (xlen + skip);
        size_t q = (size_t)yy * g_stride;
        for (x = 0; x < xlen; x++) {
            int xx = sx + x;
            if (yy < 0 || yy >= BUF_H || xx < 0 || xx >= g_stride) { if (flag) flag[y * xlen + x] = 0; continue; }
            if (man >= 0) {
                DWORD prev = g_own[q + xx];
                BYTE fl = 0;
                if (s[x]) {
                    g_kb[q + xx] = s[x];
                    fl = 1;
                    if (prev >= g_ff && prev < k && g_ops[prev - g_ff].kind != OP_NH) fl |= 2;
                    g_own[q + xx] = k;
                }
                flag[y * xlen + x] = fl;
            } else if (s[x]) {
                g_lastnh[q + xx] = k; g_own[q + xx] = k; g_kb[q + xx] = s[x];
            }
        }
    }
    if (man >= 0) {   /* what the person is drawn over, before the game draws it */
        const BYTE *F = GP(G_BACKBUF);
        for (y = 0; y < ylen; y++)
            for (x = 0; x < xlen; x++) {
                int yy = sy + y, xx = sx + x;
                under[y * xlen + x] = yy >= 0 && yy < BUF_H && xx >= 0 && xx < g_stride ? F[(size_t)yy * g_stride + xx] : 0;
            }
    }
    grow_box(sx, sy, sx + xlen, sy + ylen);
}

/* the whole hat of sprite i of a bank as the game draws it (zoom z): its plain hat blitter, run once
 * on the scratch buffer.  HAT_W x HAT_H, the sprite's sprite_x, sprite_y at (HAT_X, HAT_Y). */
static const int g_dia_bytes[3] = { 900, 196, 36 };
static const BYTE *hat_px(const BYTE *bank, int s, int i, int z)
{
    static const DWORD fn[3][3] = { { 0x48ED28, 0x492058, 0x492E5C }, { 0x46A263, 0x46AF13, 0x46B2DF }, { 0x4B0CEC, 0x4B1014, 0x4B1130 } };
    Hat *H = &g_hat[z][s][i];
    const BYTE *h = bank + 8 + i * 16;
    int kind = h[12], yl = h[13], n, sx, sy, hs, ol, y;
    BYTE *bb;
    if (H->done) return H->px;
    H->done = 1;
    if (kind < 2 || kind > 4 || !yl || yl > HAT_Y - 8) return NULL;
    for (n = 0; n < NPRIM && g_prim[n].addr != fn[z][kind - 2]; n++) { }
    if (n == NPRIM || (H->px = (BYTE *)calloc(HAT_W, HAT_H)) == NULL) return NULL;
    sx = GI(G_SPRITE_X); sy = GI(G_SPRITE_Y); hs = GI(G_HAT_START); ol = GI(G_Y_LENGTH); bb = GP(G_BACKBUF);
    GI(G_SPRITE_X) = 64; GI(G_SPRITE_Y) = 256; GI(G_Y_LENGTH) = yl; GP(G_BACKBUF) = g_scr;
    GI(G_HAT_START) = (h[4] | h[5] << 8 | h[6] << 16) + g_dia_bytes[z];
    g_prim[n].fn((BYTE *)bank, 250, 0);   /* a = the rows free above sprite_y (the view clip) */
    GI(G_SPRITE_X) = sx; GI(G_SPRITE_Y) = sy; GI(G_HAT_START) = hs; GI(G_Y_LENGTH) = ol; GP(G_BACKBUF) = bb;
    for (y = 0; y < HAT_H; y++) {
        BYTE *row = g_scr + (ptrdiff_t)(256 - HAT_Y + y) * g_stride + 64 - HAT_X;
        memcpy(H->px + (size_t)y * HAT_W, row, HAT_W);
        memset(row, 0, HAT_W);
    }
    return H->px;
}

/* the sprite whose hat data the hat pointer is in, or -1 */
static int hat_index(const BYTE *bank, int hs)
{
    int n = bank[2] | bank[3] << 8, i, best = -1;
    if (n > NSPR) return -1;
    for (i = 0; i < n; i++) {
        const BYTE *h = bank + 8 + i * 16;
        if ((h[4] | h[5] << 8 | h[6] << 16) <= hs) best = i; else break;
    }
    return best;
}

/* hats and roofs skip index 0: run the blitter into the zeroed scratch, every non-zero byte is its */
static void rec_scratch(const Prim *P, BYTE *bank, int a, int b)
{
    int sx = GI(G_SPRITE_X), sy = GI(G_SPRITE_Y), z = P->zoom, yl = GI(G_Y_LENGTH);
    int x0, x1, y0, y1, x, y, hi = -1, pool = -1, hx = 0, hy = sy, bw = 0, bh = 0, t, sh = -1;
    int fx = 1 << 20, fy = 1 << 20, lx = -(1 << 20), ly = -(1 << 20), drawn = 0;
    BYTE *bb = GP(G_BACKBUF);
    const BYTE *hat = NULL;
    Op *op;
    DWORD k;
    if (z == GB(G_ZOOM) && (sh = bank_sheet(bank)) >= 0 && is_tile_sheet(sh)) {
        int hs = GI(G_HAT_START);
        hi = hat_index(bank, hs);
        if (hi >= 0 && has_orig(sh, hi) && hat_px(g_pl8[sh], sh, hi, 0))
            hat = z ? hat_px(bank, sh, hi, z) : g_hat[0][sh][hi].px;
        if (hat && P->kind == K_ROOF) {
            /* a building below the view: only its rows above the view's end are drawn, sprite_y is that
             * end - 1 and the hat pointer is moved on by the rows left out */
            static const int full[3] = { 58, 26, 10 }, half[3] = { 30, 14, 6 };
            const BYTE *h = bank + 8 + hi * 16;
            hy = sy + 1 + (hs - (h[4] | h[5] << 8 | h[6] << 16) - g_dia_bytes[z]) / (h[12] == 2 ? full[z] : half[z]);
        }
    }
    if ((op = new_op()) == NULL) return;
    k = g_ff + (DWORD)(op - g_ops);
    op->kind = OP_NH; op->idx = -1;
    g_stat_ops[OP_NH]++; g_stat_hat++;
    if (yl < 0) yl = 0;
    if (yl > 255) yl = 255;
    x0 = sx - 8; x1 = sx + g_pitch[z] + 8;
    y0 = sy - yl - 3 * g_dia_h[z] - 16; y1 = sy + g_dia_h[z] + 8;
    if (y0 < -PAD + 2 || y1 > BUF_H + PAD - 2 || x0 < -g_stride || x1 > 2 * g_stride) return;   /* not a city draw */
    GP(G_BACKBUF) = g_scr;
    P->fn(bank, a, b);
    GP(G_BACKBUF) = bb;
    for (y = y0; y < y1; y++) {
        const BYTE *row = g_scr + (ptrdiff_t)y * g_stride;
        for (x = x0; x < x1; x++)
            if (row[x]) { drawn++; if (x < fx) fx = x; if (x > lx) lx = x; if (y < fy) fy = y; if (y > ly) ly = y; }
    }
    if (!drawn) return;
    x0 = fx; x1 = lx + 1; y0 = fy; y1 = ly + 1;
    if (hat) {
        /* where this (perhaps clipped) call put the hat: the place where every pixel it drew is the
         * hat's own.  The edge blitters draw a half with its straight side at sprite_x. */
        int ok = 0, seam = g_pitch[z] / 2;
        for (t = 0; t < 2 && !ok; t++) {
            hx = sx - (t ? g_pitch[z] / 2 : 0); ok = 1;
            for (y = y0; y < y1 && ok; y++) {
                const BYTE *row = g_scr + (ptrdiff_t)y * g_stride;
                for (x = x0; x < x1; x++) {
                    int u = x - hx + HAT_X, v = y - hy + HAT_Y;
                    if (!row[x]) continue;
                    /* (a right half cut off by the view's end: the game takes the two columns at the
                     * joint from the wrong bytes) */
                    if (P->kind == K_ROOF && u - HAT_X >= seam - 2 && u - HAT_X < seam) continue;
                    if (u < 0 || v < 0 || u >= HAT_W || v >= HAT_H || hat[(size_t)v * HAT_W + u] != row[x]) { ok = 0; break; }
                }
            }
        }
        if (ok) {
            bw = x1 - x0; bh = y1 - y0;
            pool = pool_alloc(2 * bw * bh);
            g_stat_hathd++;
        } else {
            g_stat_hatmiss++;
#ifdef C2HD_TEST
            if (g_stat_hatmiss <= 40)
                g_log("hd sprites: hat miss %08lX sheet %d idx %d sx %d sy %d hy %d yl %d a %d b %d: drew x %d..%d y %d..%d; kind %d yl %d", P->addr, sh, hi, sx, sy, hy, yl, a, b,
                      fx - sx, lx - sx, fy - sy, ly - sy, bank[8 + hi * 16 + 12], bank[8 + hi * 16 + 13]);
#endif
        }
        if (pool >= 0) {
            BYTE *under = g_pool + pool, *flag = under + bw * bh;
            memset(under, 0, 2 * (size_t)bw * bh);
            g_stat_ops[OP_NH]--;
            op->kind = OP_HAT; op->sheet = (BYTE)(sh == S_B1C && hi >= 62 && hi <= 70 ? ind_sheet(hi) : sh); op->zoom = (BYTE)z; op->idx = (short)hi;
            op->x = hx; op->y = hy; op->w = g_dia_w[z]; op->h = g_dia_h[z];
            op->rx = x0; op->ry = y0; op->rw = bw; op->rh = bh; op->pool = pool;
            for (y = y0; y < y1; y++) {
                BYTE *row = g_scr + (ptrdiff_t)y * g_stride;
                for (x = x0; x < x1; x++) {
                    if (row[x] && y >= 0 && y < BUF_H && x >= 0 && x < g_stride) {
                        size_t q = (size_t)y * g_stride + x;
                        int j = (y - y0) * bw + (x - x0);
                        DWORD prev = g_own[q];
                        under[j] = bb[q];
                        flag[j] = 1;
                        if (prev >= g_ff && prev < k && g_ops[prev - g_ff].kind != OP_NH) flag[j] |= 2;
                        g_own[q] = k; g_kb[q] = row[x];
                    }
                    row[x] = 0;
                }
            }
            return;
        }
    }
    for (y = y0; y < y1; y++) {
        BYTE *row = g_scr + (ptrdiff_t)y * g_stride;
        for (x = x0; x < x1; x++) {
            if (row[x] && y >= 0 && y < BUF_H && x >= 0 && x < g_stride) {
                size_t q = (size_t)y * g_stride + x;
                g_lastnh[q] = k; g_own[q] = k; g_kb[q] = row[x];
            }
            row[x] = 0;
        }
    }
    grow_box(x0 < 0 ? 0 : x0, y0 < 0 ? 0 : y0, x1, y1);
}

static void on_prim(int n, BYTE *bank, int a, int b)
{
    const Prim *P = &g_prim[n];
    if (g_rec && GP(G_BACKBUF) == g_fbits) {
        switch (P->kind) {
        case K_DIA: case K_DIAL: case K_DIAR: rec_diamond(P, bank, P->kind == K_DIA ? a : 0); break;
        case K_SPR: case K_SPRL: case K_SPRR: rec_sprite(P, bank); break;
        default: rec_scratch(P, bank, a, b); break;
        }
    }
    P->fn(bank, a, b);
    if (g_pend_m) {   /* what the diamond drew */
        const Mask *m = g_pend_m;
        const BYTE *F = GP(G_BACKBUF);
        int r;
        g_pend_m = NULL;
        for (r = 0; r < m->nrun; r++) {
            int y = g_pend_y + m->run[r][0], x0 = g_pend_x + m->run[r][1], x1 = g_pend_x + m->run[r][2];
            if (y < 0 || y >= BUF_H) continue;
            if (x0 < 0) x0 = 0;
            if (x1 > g_stride) x1 = g_stride;
            if (x0 < x1) memcpy(g_kb + (size_t)y * g_stride + x0, F + (size_t)y * g_stride + x0, x1 - x0);
        }
    }
}

#define HK(n) static void __cdecl hk##n(BYTE *bank, int a, int b) { on_prim(n, bank, a, b); }
HK(0) HK(1) HK(2) HK(3) HK(4) HK(5) HK(6) HK(7) HK(8) HK(9) HK(10) HK(11) HK(12) HK(13) HK(14) HK(15)
HK(16) HK(17) HK(18) HK(19) HK(20) HK(21) HK(22) HK(23) HK(24) HK(25) HK(26) HK(27) HK(28) HK(29)
HK(30) HK(31) HK(32) HK(33) HK(34) HK(35) HK(36) HK(37) HK(38) HK(39) HK(40) HK(41)
static void (__cdecl *const g_hk[])(BYTE *, int, int) = {
    hk0, hk1, hk2, hk3, hk4, hk5, hk6, hk7, hk8, hk9, hk10, hk11, hk12, hk13, hk14, hk15, hk16, hk17, hk18, hk19,
    hk20, hk21, hk22, hk23, hk24, hk25, hk26, hk27, hk28, hk29, hk30, hk31, hk32, hk33, hk34, hk35, hk36, hk37,
    hk38, hk39, hk40, hk41 };

/* ---- the frame ---------------------------------------------------------------------------------- */
static void frame_begin(void)
{
#ifdef C2HD_TEST
    {   int f, any = 0;
        for (f = 0; f < NIST; f++) any |= g_tw[f];
        if (any) { g_twfr++; for (f = 0; f < NIST; f++) { g_twsum[f] += g_tw[f]; if (g_tw[f] > g_twmax[f]) g_twmax[f] = g_tw[f]; g_tw[f] = 0; } }
    }
#endif
    g_rec = 0;
    g_valid = 0;
    if (!g_art_loaded) load_art();
    if (!g_enabled) return;
    if (GB(G_MAP_MODE) == 0) zm_frame();
    if (GB(G_MAP_MODE) != 0 || GB(G_ZOOM) > 2 || !GP(G_BACKBUF) || !arrays_for(GI(G_STRIDE))) return;
    if (g_next > 0xF0000000u) {
        memset(g_lastnh, 0, (size_t)g_stride * BUF_H * 4); memset(g_own, 0, (size_t)g_stride * BUF_H * 4);
        memset(g_tile, 0, (size_t)g_stride * BUF_H * 4); g_next = 1;
    }
    g_ff = g_next;
    g_nops = 0; g_npool = 0; g_grey = 0;
    g_fbits = GP(G_BACKBUF); g_fstride = g_stride; g_fzoom = GB(G_ZOOM);
    g_fpx = GI(G_PM_X); g_fpy = GI(G_PM_Y); g_fcols = GI(0x558390); g_frows = GI(0x54CC30);
    g_vx0 = g_vy0 = g_tx0 = g_ty0 = 1 << 30; g_vx1 = g_vy1 = g_tx1 = g_ty1 = -(1 << 30);
    g_rec = 1;
}

static int g_top0;          /* the first op of the top pass */

/* Our industry pictures rise above squares the game draws no top for (the yard in front): a hat of our own
 * for each such square, to go in the game's order of tops by where it stands.  Returns how many. */
static int ind_hats(void)
{
    int i, j, n0 = g_nops, nh = 0;
    for (i = 0; i < n0; i++) {
        Op *t = &g_ops[i], *h;
        int x, y, z, sh, idx, have = 0;
        if (t->kind != OP_TILE || t->sheet < S_IND || !hd_has(F_HAT, t->sheet, t->idx)) continue;
        for (j = g_top0; j < n0 && !have; j++) {
            const Op *o = &g_ops[j];
            have = o->kind == OP_HAT && o->sheet == t->sheet && o->idx == t->idx && abs(o->x - t->x) <= 2 && abs(o->y - t->y) <= 2;
        }
        if (have) continue;
        x = t->x; y = t->y; z = t->zoom; sh = t->sheet; idx = t->idx;
        if ((h = new_op()) == NULL) break;
        h->kind = OP_HAT; h->sheet = (BYTE)sh; h->idx = (short)idx; h->zoom = (BYTE)z;
        h->x = x; h->y = y; h->w = g_dia_w[z]; h->h = g_dia_h[z];
        nh++;
    }
    return nh;
}

static void frame_end(void)
{
    int y;
    if (!g_rec) return;
    g_rec = 0;
    if (g_vx0 < 0) g_vx0 = 0;
    if (g_vy0 < 0) g_vy0 = 0;
    if (g_vx1 > g_stride) g_vx1 = g_stride;
    if (g_vy1 > BUF_H) g_vy1 = BUF_H;
    g_next = g_ff + (DWORD)g_nops + 1;
    if (g_vx0 >= g_vx1 || g_vy0 >= g_vy1) return;
    {   /* a pixel not holding the byte of its last recorded draw was drawn by code we do not
         * follow: it counts as drawn after everything (the re-draw leaves it alone) */
        DWORD top = g_ff + (DWORD)g_nops;
        int x;
        g_stat_foreign = 0;
        /* beyond the map's edge the game paints nothing: take away what is left there, so that what it
         * draws after us (the "Game Paused" sign) is seen to be new and not blacked out */
        if (zm_on())
            for (y = g_vy0; y < g_vy1; y++) {
                BYTE *F = (BYTE *)g_fbits + (size_t)y * g_stride;
                const DWORD *O = g_own + (size_t)y * g_stride;
                for (x = g_vx0; x < g_vx1; x++) if (O[x] < g_ff) F[x] = 0;
            }
        for (y = g_vy0; y < g_vy1; y++) {
            size_t q = (size_t)y * g_stride;
            const BYTE *F = g_fbits + q, *K = g_kb + q;
            DWORD *L = g_lastnh + q;
            const DWORD *O = g_own + q;
            for (x = g_vx0; x < g_vx1; x++)
                if (O[x] >= g_ff && F[x] != K[x]) { L[x] = top; g_stat_foreign++; }
        }
    }
    for (y = g_vy0; y < g_vy1; y++)
        memcpy(g_fc + (size_t)y * g_stride + g_vx0, g_fbits + (size_t)y * g_stride + g_vx0, g_vx1 - g_vx0);
    /* each tile's four neighbours on the lattice: the tile drawn last at the neighbour's centre, if
     * its box sits exactly half a pitch across and down / up.  And the list of what lies over tiles. */
    {
        int i, d;
        DWORD fl = g_ff + (DWORD)g_nops;
        static int pend[1024];             /* people on buildings waiting for the hat of their tile */
        int np = 0, e, n0 = g_nops, nsyn = g_nind && g_top0 <= n0 ? ind_hats() : 0, sy = 0;
        g_nspr = 0;
        if (g_capspr < g_nops) {
            int *t = (int *)realloc(g_spr, (size_t)(g_nops + 4096) * sizeof *t);
            if (t) { g_spr = t; g_capspr = g_nops + 4096; }
        }
        for (i = 0; i < n0; i++) {
            Op *op = &g_ops[i];
            int hx = g_pitch[op->zoom] / 2, hy = g_pitch[op->zoom] / 4;
            /* our hats go in before the first top of the game that stands further down (or level, to the right) */
            if (op->kind == OP_HAT)
                while (sy < nsyn && g_nspr < g_capspr) {
                    Op *h = &g_ops[n0 + sy];
                    if (h->y > op->y || (h->y == op->y && h->x > op->x)) break;
                    h->kref = i + 1; g_spr[g_nspr++] = n0 + sy++;
                }
            if ((op->kind == OP_MAN || op->kind == OP_HAT) && g_nspr < g_capspr) {
                if (op->kind == OP_MAN && op->late && np < 1024) { pend[np++] = i; continue; }
                g_spr[g_nspr++] = i;
                if (op->kind == OP_HAT)
                    for (e = 0; e < np; e++) {
                        const Op *m = &g_ops[pend[e]];
                        if (m->nb[2] != op->sheet || m->nb[3] != op->idx || abs(m->nb[0] - op->x) > 2 || abs(m->nb[1] - op->y) > 2) continue;
                        if (g_nspr < g_capspr) g_spr[g_nspr++] = pend[e];
                        np--;
                        memmove(pend + e, pend + e + 1, (size_t)(np - e) * sizeof *pend);
                        e--;
                    }
            }
            if (op->kind != OP_TILE) continue;
            for (d = 0; d < 4; d++) {
                int ex = d & 1 ? hx : -hx, ey = d & 2 ? hy : -hy;
                int bx = op->x + op->w / 2 + ex, by = op->y + op->h / 2 + ey;
                DWORD k;
                const Op *nb;
                op->nb[d] = -1;
                if (bx < 0 || by < 0 || bx >= g_stride || by >= BUF_H) continue;
                k = g_tile[(size_t)by * g_stride + bx];
                if (k < g_ff || k >= fl) continue;
                nb = &g_ops[k - g_ff];
                if (nb->kind == OP_TILE && nb->zoom == op->zoom && nb->x == op->x + ex && nb->y == op->y + ey)
                    op->nb[d] = (int)(k - g_ff);
            }
        }
        for (; sy < nsyn && g_nspr < g_capspr; sy++) { g_ops[n0 + sy].kref = n0; g_spr[g_nspr++] = n0 + sy; }
        for (e = 0; e < np && g_nspr < g_capspr; e++) g_spr[g_nspr++] = pend[e];   /* (their hat was not drawn) */
    }
    g_valid = 1;
    g_stat_frames++;
}

/* a person (crowd.c) into our list only, at this place in the order, with nothing under him to restore
 * (rw = rh = 0); foot at x, y.  0 = no room */
static Op *add_man(const BYTE *bank, int z, const CrowdMan *m, int x, int y)
{
    const BYTE *h = bank + 8 + m->image * 16;
    int w = h[0] | h[1] << 8, t = h[2] | h[3] << 8;
    int sh = m->own ? S_PEO : S_MEN, pic = m->own ? m->own - 1 : m->image;
    Op *op;
    if (m->image >= (bank[2] | bank[3] << 8) || w <= 0 || t <= 0 || w > 64 || t > 64 || !has_art(sh, pic)) return NULL;
    if ((op = new_op()) == NULL) return NULL;
    op->kind = OP_MAN; op->zoom = (BYTE)z; op->sheet = (BYTE)sh; op->idx = (short)pic;
    op->x = x - (w >> 1); op->y = y - t; op->w = w; op->h = t;
    op->cx0 = op->cy0 = -100000; op->cx1 = op->cy1 = 100000;
    op->trans = (BYTE)m->trans;
    return op;
}

/* the game's walkers of this square, drawn just now as ops first .. g_nops-1: some as our persons */
static void walker_looks(int first)
{
    const volatile BYTE *cell = (const volatile BYTE *)(ULONG_PTR)(G_CITY_MAP + GI(G_PM_SHOWN));
    int w[2], i, used = 0, j;
    w[0] = cell[7]; w[1] = cell[8];
    for (i = first; i < g_nops; i++) {
        Op *op = &g_ops[i];
        if (op->kind != OP_MAN || op->sheet != S_MEN) continue;
        for (j = 0; j < 2; j++) {
            int own;
            if (!w[j] || used & 1 << j || *(volatile short *)(ULONG_PTR)(G_WALKERS + w[j] * 58 + 0x34) != op->idx) continue;
            used |= 1 << j;
            if ((own = crowd_walker_look(w[j], op->idx)) != 0 && has_art(S_PEO, own - 1)) { op->sheet = S_PEO; op->idx = (short)(own - 1); }
            break;
        }
    }
}

/* people standing about on the building this square is part of: at the spots of its picture */
static void bustle(const BYTE *bank, int z, int x, int y)
{
    const Op *t;
    DWORD k;
    int i, j, cx, cy, hat, sh, fil = -1;
    const BYTE *hh;
    if (x < 0 || y < 0 || x >= g_stride || y >= BUF_H) return;
    k = g_tile[(size_t)y * g_stride + x];
    if (k < g_ff || k >= g_ff + (DWORD)g_nops) return;
    t = &g_ops[k - g_ff];
    if (t->kind != OP_TILE || t->sheet >= NSHEET || t->idx < 0 || t->idx >= NSPR) return;
    sh = t->sheet;
    if (sh >= S_IND) {          /* an industry: its people go by how full it is, though the picture may be a lower fill's */
        int ty, f;
        if (!ind_here(&ty, &f)) return;
        sh = S_IND + ty * NIST + f; fil = f;
    }
    if (!g_spotn[sh][t->idx]) return;
    cx = t->x + t->w / 2; cy = t->y + t->h / 2;
    if (abs(cx - x) > 3 || abs(cy - y) > 3) return;                 /* another square's diamond */
    hh = g_pl8[t->sheet] ? g_pl8[t->sheet] + 8 + t->idx * 16 : NULL;
    hat = hh && hh[12] >= 2 && hh[12] <= 4 && hh[13];
    for (i = g_spot0[sh][t->idx]; i < g_spot0[sh][t->idx] + g_spotn[sh][t->idx]; i++) {
        const Spot *sp = &g_spot[i];
        int n = crowd_bustle_n(sp->n);
        unsigned seed = (unsigned)GI(G_PM_SHOWN) * 131u + (unsigned)i * 7919u;
        for (j = 0; j < n; j++) {
            CrowdMan m;
            Op *op;
            if (!crowd_idle(seed, j, sp->r / 4, sp->stay0, sp->stay1, sp->away, &m)) continue;
            /* spot and stroll in zoom-0 pixels (the picture is 4 x), then to this zoom's diamond */
            op = add_man(bank, z, &m, cx + (sp->dx + 4 * m.dx) * t->w / 232, cy + (sp->dy + 4 * m.dy) * t->h / 120);
            if (!op) return;
#ifdef C2HD_TEST
            if (fil >= 0) g_tw[fil]++;
#endif
            if (hat) { op->late = 1; op->nb[0] = t->x; op->nb[1] = t->y; op->nb[2] = t->sheet; op->nb[3] = t->idx; }
        }
    }
}

/* place_sprite: the walkers of one square.  Our extra people go in after them. */
static void (__cdecl *real_place)(int);
static void __cdecl hk_place(int edge)
{
    CrowdMan m[12];
    int i, n, z = GB(G_ZOOM), x, y, first = g_nops;
    const BYTE *bank = GP(G_PEOPLE);
    real_place(edge);
    if (!g_rec || z > 2 || GP(G_BACKBUF) != g_fbits || GI(G_OVERLAYS_ON) || GI(G_PM_SHOWN_Y) >= 0xA1 || !bank) return;
    if (bank_sheet(bank) != S_MEN) return;
    if (g_nops > first) walker_looks(first);
    x = GI(G_SPRITE_X) + (edge == 1 ? -2 : edge == 2 ? GI(G_PM_HALF_W) - 2 : GI(G_PM_HALF_W));
    y = GI(G_SPRITE_Y) + GI(G_PM_HALF_H);
    if (g_nspot) bustle(bank, z, x, y);
    n = crowd_at(GI(G_PM_SHOWN), z, m, 12);
    for (i = 0; i < n; i++) if (!add_man(bank, z, &m[i], x + m[i].dx, y + m[i].dy) && g_nops == g_capops) return;
}

static void (__cdecl *real_base)(void);
static void (__cdecl *real_top)(void);
static void __cdecl hk_base(void) { PHASE(1); frame_begin(); PHASE(2); real_base(); PHASE(3); }
static void __cdecl hk_top(void) { PHASE(4); g_top0 = g_nops; real_top(); PHASE(5); frame_end(); PHASE(0); }

/* ---- re-draw ---------------------------------------------------------------------------------- */
static int *g_qx, *g_qy; static int g_qcap;
static int *g_wuv;

int hds_on(void) { return g_enabled; }

static int hds_region_valid(void) { return g_enabled && g_on && g_valid && !g_rec; }
int hds_lost(void) { return g_enabled && g_on && !g_valid && !g_rec; }

int hds_ready(const unsigned char *bits, int stride)
{
    return g_enabled && g_on && g_valid && bits == g_fbits && stride == g_fstride;
}

void hds_toggle(void) { g_on = !g_on; g_log("hd sprites: re-draw %s", g_on ? "on" : "off"); }

void hds_stats(char *buf, int n)
{
    int cr, ce, ct, cw;
    crowd_stats(&cr, &ce, &ct, &cw);
    _snprintf(buf, n, "hd sprites: hats %d (not matched %d); %d frames, ops nh %d tile %d sprites %d, last frame %d ops; composite %.2f ms avg, %d pictures built, "
              "calls %u early %u; view %d,%d-%d,%d; foreign px last frame %d; crowd: %d walkers, %d extra, %d ticks, game memory changed %d times", g_stat_hathd, g_stat_hatmiss, g_stat_frames, g_stat_ops[0], g_stat_ops[1], g_stat_ops[2],
              g_nops, g_stat_ms, g_stat_built, g_dbg[7], g_dbg[6], g_vx0, g_vy0, g_vx1, g_vy1, g_stat_foreign, cr, ce, ct, cw);
#ifdef C2HD_TEST
    {   size_t l = strlen(buf);
        if (g_twfr && l + 120 < (size_t)n)
            _snprintf(buf + l, n - l, "; industry workers a frame (avg/max) by fill: 0 %.1f/%d, 1 %.1f/%d, 2 %.1f/%d, 3 %.1f/%d",
                      g_twsum[0] / (double)g_twfr, g_twmax[0], g_twsum[1] / (double)g_twfr, g_twmax[1], g_twsum[2] / (double)g_twfr, g_twmax[2], g_twsum[3] / (double)g_twfr, g_twmax[3]);
    }
#endif
}

/* premultiplied t over o */
static DWORD blend(DWORD o, DWORD t)
{
    DWORD a = t >> 24, na = 255 - a, r, g, b;
    if (a >= 255) return t & 0xFFFFFF;
    if (!a) return o;
    r = (t >> 16 & 255) + ((o >> 16 & 255) * na + 127) / 255;
    g = (t >> 8 & 255) + ((o >> 8 & 255) * na + 127) / 255;
    b = (t & 255) + ((o & 255) * na + 127) / 255;
    return (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
}

/* one redraw, shared by the threads */
static struct {
    DWORD *out; int ow, oh;
    const int *cx, *cy;
    double P;
    const BYTE *bits; int stride;
    const DWORD *pal; DWORD palsum;
    int black;                               /* smooth zoom: what was not drawn this frame is black */
    double hw, hh, nn;                       /* half a tile, and the edge distance per unit of it */
    Cached *todo[NFORM * NSHEET * NSPR]; int ntodo;
    int wet; Wat wat; int sway;              /* the water's pattern now; sway: 1/256 px per unit of it */
    const int *wu, *wv;                      /* per column / row: the place in the pattern, 1/256 texel */
} R;

static void build_one(int n)
{
    int k = (int)(R.todo[n] - &g_cache[0][0][0]);
    build(R.todo[n], k / (NSHEET * NSPR), k / NSPR % NSHEET, k % NSPR, R.P, R.pal, R.palsum);
}

static double g_grey;      /* > 0: the frame is shown in grey, this bright (regrey) */
static BYTE g_greypal[256];
static DWORD g_gpal[256];
static double luma(DWORD p) { return 0.299 * (p >> 16 & 255) + 0.587 * (p >> 8 & 255) + 0.114 * (p & 255); }

static DWORD mix(DWORD a, DWORD b, int w)      /* a + (b - a) * w / 256, without alpha */
{
    return ((((a & 0xFF00FF) * (256 - w) + (b & 0xFF00FF) * w) >> 8) & 0xFF00FF) |
           ((((a & 0x00FF00) * (256 - w) + (b & 0x00FF00) * w) >> 8) & 0x00FF00);
}

/* the game stops its water while it is paused or in the background (its main loop at 00460C50) */
#define G_PAUSED  0x4E1918   /* byte */
#define G_ACTIVE  0x51BE70   /* int: 1 = the game is the active program */
static int water_still(void)
{
    return *(volatile BYTE *)G_PAUSED != 0 || *(volatile int *)G_ACTIVE != 1 || g_grey > 0;
}
static volatile LONG g_saw_water;     /* the picture on the screen holds water */
/* the water has moved on since it was drawn */
int hds_water_due(void)
{
    return g_saw_water && g_valid && !water_still() && wat_due();
}

/* the water at X, Y: pixel u, v of picture c with colour p gets its ripples, where they have swayed to, and
 * the light ones that wander over them */
static DWORD wat_px(const Cached *c, int u, int v, int X, int Y, DWORD p)
{
    const int n = R.wat.n, tu = R.wu[X], tv = R.wv[Y], x0 = tu >> 8 & (n - 1), y0 = tv >> 8 & (n - 1);
    const DWORD *a = R.wat.t + (size_t)y0 * n, *b = R.wat.t + (size_t)((y0 + 1) & (n - 1)) * n;
    const int x1 = (x0 + 1) & (n - 1);
    const DWORD *a2 = R.wat.t2 + (size_t)y0 * n, *b2 = R.wat.t2 + (b - R.wat.t);
    DWORD t = mix(mix(mix(a[x0], a[x1], tu & 255), mix(b[x0], b[x1], tu & 255), tv & 255),
                  mix(mix(a2[x0], a2[x1], tu & 255), mix(b2[x0], b2[x1], tu & 255), tv & 255), R.wat.f), o = p & 0xFF000000u;
    int A = (int)(t >> 8 & 255) - 128, B = (int)(t >> 16 & 255) - 128, h = (int)(t & 255) - R.wat.mean;
    int su = (u << 8) + A * R.sway, sv = (v << 8) + B * R.sway * 5 / 8, iu, iv, r, s, k;
    const signed char *q;
    if (su < 0) su = 0; else if (su > (c->w - 1) * 256 - 1) su = (c->w - 1) * 256 - 1;
    if (sv < 0) sv = 0; else if (sv > (c->h - 1) * 256 - 1) sv = (c->h - 1) * 256 - 1;
    if (su < 0) su = 0;
    if (sv < 0) sv = 0;
    iu = su >> 8; iv = sv >> 8; su &= 255; sv &= 255;
    q = c->wr + (size_t)iv * c->w + iu;
    if (iu + 1 < c->w && iv + 1 < c->h)
        r = ((q[0] * (256 - su) + q[1] * su) * (256 - sv) + (q[c->w] * (256 - su) + q[c->w + 1] * su) * sv) >> 8;
    else r = q[0] * 256;
    s = (r * 15 / 16 + h * 36 + A * 26) * c->ww[(size_t)v * c->w + u] / 255;      /* 64 * 256 = the whole way from dark to light */
    for (k = 0; k < 3; k++) {
        int y = (int)(p >> (8 * k) & 255) + s * c->dir[k] / 16384;
        o |= (DWORD)(y < 0 ? 0 : y > 255 ? 255 : y) << (8 * k);
    }
    return o;
}
/* pixel u, v of picture c, shown at X, Y */
/* a person's pixel (premultiplied) with 1/8 of the ground's colour amb in it: lit by the same place */
__forceinline static DWORD tint(DWORD p, DWORD amb)
{
    DWORD a = p >> 24, r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
    r = (r * 7 + (amb >> 16 & 255) * a / 255) >> 3; g = (g * 7 + (amb >> 8 & 255) * a / 255) >> 3; b = (b * 7 + (amb & 255) * a / 255) >> 3;
    return a << 24 | r << 16 | g << 8 | b;
}

__forceinline static DWORD pic_px(const Cached *c, int u, int v, int X, int Y)
{
    size_t i = (size_t)v * c->w + u;
    DWORD p = c->px[i];
    if (!c->ww || !c->ww[i] || !R.wet) return p;
    if (!g_saw_water) g_saw_water = 1;
    return wat_px(c, u, v, X, Y, p);
}

static int g_offx0, g_offx1, g_offy0, g_offy1;      /* output pixels the frame's tiles cover */

#define BAND 48
static void band(int n)
{
    int Ya = n * BAND, Yb = Ya + BAND < R.oh ? Ya + BAND : R.oh, ow = R.ow, stride = R.stride, X, Y, i;
    const DWORD ff = g_ff, fl = g_ff + (DWORD)g_nops, *pal = R.pal;
    const double hw = R.hw, hh = R.hh, nn = R.nn;
    /* 1. the ground: the tile wherever it is the newest thing the game drew there, else the game's own
     * enlarged pixel */
    for (Y = Ya; Y < Yb; Y++) {
        const int *ty = R.cy + 3 * Y;
        size_t rq = (size_t)g_qy[Y] * stride;
        const DWORD *tr = g_tile + rq, *lr = g_lastnh + rq;
        const BYTE *fr = R.bits + rq, *cr = g_fc + rq;
        const BYTE *r0 = R.bits + (size_t)ty[0] * stride, *r1 = R.bits + (size_t)ty[1] * stride;
        DWORD *o = R.out + (size_t)Y * ow;
        int off = Y < g_offy0 || Y >= g_offy1;
        for (X = 0; X < ow; X++) {
            int q = g_qx[X], u, v;
            DWORD t = tr[q];
            const Op *op;
            const Cached *c;
            if (off || X < g_offx0 || X >= g_offx1 || t < ff || t >= fl || lr[q] > t || fr[q] != cr[q] || (c = (op = &g_ops[t - ff])->c) == NULL) {
                const int *tx = R.cx + 3 * X;
                DWORD e;
                /* outside the map the game leaves what was there before: black */
                if (off || X < g_offx0 || X >= g_offx1 || (R.black && g_own[rq + q] < ff && fr[q] == cr[q])) { o[X] = 0; continue; }
                e = pal[r0[tx[0]]];
                if (tx[2]) e = mix(e, pal[r0[tx[1]]], tx[2]);
                if (ty[2]) {
                    DWORD d = pal[r1[tx[0]]];
                    if (tx[2]) d = mix(d, pal[r1[tx[1]]], tx[2]);
                    e = mix(e, d, ty[2]);
                }
                o[X] = e;
                continue;
            }
            u = X - op->ox; v = Y - op->oy;
            if (g_smooth) {
                /* the edge is the diamond through the lattice points, not the 1x staircase: near it, or
                 * past it, mix in the neighbour across it */
                double du = u + 0.5 - hw, dv = v + 0.5 - hh;
                double dd = (1 - fabs(du) / hw - fabs(dv) / hh) * nn;
                int nbi = dd < 0.5 ? op->nb[(du > 0) | (dv > 0) << 1] : -1;
                const Op *nb = nbi >= 0 ? &g_ops[nbi] : NULL;
                if (nb && nb->c) {
                    const Cached *b = nb->c;
                    int ub = X - nb->ox, vb = Y - nb->oy;
                    DWORD pa, pb;
                    if (u < 0) u = 0; else if (u >= c->w) u = c->w - 1;
                    if (v < 0) v = 0; else if (v >= c->h) v = c->h - 1;
                    if (ub < 0) ub = 0; else if (ub >= b->w) ub = b->w - 1;
                    if (vb < 0) vb = 0; else if (vb >= b->h) vb = b->h - 1;
                    pa = pic_px(c, u, v, X, Y); pb = pic_px(b, ub, vb, X, Y);
                    o[X] = dd <= -0.5 ? pb & 0xFFFFFF : mix(pb, pa, (int)((dd + 0.5) * 256));
                    continue;
                }
            }
            if (u < 0) u = 0; else if (u >= c->w) u = c->w - 1;
            if (v < 0) v = 0; else if (v >= c->h) v = c->h - 1;
            o[X] = pic_px(c, u, v, X, Y) & 0xFFFFFF;
        }
    }
    /* 2. people, effects and building tops, in the order the game drew them */
    for (i = 0; i < g_nspr; i++) {
        const Op *op = &g_ops[g_spr[i]];
        const Cached *c = op->c;
        DWORD k = ff + (DWORD)(op->kref ? op->kref - 1 : g_spr[i]), amb = 0;
        int Xs, Xe, Ys, Ye, cx0, cy0, cx1, cy1, man;
        if (op->hide) continue;
        if (!c || op->oy >= Yb || op->oy + c->h + (op->kind == OP_MAN ? c->h / 4 + 4 : 0) <= Ya) continue;      /* (a person's shadow reaches below him) */
        if (op->kind == OP_HAT) { cx0 = g_tx0; cy0 = g_ty0; cx1 = g_tx1; cy1 = g_ty1; }
        else { cx0 = op->cx0; cy0 = op->cy0; cx1 = op->cx1; cy1 = op->cy1; }
        man = g_shadow && op->kind == OP_MAN && (op->sheet == S_MEN || op->sheet == S_PEO);
        if (man) {
            /* People stand on the ground: a soft dark patch under the feet, and the figure's own shadow
             * thrown to the lower right (the light of the art comes from the upper left), both faint.
             * Its rows may lie in another band than the figure: each band darkens only its own. */
            int H = c->h, fx = op->ox + c->w / 2, fy = op->oy + c->h - 1, Sx0, Sx1, Sy0, Sy1, n = 0;
            double fade = op->trans ? (256 - op->trans) / 256.0 : 1, erx = c->w * 0.26 * g_pscale + 1, ery = erx * 0.36;
            DWORD sr = 0, sg = 0, sb = 0;
            Sx0 = fx - (int)erx - 1; Sx1 = fx + (int)(H * 0.5) + 2; Sy0 = fy - (int)ery - 1; Sy1 = fy + (int)(H * 0.24) + 2;
            if (Sy0 < Ya) Sy0 = Ya;
            if (Sy1 > Yb) Sy1 = Yb;
            if (Sx0 < 0) Sx0 = 0;
            if (Sx1 > ow) Sx1 = ow;
            for (Y = Sy0; Y < Sy1; Y++) {
                int qy = g_qy[Y];
                size_t rq = (size_t)qy * stride;
                DWORD *o = R.out + (size_t)Y * ow;
                if (qy < cy0 || qy >= cy1) continue;
                for (X = Sx0; X < Sx1; X++) {
                    int qx = g_qx[X];
                    size_t q = rq + qx;
                    double a = 0, dx = (X - fx) / erx, dy = (Y - fy) / ery, e = 1 - dx * dx - dy * dy;
                    DWORD v = o[X];
                    if (qx < cx0 || qx >= cx1 || g_lastnh[q] > k || R.bits[q] != g_fc[q]) continue;
                    if (Y >= fy - 1) {                  /* the thrown shadow: a point t above the feet lands here */
                        double t = (Y - fy + 1.5) / 0.22;
                        int sv = (int)(H - 1 - t), su = (int)(X - op->ox - t * 0.5 + 0.5), ix, iy, sum = 0;
                        if (sv >= 1 && sv < H - 1 && su >= 1 && su < c->w - 1) {
                            for (iy = -1; iy <= 1; iy++) for (ix = -1; ix <= 1; ix++) sum += (int)(c->px[(size_t)(sv + iy) * c->w + su + ix] >> 24);
                            a = sum / (9.0 * 255) * 0.42 * (1 - t / H * 0.5);
                        }
                    }
                    if (e > 0) a = 1 - (1 - a) * (1 - 0.55 * sqrt(e));
                    a *= fade;
                    if (a < 0.004) continue;
                    {
                        DWORD m = (DWORD)((1 - a) * 256);
                        o[X] = (v & 0xFF000000) | ((v & 0xFF00FF) * m >> 8 & 0xFF00FF) | ((v & 0xFF00) * m >> 8 & 0xFF00);
                    }
                }
            }
            /* and the ground's colour around the feet, from the game's own frame */
            {
                int lx = op->x + op->w / 2, ly = op->y + op->h, d;
                for (d = -3; d <= 3; d++) {
                    int qx = lx + d * op->w / 6, qy = ly + (d & 1);
                    if (qx >= 0 && qx < stride && qy >= 0 && qy < BUF_H) {
                        DWORD p = pal[g_fc[(size_t)qy * stride + qx]];
                        sr += p >> 16 & 255; sg += p >> 8 & 255; sb += p & 255; n++;
                    }
                }
            }
            amb = n ? (sr / n) << 16 | (sg / n) << 8 | sb / n : 0;
            man = n > 0;
        }
        Xs = op->ox < 0 ? 0 : op->ox; Xe = op->ox + c->w > ow ? ow : op->ox + c->w;
        Ys = op->oy < Ya ? Ya : op->oy; Ye = op->oy + c->h > Yb ? Yb : op->oy + c->h;
        for (Y = Ys; Y < Ye; Y++) {
            int qy = g_qy[Y];
            size_t rq = (size_t)qy * stride;
            const DWORD *tx = c->px + (ptrdiff_t)(Y - op->oy) * c->w - op->ox;
            DWORD *o = R.out + (size_t)Y * ow;
            if (qy < cy0 || qy >= cy1) continue;
            for (X = Xs; X < Xe; X++) {
                int qx = g_qx[X];
                size_t q = rq + qx;
                DWORD v = o[X];
                if (qx < cx0 || qx >= cx1 || g_lastnh[q] > k || R.bits[q] != g_fc[q]) continue;
                if (qx >= op->rx && qx < op->rx + op->rw && qy >= op->ry && qy < op->ry + op->rh) {
                    int j = (qy - op->ry) * op->rw + (qx - op->rx);
                    const BYTE *under = g_pool + op->pool;
                    if ((under[op->rw * op->rh + j] & 3) == 1) v = pal[under[j]];   /* it hid something we cannot draw */
                }
                if (op->trans) {
                    DWORD p = tx[X], a = 256 - op->trans;
                    if (man) p = tint(p, amb);
                    o[X] = blend(v, ((p >> 8 & 0xFF00FF) * a & 0xFF00FF00) | ((p & 0xFF00FF) * a >> 8 & 0xFF00FF));
                } else if (man) o[X] = blend(v, tint(tx[X], amb));
                else o[X] = blend(v, c->ww && tx[X] >> 24 ? pic_px(c, X - op->ox, Y - op->oy, X, Y) : tx[X]);
            }
        }
    }
    if (g_grey > 0) {
        int kr = (int)(0.299 * g_grey * 65536), kg = (int)(0.587 * g_grey * 65536), kb = (int)(0.114 * g_grey * 65536);
        for (Y = Ya; Y < Yb; Y++) {
            DWORD *o = R.out + (size_t)Y * ow;
            for (X = 0; X < ow; X++) {
                DWORD p = o[X];
                int l = ((int)(p >> 16 & 255) * kr + (int)(p >> 8 & 255) * kg + (int)(p & 255) * kb) >> 16;
                o[X] = (DWORD)(l > 255 ? 255 : l) * 0x010101u;
            }
        }
    }
}

/* Behind the Forum the game shows the city in grey: the same frame with every colour index exchanged
 * for a grey one.  Follow it: 1 = that is what happened to the frame. */
static int regrey(const BYTE *bits, int stride, const DWORD *pal)
{
    static int cnt[256][256];
    BYTE map[256];
    int x, y, a, b, same = 0, all = 0, col = 0;
    if (g_grey > 0) return 0;
    memset(cnt, 0, sizeof cnt);
    for (y = g_vy0; y < g_vy1; y++) {
        const BYTE *c = g_fc + (size_t)y * stride, *q = bits + (size_t)y * stride;
        for (x = g_vx0; x < g_vx1; x++) cnt[c[x]][q[x]]++;
    }
    for (a = 0; a < 256; a++) {
        int best = 0, t = 0;
        DWORD p;
        for (b = 0; b < 256; b++) { t += cnt[a][b]; if (cnt[a][b] > cnt[a][best]) best = b; }
        map[a] = (BYTE)(t ? best : a);
        if (!t) continue;
        p = pal[best];
        all += t;
        if (abs((int)(p & 255) - (int)(p >> 8 & 255)) > 24 || abs((int)(p & 255) - (int)(p >> 16 & 255)) > 24) col += t;
        else same += cnt[a][best];
    }
    if (col > all * 0.02) return 0;       /* (a few may: colours new in a frame greyed by hds_grey_apply) */
    if (same < all * 0.75) return 0;      /* (the "Game Paused" sign lies over up to 1/6 of the view) */
    if (!g_fc0) g_fc0 = (BYTE *)malloc((size_t)g_stride * BUF_H);
    if (g_fc0) memcpy(g_fc0, g_fc, (size_t)g_stride * BUF_H);
    for (a = 0; a < 256; a++) g_greypal[a] = map[a];
    for (y = g_vy0; y < g_vy1; y++) {
        BYTE *c = g_fc + (size_t)y * stride;
        for (x = g_vx0; x < g_vx1; x++) c[x] = map[c[x]];
    }
    g_grey = 0.8;      /* the game's greys against its colours' brightness (CITYFIXT.256) */
    return 1;
}

/* the message is gone and the game put the coloured frame back without drawing the city again (it does
 * not while it is paused or in the background): go back to the coloured copy too */
static int grey_undone(const BYTE *bits, int stride)
{
    int x, y, n = 0, ch = 0;
    if (g_grey <= 0 || !g_fc0) return 0;
    for (y = g_vy0 + 3; y < g_vy1; y += 7)
        for (x = g_vx0 + 3; x < g_vx1; x += 7, n++)
            ch += bits[(size_t)y * stride + x] != g_fc0[(size_t)y * stride + x];
    if (ch * 4 > n) return 0;
    memcpy(g_fc, g_fc0, (size_t)g_stride * BUF_H);
    g_grey = 0;
    return 1;
}

/* The game greys a frame once, when the message or the Forum opens.  A frame we have it draw meanwhile is
 * greyed here the same way: hds_grey_table before the drawing, hds_grey_apply after it. */
int hds_grey_table(unsigned char *map)
{
    if (!hds_region_valid() || g_grey <= 0) return 0;
    memcpy(map, g_greypal, 256);
    return 1;
}

void hds_grey_apply(const unsigned char *map)
{
    BYTE *bits = (BYTE *)g_fbits;
    int x, y;
    if (!hds_region_valid()) return;
    for (y = g_vy0; y < g_vy1; y++) {
        BYTE *q = bits + (size_t)y * g_fstride;
        for (x = g_vx0; x < g_vx1; x++) q[x] = map[q[x]];
    }
}

int hds_composite(DWORD *out, int ow, int oh, const int *cx, const int *cy, double F, int Sx, int Sy,
                  const unsigned char *bits, int stride, const DWORD *pal)
{
    int X, Y, i, dw, dd;
    LARGE_INTEGER t0, t1, fq;
    DBG(7, 1);
    if (!hds_ready(bits, stride) || ow <= 0 || oh <= 0) { DBG(6, 1); return 0; }
    PHASE(6);
    {   /* the buffer drew something else since the city passes (another map, a dialog): leave it */
        int n = 0, ch = 0, qy, qx;
        for (qy = g_vy0 + 3; qy < g_vy1; qy += 7)
            for (qx = g_vx0 + 3; qx < g_vx1; qx += 7, n++)
                ch += bits[(size_t)qy * stride + qx] != g_fc[(size_t)qy * stride + qx];
        if (ch * 4 > n && !grey_undone(bits, stride) && !regrey(bits, stride, pal)) { g_valid = 0; DBG(6, 1000000); return 0; }
    }
    QueryPerformanceCounter(&t0);
    R.out = out; R.ow = ow; R.oh = oh; R.cx = cx; R.cy = cy;
    R.P = F * g_pitch[g_fzoom]; R.bits = bits; R.stride = stride; R.pal = pal;
    if (g_grey > 0) {       /* the palette's colours are greys too now; the game's table says which */
        for (i = 0; i < 256; i++) {
            int l = (int)(luma(pal[g_greypal[i]]) / g_grey + 0.5);
            g_gpal[i] = (DWORD)(l > 255 ? 255 : l) * 0x010101u;
        }
        R.pal = pal = g_gpal;
    }
    if (fabs(R.P - floor(R.P + 0.5)) < 1e-6) R.P = floor(R.P + 0.5);
    for (R.palsum = 0, i = 0; i < 256; i++) R.palsum = R.palsum * 31 + pal[i];
    if (!R.palsum) R.palsum = 1;
    if (ow + oh > g_qcap) {
        free(g_qx); g_qcap = (ow + oh) * 2;
        if ((g_qx = (int *)malloc((size_t)g_qcap * 2 * sizeof(int))) == NULL) { g_qcap = 0; return 0; }
        g_wuv = g_qx + g_qcap;
    }
    g_qy = g_qx + ow;
    /* the logical pixel nearest to each output column / row */
    for (X = 0; X < ow; X++) {
        int q = (int)floor((X + 0.5 - Sx) / F - 1);
        g_qx[X] = q < g_tx0 ? g_tx0 : q >= g_tx1 ? g_tx1 - 1 : q;
    }
    for (Y = 0; Y < oh; Y++) {
        int q = (int)floor((Y + 0.5 - Sy) / F);
        g_qy[Y] = q < g_ty0 ? g_ty0 : q >= g_ty1 ? g_ty1 - 1 : q;
    }
    R.black = zm_on();
    g_offx0 = g_offy0 = 0; g_offx1 = ow; g_offy1 = oh;
    if (R.black) {
        g_offx0 = (int)floor((g_tx0 + 1 - 2) * F + Sx); g_offx1 = (int)ceil((g_tx1 + 1 + 2) * F + Sx);
        g_offy0 = (int)floor((g_ty0 - 2) * F + Sy); g_offy1 = (int)ceil((g_ty1 + 2) * F + Sy);
    }
    /* the pictures needed at this size, then where each op's box lands */
    R.ntodo = 0;
    for (i = 0; i < g_nops; i++) {
        Op *op = &g_ops[i];
        Cached *c;
        int form = op->kind == OP_HAT ? F_HAT : F_PIC;
        if (op->kind == OP_NH) continue;
        op->c = c = &g_cache[form][op->sheet][op->idx];
        if (c->P == R.P && (c->pal == 0 || c->pal == R.palsum)) continue;
        c->P = R.P; c->pal = hd_has(form, op->sheet, op->idx) ? 0 : R.palsum;   /* (listed once only) */
        R.todo[R.ntodo++] = c;
    }
    par_for(R.ntodo, build_one);
    dw = (int)floor(R.P + 0.5); dd = (int)floor(R.P / 2 + 0.5);
    R.hw = dw * 0.5; R.hh = dd * 0.5; R.nn = R.hw * R.hh / sqrt(R.hw * R.hw + R.hh * R.hh);
    for (i = 0; i < g_nops; i++) {
        Op *op = &g_ops[i];
        if (op->kind == OP_NH) continue;
        if (!op->c->px) { op->c = NULL; continue; }
        if (op->kind == OP_MAN) {      /* its foot where the game has it */
            op->ox = (int)floor((op->x + op->w * 0.5 + 1) * F + Sx - op->c->w * 0.5 + 0.5);
            op->oy = (int)floor((op->y + op->h) * F + Sy + 0.5) - op->c->h;
        } else {
            op->ox = (int)floor(op->x * F + 0.5) + Sx;
            op->oy = (int)floor(op->y * F + 0.5) + Sy;
            if (op->kind == OP_HAT) op->oy += dd - op->c->h;
        }
    }
    R.wet = g_nwater && wat_now(R.P, water_still(), &R.wat);
    g_saw_water = 0;
    if (R.wet) {       /* the pattern lies on the map: a tile is WAT_TILE texels wide and half as high */
        double q = 256.0 * WAT_TILE / (1 << R.wat.level), per = 256.0 * R.wat.n;
        R.sway = (int)(R.P * 256 * 0.034 / 64 + 0.5);
        for (X = 0; X < ow; X++) g_wuv[X] = (int)fmod((g_fpx + (X + 0.5 - Sx) / R.P) * q + R.wat.du * 256 + per * 64, per);
        for (Y = 0; Y < oh; Y++) g_wuv[ow + Y] = (int)fmod((g_fpy * 0.25 + (Y + 0.5 - Sy) / R.P) * 2 * q + R.wat.dv * 256 + per * 64, per);
        R.wu = g_wuv; R.wv = g_wuv + ow;
    }
    par_for((oh + BAND - 1) / BAND, band);
    QueryPerformanceCounter(&t1); QueryPerformanceFrequency(&fq);
    PHASE(0);
    g_stat_ms = g_stat_ms * 0.95 + 0.05 * (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / fq.QuadPart;
    g_stat_built += R.ntodo;
    return 1;
}

/* the buffer the last recorded frame was drawn in (the game makes its buffers once, at the start) */
unsigned char *hds_frame_bits(void) { return (unsigned char *)g_fbits; }

/* the part of the map the recorded frame holds; 0 = there is no frame */
int hds_region(int *px, int *py, int *cols, int *rows)
{
    *px = g_fpx; *py = g_fpy; *cols = g_fcols; *rows = g_frows;
    return hds_region_valid();
}

void hds_frame(int *zoom, int *px, int *py, int *x0, int *y0, int *x1, int *y1)
{
    *zoom = g_fzoom; *px = g_fpx; *py = g_fpy; *x0 = g_tx0; *y0 = g_ty0; *x1 = g_tx1; *y1 = g_ty1;
}

/* ---- setup ------------------------------------------------------------------------------------- */
static BYTE *g_tramp;
static int g_ntramp;

/* jump from addr to fn; returns a trampoline that runs the first n bytes (which must be `expect`) */
static void *hook_code(DWORD addr, const BYTE *expect, int n, void *fn)
{
    BYTE *p = (BYTE *)(ULONG_PTR)addr, *t;
    DWORD old;
    if (memcmp(p, expect, n)) return NULL;
    if (!g_tramp && (g_tramp = (BYTE *)VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) == NULL) return NULL;
    if (g_ntramp + 16 > 4096) return NULL;
    t = g_tramp + g_ntramp; g_ntramp += 16;
    memcpy(t, p, n);
    t[n] = 0xE9; *(int *)(t + n + 1) = (int)((p + n) - (t + n + 5));
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) return NULL;
    p[0] = 0xE9; *(int *)(p + 1) = (int)((BYTE *)fn - (p + 5));
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    return t;
}

void *hds_hook_code(unsigned long addr, const unsigned char *expect, int n, void *fn) { return hook_code(addr, expect, n, fn); }

static int spot_cmp(const void *a, const void *b)
{
    const int *x = (const int *)a, *y = (const int *)b;
    return x[0] != y[0] ? x[0] - y[0] : x[1] - y[1];
}

/* hd\crowds.txt -> g_spot, grouped by picture */
static void load_spots(void)
{
    char p[MAX_PATH], line[256];
    FILE *f;
    int (*tmp)[3], n = 0, i, bad = 0;
    _snprintf(p, sizeof p, "%scrowds.txt", g_art);
    if ((f = fopen(p, "r")) == NULL) return;
    tmp = (int (*)[3])malloc(NSPOT * sizeof *tmp);
    g_spot = (Spot *)malloc(NSPOT * sizeof *g_spot);
    if (!tmp || !g_spot) { free(tmp); free(g_spot); g_spot = NULL; fclose(f); return; }
    while (fgets(line, sizeof line, f) && n < NSPOT) {
        char sh[32];
        int idx, dx, dy, pe = 1, r = 24, k, s, s0 = 600, s1 = 1800, aw = 900;
        if ((k = sscanf(line, "%31s %d %d %d %d %d %d %d %d", sh, &idx, &dx, &dy, &pe, &r, &s0, &s1, &aw)) < 4 || sh[0] == '#' || sh[0] == ';') {
            if (k >= 1 && sh[0] != '#' && sh[0] != ';') bad++;
            continue;
        }
        for (s = 0; s < S_IND && _stricmp(sh, g_sheet[s]); s++) { }
        {   /* IND_TT_F: the industry building of type TT at fill F (hd\INDUSTRY\TT\F) */
            int tt, ff;
            char c;
            if (s == S_IND && sscanf(sh, "IND_%d_%d%c", &tt, &ff, &c) == 2 && tt >= 0 && tt < NIND && ff >= 0 && ff < NIST)
                s = S_IND + tt * NIST + ff;
            else if (s == S_IND) s = NSHEET;
        }
        if (s == NSHEET || idx < 0 || idx >= NSPR || pe < 1 || abs(dx) > 1000 || abs(dy) > 1000) { bad++; continue; }
        if (pe > 12) pe = 12;
        if (r < 0) r = 0;
        if (r > 200) r = 200;
        tmp[n][0] = s * NSPR + idx; tmp[n][1] = n; tmp[n][2] = 0;
        g_spot[n].dx = (short)dx; g_spot[n].dy = (short)dy; g_spot[n].n = (BYTE)pe; g_spot[n].r = (BYTE)r;
        if (s0 < 0 || s0 > 60000) s0 = 0;                     /* 0 = they stay for good */
        if (s1 < s0) s1 = s0;
        if (s1 > 60000) s1 = 60000;
        if (aw < 0 || aw > 60000) aw = 900;
        g_spot[n].stay0 = (WORD)s0; g_spot[n].stay1 = (WORD)s1; g_spot[n].away = (WORD)aw;
        n++;
    }
    fclose(f);
    if (n) {
        Spot *o = (Spot *)malloc(n * sizeof *o);
        qsort(tmp, n, sizeof *tmp, spot_cmp);
        if (o) {
            for (i = 0; i < n; i++) {
                int s = tmp[i][0] / NSPR, idx = tmp[i][0] % NSPR;
                o[i] = g_spot[tmp[i][1]];
                if (!g_spotn[s][idx]) g_spot0[s][idx] = (short)i;
                g_spotn[s][idx]++;
            }
            free(g_spot); g_spot = o; g_nspot = n;
        }
    }
    free(tmp);
    g_log("hd sprites: %d spots for people on buildings in %s%s", g_nspot, p, bad ? " (some lines not understood)" : "");
}

void hds_setup(const char *game_dir, const char *ini, void (*log)(const char *fmt, ...))
{
    static const BYTE prim_head[7] = { 0x55, 0x8B, 0xEC, 0x60, 0x8B, 0x45, 0x08 };   /* push ebp / mov ebp,esp / pushad / mov eax,[ebp+8] */
    static const BYTE pass_head[6] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x10 };         /* push ebp / mov ebp,esp / sub esp,10h */
    static const BYTE place_head[6] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x18 };        /* push ebp / mov ebp,esp / sub esp,18h */
    char a[MAX_PATH];
    int i;
    g_log = log;
    g_enabled = GetPrivateProfileIntA("Style", "HDSprites", 0, ini) != 0;
    if (!g_enabled) return;
    g_smooth = GetPrivateProfileIntA("Style", "HDSmoothEdges", 1, ini) != 0;
    g_shadow = GetPrivateProfileIntA("Style", "PeopleShadow", 1, ini) != 0;
    g_nind = GetPrivateProfileIntA("Style", "IndustryArt", 1, ini) != 0;
    {
        int k = GetPrivateProfileIntA("Style", "PeopleSize", 75, ini);
        g_pscale = (k < 40 ? 40 : k > 100 ? 100 : k) / 100.0;
    }
    g_water = wat_setup(ini, log);
    strncpy(g_dir, game_dir, sizeof g_dir - 1);
    /* CITYFIXT numbers that keep the original picture although an HD one exists (default none) */
    GetPrivateProfileStringA("Style", "HDKeep", "", a, sizeof a, ini);
    parse_keep(a, g_keep[0]);
    GetPrivateProfileStringA("Style", "HDKeepPeople", "", a, sizeof a, ini);
    parse_keep(a, g_keep[1]);
    GetPrivateProfileStringA("Style", "HDKeepHouses", "", a, sizeof a, ini);
    parse_keep(a, g_keep[2]);
    GetPrivateProfileStringA("Style", "HDArt", "hd", a, sizeof a, ini);
    if (a[0] && (a[1] == ':' || a[0] == '\\')) _snprintf(g_art, sizeof g_art, "%s\\", a);
    else _snprintf(g_art, sizeof g_art, "%s%s\\", g_dir, a[0] ? a : "hd");
    /* check every entry first: all or nothing */
    for (i = 0; i < NPRIM; i++)
        if (memcmp((void *)(ULONG_PTR)g_prim[i].addr, prim_head, sizeof prim_head)) {
            log("hd sprites: unexpected code at %08lX; off", g_prim[i].addr);
            g_enabled = 0; return;
        }
    if (memcmp((void *)(ULONG_PTR)FN_CITY_BASE, pass_head, 6) || memcmp((void *)(ULONG_PTR)FN_CITY_TOP, pass_head, 6)) {
        log("hd sprites: unexpected city passes; off");
        g_enabled = 0; return;
    }
    for (i = 0; i < NPRIM; i++)
        if ((g_prim[i].fn = (Blit)hook_code(g_prim[i].addr, prim_head, sizeof prim_head, (void *)g_hk[i])) == NULL) {
            log("hd sprites: hooking %08lX failed", g_prim[i].addr);   /* (cannot happen after the check) */
        }
    *(void **)&real_base = hook_code(FN_CITY_BASE, pass_head, 6, (void *)hk_base);
    *(void **)&real_top = hook_code(FN_CITY_TOP, pass_head, 6, (void *)hk_top);
    crowd_setup(ini, log);
    if (crowd_bustle_n(1)) load_spots();
    if (crowd_place_needed() && (*(void **)&real_place = hook_code(FN_PLACE_SPRITE, place_head, 6, (void *)hk_place)) == NULL)
        log("crowd: unexpected code at %08lX; not drawn", (unsigned long)FN_PLACE_SPRITE);
#ifdef C2HD_TEST
    AddVectoredExceptionHandler(0, hds_crash);
#endif
    log("hd sprites: on, art in %s", g_art);
}
