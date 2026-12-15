/* crowd.c - extra people in the streets of Caesar II Win95 v1.01, for the eye only.
 *
 * The game has few walkers (200 at most, each with a job: market trader, tax collector, vigile ...).
 * This adds stand-ins who only walk.  They are no part of the game: they live in this file's own list,
 * use their own random numbers, and are drawn by hdsprites.c into the HD picture only, not into the
 * game's frame.  This file READS the game's map and walker list and never writes a byte of the game, so
 * jobs, services, trade, the game's random numbers and saved games stay as they are without it.
 *
 * They follow the game's clock (its walker tick), so they stop when it is paused and hurry when it
 * runs fast.  They come out of a house beside a road, stroll along the roads at a walker's pace and go
 * into a house again.  Their number follows the number of ordinary walkers.
 *
 * c2hd.ini  [Style] Crowd=2   ; people in the streets: 2 = twice the game's, 1 = the game's own only, up to 5
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include "crowd.h"
#include "hdsprites.h"

/* ---- game addresses (v1.01), all read only ------------------------------------------------------- */
#define G_CITY_MAP      0x52C2E0   /* 80 x 80 squares of 20 bytes: +0 base_kind, +1 terrain */
#define G_MAP_DIR       0x54B6E8   /* int map_direction: 0, 2, 4, 6 */
#define G_WALKERS       0x568800   /* citizen_list[201], 58 bytes each: +0 exists, +2 type */
#define G_WALK_OFS      0x4DA200   /* signed char walking_x_ofsets_zoom0[8][16], y; zoom1 x, y; zoom2 x, y */
#define FN_WALKER_TICK  0x4B3D20   /* citizen_intelligence: moves every walker one tick */

#define MAP   80
#define CELL  20
#define NMAX  800                  /* 4 x the game's 200 */
#define TICKS 2                    /* ticks a step of 1/15 square takes: citizen_speed_on_road 1, + 1 */

#define KIND(x, y)    (*(volatile const BYTE *)(ULONG_PTR)(G_CITY_MAP + ((y) * MAP + (x)) * CELL))
#define TERRAIN(x, y) (*(volatile const BYTE *)(ULONG_PTR)(G_CITY_MAP + ((y) * MAP + (x)) * CELL + 1))

typedef struct {
    BYTE on, x, y;                 /* the square he is walking into */
    BYTE dir, old;                 /* heading 0 north, 2 east, 4 south, 6 west; and the one before */
    BYTE step, phase;              /* 1..15 on the way there, ticks at this step */
    BYTE look;                     /* any number; who(): the person he or she is drawn as */
    signed char lane;              /* he keeps a little to one side */
    BYTE in, out;                  /* he is appearing / leaving on this square */
    short life, away;              /* squares left to walk; squares since the last house */
    short next;                    /* the next one on the same square, -1 = none */
} Man;

static Man g_man[NMAX];
static int g_n, g_real, g_factor = 1, g_ticks, g_touched;
static short g_first[MAP * MAP];   /* square -> its first man, -1 */
static short g_door[MAP * MAP]; static int g_ndoor, g_scan;      /* road squares beside a house */
static BYTE g_isdoor[MAP * MAP];
static DWORD g_seed = 0x2545F491;
static void (__cdecl *real_tick)(void);

/* LTLMEN1B pictures of a walk, as the game numbers them (0x4B83CD): set + 3 * heading on the screen
 * (0 right-up, 1 right, 2 right-down ... 7 up) + stride, passing, other stride.  137..160 are citizens the
 * game itself never shows. */
static const BYTE WALK[3] = { 137, 54, 27 };

/* Our own sheet, hd\PEOPLE\NNN.png: picture = 24 * person + 3 * heading + step, the same order.  Persons 0
 * matron, 1 young woman, 2 working woman, 3 noble lady, 4 workman, 5 old man in a toga; more may follow.
 * How often each one is seen: the game's own walkers are all men, so more than half of ours are women. */
static const BYTE OFTEN[6] = { 2, 2, 3, 1, 2, 1 };
static int g_people;

void crowd_people(int n) { g_people = n; }

/* 0..2 = a man of LTLMEN1B (WALK), 3.. = person - 3 of our own sheet */
static int who(int look)
{
    static const BYTE men[8] = { 0, 0, 0, 0, 1, 1, 2, 2 };
    int i, sum = 3;
    if (!g_people) return men[look & 7];
    for (i = 0; i < g_people; i++) sum += i < 6 ? OFTEN[i] : 2;
    look %= sum;
    if (look < 3) return look;
    for (look -= 3, i = 0; i < g_people - 1; i++) if ((look -= i < 6 ? OFTEN[i] : 2) < 0) break;
    return 3 + i;
}

static const signed char DX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, DY[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };

static int rnd(int n) { g_seed ^= g_seed << 13; g_seed ^= g_seed >> 17; g_seed ^= g_seed << 5; return (int)(g_seed % (DWORD)n); }
static int road(int x, int y) { return x >= 0 && y >= 0 && x < MAP && y < MAP && (TERRAIN(x, y) & 0x20); }
static int house(int x, int y) { return x >= 0 && y >= 0 && x < MAP && y < MAP && KIND(x, y) >= 0x82 && KIND(x, y) <= 0xA1; }

static void find_doors(void)
{
    int x, y;
    g_ndoor = 0;
    for (y = 0; y < MAP; y++)
        for (x = 0; x < MAP; x++) {
            int d = road(x, y) && (house(x - 1, y) || house(x + 1, y) || house(x, y - 1) || house(x, y + 1));
            g_isdoor[y * MAP + x] = (BYTE)d;
            if (d) g_door[g_ndoor++] = (short)(y * MAP + x);
        }
}

/* where to next: straight on is likelier than a turn, back only at a dead end; -1 = no road left */
static int choose(const Man *m, int back)
{
    int d, w[8], sum = 0, r;
    for (d = 0; d < 8; d += 2) {
        w[d] = !road(m->x + DX[d], m->y + DY[d]) || d == ((m->dir + 4) & 7) ? 0 : d == m->dir ? 5 : 2;
        sum += w[d];
    }
    if (back || !sum) {
        d = (m->dir + 4) & 7;
        if (road(m->x + DX[d], m->y + DY[d])) return d;
        if (!sum) return -1;
    }
    for (r = rnd(sum), d = 0; d < 8; d += 2) if ((r -= w[d]) < 0) return d;
    return -1;
}

static int step_to(Man *m, int d)
{
    if (d < 0) return 0;
    m->old = m->dir; m->dir = (BYTE)d;
    m->x = (BYTE)(m->x + DX[d]); m->y = (BYTE)(m->y + DY[d]);
    m->step = 1; m->phase = 0;
    return 1;
}

/* a new man at a door; spread: anywhere on his way already (a city that was just opened) */
static void spawn(int spread)
{
    Man *m;
    int c, d, i;
    if (!g_ndoor || g_n >= NMAX) return;
    c = g_door[rnd(g_ndoor)];
    m = &g_man[g_n];
    memset(m, 0, sizeof *m);
    m->on = 1; m->x = (BYTE)(c % MAP); m->y = (BYTE)(c / MAP);
    m->look = (BYTE)rnd(256); m->lane = (signed char)(rnd(9) - 4);
    m->life = (short)(20 + rnd(50));
    m->dir = (BYTE)(rnd(4) * 2);
    if (!step_to(m, choose(m, 0))) return;
    m->old = m->dir;
    if (spread) {
        for (i = rnd(12); i > 0 && (d = choose(m, 0)) >= 0; i--) step_to(m, d);
        m->step = (BYTE)(1 + rnd(15)); m->life = (short)(5 + rnd(60));
    } else m->in = 1;
    m->phase = (BYTE)rnd(TICKS);
    g_n++;
}

/* one tick for one man; 0 = he is gone */
static int walk(Man *m)
{
    if (!road(m->x, m->y)) return 0;              /* the road was taken away, or another city was opened */
    if (++m->phase < TICKS) return 1;
    m->phase = 0;
    if (++m->step <= 15) return 1;
    if (m->out) return 0;
    m->in = 0;
    if (m->life > 0) m->life--;
    if (g_isdoor[m->y * MAP + m->x]) {
        m->away = 0;
        if (!m->life) m->out = 1;
    } else m->away++;
    if (m->away >= 10) { m->away = -10; return step_to(m, choose(m, 1)); }      /* far from any house: turn round */
    return step_to(m, choose(m, 0));
}

static void tick(void)
{
    int i, k, want;
    g_ticks++;
    for (g_real = 0, i = 1; i <= 200; i++) {
        const volatile BYTE *w = (const volatile BYTE *)(ULONG_PTR)(G_WALKERS + i * 58);
        if (w[0] && w[2] >= 1 && w[2] <= 6 && w[2] != 3) g_real++;      /* not the barbarians and rioters */
    }
    want = g_real * (g_factor - 1);
    if (want > NMAX) want = NMAX;
    if (--g_scan <= 0) { find_doors(); g_scan = 50; }
    for (i = k = 0; i < g_n; i++) if (walk(&g_man[i])) { if (k != i) g_man[k] = g_man[i]; k++; }
    g_n = k;
    if (g_n < want) {
        if (want >= 6 && g_n * 3 < want) {        /* a city was opened: its streets are full at once */
            find_doors();
            for (i = want - g_n; i > 0; i--) spawn(1);
        } else if (!(g_ticks & 3)) spawn(0);
    } else if (g_n > want + want / 8 + 1 && !(g_ticks & 7)) g_man[rnd(g_n)].life = 0;
    memset(g_first, 0xFF, sizeof g_first);
    for (i = 0; i < g_n; i++) {
        short *f = &g_first[g_man[i].y * MAP + g_man[i].x];
        g_man[i].next = *f; *f = (short)i;
    }
}

#ifdef C2HD_TEST
/* the proof: a checksum of all the game's own writable memory before and after */
static DWORD game_sum(void)
{
    const BYTE *b = (const BYTE *)GetModuleHandleA(NULL);
    const IMAGE_NT_HEADERS32 *nt = (const IMAGE_NT_HEADERS32 *)(b + ((const IMAGE_DOS_HEADER *)b)->e_lfanew);
    const IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    DWORD h = 2166136261u, i, j;
    for (i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (s[i].Characteristics & IMAGE_SCN_MEM_WRITE)
            for (j = 0; j + 4 <= s[i].Misc.VirtualSize; j += 4) h = (h ^ *(const DWORD *)(b + s[i].VirtualAddress + j)) * 16777619u;
    return h;
}
#endif

static void __cdecl hk_tick(void)
{
    real_tick();
#ifdef C2HD_TEST
    { DWORD a = game_sum(); tick(); g_touched += game_sum() != a; }
#else
    tick();
#endif
}

int crowd_on(void) { return g_factor > 1; }

int crowd_at(int cell, int zoom, CrowdMan *out, int max)
{
    int c = cell / CELL, i, n = 0, md = *(volatile const int *)(ULONG_PTR)G_MAP_DIR;
    if (g_factor < 2 || !g_ticks || c < 0 || c >= MAP * MAP || zoom < 0 || zoom > 2) return 0;
    for (i = g_first[c]; i >= 0 && n < max; i = g_man[i].next) {
        const Man *m = &g_man[i];
        const signed char *ofs = (const signed char *)(ULONG_PTR)(G_WALK_OFS + zoom * 256);
        int p = who(m->look), d = (m->dir - md) & 7, o = (m->old - md) & 7, s = m->step & 15, k = s < 6 ? s : 6, v[2][2], j;
        if (!road(m->x, m->y)) continue;
        /* to the side of the road, as the game does it at the closest zoom, and his own lane; after a
         * turn he drifts over to the new side */
        for (j = 0; j < 2; j++) {
            int q = j ? d : o;
            v[j][0] = q == 2 || q == 6 ? -m->lane : m->lane;
            v[j][1] = m->lane / 2 + (q > 3 ? 6 : TERRAIN(m->x, m->y) & 0x40 ? 2 : -2);
            if (zoom) { v[j][0] = v[j][0] * (zoom == 1 ? 47 : 20) / 100; v[j][1] = m->lane * (zoom == 1 ? 23 : 10) / 100; }
        }
        out[n].dx = ofs[d * 16 + s] + (v[0][0] * (6 - k) + v[1][0] * k) / 6;
        out[n].dy = ofs[128 + d * 16 + s] + (v[0][1] * (6 - k) + v[1][1] * k) / 6;
        j = d * 3 + ((s & 3) == 2 ? 2 : s & 1);
        out[n].image = WALK[p < 3 ? p : 0] + j;
        out[n].own = p < 3 ? 0 : 1 + (p - 3) * 24 + j;
        out[n].trans = m->in ? 255 - s * 17 : m->out ? s * 17 : 0;
        n++;
    }
    return n;
}

void crowd_stats(int *real, int *extra, int *ticks, int *touched) { *real = g_real; *extra = g_n; *ticks = g_ticks; *touched = g_touched; }

void crowd_setup(const char *ini, void (*log)(const char *fmt, ...))
{
    static const BYTE head[6] = { 0x55, 0x8B, 0xEC, 0x53, 0x56, 0x57 };      /* push ebp / mov ebp,esp / push ebx, esi, edi */
    int f = GetPrivateProfileIntA("Style", "Crowd", 2, ini);
    if (f > 5) f = 5;
    if (f < 2 || !hds_on()) return;
    g_seed ^= GetTickCount();
    if (!g_seed) g_seed = 1;
    memset(g_first, 0xFF, sizeof g_first);
    *(void **)&real_tick = hds_hook_code(FN_WALKER_TICK, head, 6, (void *)hk_tick);
    if (!real_tick) { log("crowd: unexpected code at %08lX; off", (unsigned long)FN_WALKER_TICK); return; }
    g_factor = f;
    log("crowd: %d times the people in the streets", f);
}
