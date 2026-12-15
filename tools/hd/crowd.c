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
 *                   WalkerPeople=50 ; % of the game's market traders, businessmen and tax collectors drawn as
 *                                   ; the persons of hd\PEOPLE (women with baskets, the workman, the old man)
 *                   Bustle=1  ; people standing about on buildings, at the spots of hd\crowds.txt; 0 = none,
 *                             ; 2 = twice as many (up to 3).  They come, stay a while and go (the spot's
 *                             ; stay and away times), so a building is not always full
 *
 * The game's own walkers are not changed either: hdsprites.c only draws another picture in their place.
 * The people on buildings are drawn only, like the extra ones: they stand, turn, stroll a few steps and
 * stand again, on the game's clock.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include <stdlib.h>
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
static void (*g_log0)(const char *fmt, ...);
static int g_n, g_real, g_factor = 1, g_ticks, g_touched, g_wpct, g_bustle, g_hooked;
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
    if (g_factor < 2) return;                     /* only the clock (Bustle) */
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
    { DWORD a = game_sum(); tick(); g_touched += game_sum() != a;
      { static DWORD t0; if (g_ticks == 500) t0 = GetTickCount(); if (g_ticks == 1500 && t0 && g_log0) g_log0("crowd: 1000 ticks took %lu ms", GetTickCount() - t0); } }
#else
    tick();
#endif
}

int crowd_on(void) { return g_factor > 1; }
int crowd_place_needed(void) { return g_factor > 1 || g_wpct > 0 || (g_bustle > 0 && g_hooked); }

static DWORD mix(DWORD h) { h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16; return h; }

/* the game's walker types that may be drawn as our persons, their LTLMEN1B set, and who they may be:
 * 1 tax collector -> the old man in a toga; 2 market trader -> the working woman with her basket (twice as
 * often), the matron, the young woman; 6 businessman -> the workman with his sack (twice), the noble lady */
int crowd_walker_look(int w, int image)
{
    static const BYTE tax[1] = { 5 }, market[4] = { 2, 2, 0, 1 }, business[3] = { 4, 4, 3 };
    const volatile BYTE *c;
    const BYTE *as;
    int type, base, n, p;
    DWORD h;
    if (g_wpct <= 0 || !g_people || w < 1 || w > 200) return 0;
    c = (const volatile BYTE *)(ULONG_PTR)(G_WALKERS + w * 58);
    if (!c[0]) return 0;
    type = c[2];
    if (type == 1) { base = 54; as = tax; n = 1; }
    else if (type == 2) { base = 27; as = market; n = 4; }
    else if (type == 6) { base = 0; as = business; n = 3; }
    else return 0;
    if (image < base || image >= base + 24) return 0;          /* (not walking) */
    h = mix((DWORD)w * 0x9E3779B1u ^ (DWORD)type << 24);
    if ((int)(h % 100) >= g_wpct) return 0;
    p = as[(h >> 8) % n];
    if (p >= g_people) return 0;
    return 1 + p * 24 + image - base;
}

int crowd_bustle_n(int n)
{
    if (g_bustle <= 0 || !g_hooked || n <= 0) return 0;
    n *= g_bustle;
    return n > 12 ? 12 : n;
}

/* where person k of a spot is at some moment of his round: a place in a flat ring around the spot */
static void idle_at(unsigned seed, int k, int i, int r, int *x, int *y)
{
    DWORD h = mix(seed * 0x9E3779B1u ^ (DWORD)k * 0x85EBCA6Bu ^ (DWORD)i * 0xC2B2AE35u);
    int a = (int)(h & 1023), d = r ? (int)((h >> 10) % (DWORD)(r + 1)) : 0;
    static const signed char C[16] = { 16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6, 0, 6, 11, 15 };   /* 16 cos */
    *x = C[a & 15] * d / 16 + (k % 3 - 1) * 3;              /* side by side, a little apart */
    *y = C[(a + 4) & 15] * d / 32 + (k / 3 % 3 - 1) * 2;    /* (the ground is seen at a slant) */
}

/* heading on the screen 0 right-up, 1 right, 2 right-down ... 7 up, from a step x, y */
static int heading(int x, int y)
{
    int ax = x < 0 ? -x : x, ay = (y < 0 ? -y : y) * 2;     /* the ground's slant */
    if (ay * 5 < ax * 2) return x > 0 ? 1 : 5;
    if (ax * 5 < ay * 2) return y > 0 ? 3 : 7;
    return x > 0 ? (y > 0 ? 2 : 0) : (y > 0 ? 4 : 6);
}

/* where he is at time t of his stay: stands, talks, strolls from place to place of the ring */
static void stroll_at(DWORD h, unsigned seed, int k, int r, int base, int t, int *x, int *y, int *j)
{
    int len = 90 + (int)(h % 140), i = base + t / len, u = t % len, x0, y0, x1, y1, d, walk;
    if ((h >> 4) % 5 == 0) {                                 /* one in five only stands and talks */
        idle_at(seed, k, base, r, &x0, &y0); x1 = x0; y1 = y0;
    } else {
        idle_at(seed, k, i - 1, r, &x0, &y0);
        idle_at(seed, k, i, r, &x1, &y1);
    }
    walk = (abs(x1 - x0) + abs(y1 - y0) * 2) * 2;            /* about a walker's pace */
    if (u < walk) {
        d = heading(x1 - x0, y1 - y0);
        *x = x0 + (x1 - x0) * u / walk; *y = y0 + (y1 - y0) * u / walk;
        *j = d * 3 + ((u / 3 & 3) == 2 ? 2 : u / 3 & 1);
    } else {
        DWORD g = mix(h ^ (DWORD)i * 0x9E3779B1u);
        d = walk ? heading(x1 - x0, y1 - y0) : (int)(g & 7);
        if (u > walk + (len - walk) / 2 && (g >> 3) % 3 == 0) d = (int)(g >> 6 & 7);   /* turns to someone */
        *x = x1; *y = y1;
        *j = d * 3 + 1;                                      /* feet together */
    }
}

/* person k of a spot: comes, stays stay0..stay1 ticks, goes, and is away a while (cycle stay1 + away
 * ticks, his visit at a random time in it).  Each visit is another person.  0 = not there now. */
int crowd_idle(unsigned seed, int k, int r, int stay0, int stay1, int away, CrowdMan *m)
{
    DWORD h0 = mix(seed * 0x27D4EB2Fu ^ (DWORD)k * 0x165667B1u), h;
    int P, c, u, S, st, l, x, y, j, ex, ey, a, walk, p, sx, sy, fade;
    if (stay1 < stay0) stay1 = stay0;
    if (stay0 <= 0 || away < 0) {                            /* stays for good (the old way) */
        h = h0; stroll_at(h, seed, k, r, 0, g_ticks + (int)((h >> 8) % 997), &x, &y, &j); fade = 0;
        goto set;
    }
    P = stay1 + away;
    u = g_ticks + (int)(h0 % (DWORD)P);
    c = u / P; u %= P;
    h = mix(h0 ^ (DWORD)c * 0x9E3779B1u);                    /* this visit */
    S = stay0 + (int)((h >> 3) % (DWORD)(stay1 - stay0 + 1));
    st = (int)((h >> 13) % (DWORD)(P - S + 1));
    if (u < st || u >= st + S) return 0;                     /* away */
    l = u - st;
    a = (int)(h >> 22 & 15);                                 /* he comes from, and goes, out of the ring */
    {
        static const signed char C[16] = { 16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6, 0, 6, 11, 15 };
        int D = r + 14;
        ex = C[a] * D / 16; ey = C[(a + 4) & 15] * D / 32;
    }
    fade = 0;
    stroll_at(h, seed, k ^ c << 4, r, 1, 0, &sx, &sy, &j);   /* where his stay begins */
    walk = (abs(sx - ex) + abs(sy - ey) * 2) * 2 + 1;
    if (walk > S / 3) walk = S / 3 + 1;
    if (l < walk) {                                          /* coming */
        x = ex + (sx - ex) * l / walk; y = ey + (sy - ey) * l / walk;
        j = heading(sx - ex, sy - ey) * 3 + ((l / 3 & 3) == 2 ? 2 : l / 3 & 1);
        fade = l < walk / 2 ? 255 - 255 * l / (walk / 2 + 1) : 0;
    } else if (l >= S - walk) {                              /* going */
        int q = l - (S - walk), gx, gy;
        stroll_at(h, seed, k ^ c << 4, r, 1, S - 2 * walk, &sx, &sy, &j);
        gx = -ex; gy = -ey;                                  /* out the other way */
        x = sx + (gx - sx) * q / walk; y = sy + (gy - sy) * q / walk;
        j = heading(gx - sx, gy - sy) * 3 + ((q / 3 & 3) == 2 ? 2 : q / 3 & 1);
        fade = q > walk / 2 ? 255 * (q - walk / 2) / (walk - walk / 2 + 1) : 0;
    } else
        stroll_at(h, seed, k ^ c << 4, r, 1, l - walk, &x, &y, &j);
set:
    p = who((int)(h >> 20));
    if (p < 3) p = 0;                                        /* men: the citizens the game never shows */
    m->dx = x; m->dy = y;
    m->image = WALK[0] + j;
    m->own = p < 3 ? 0 : 1 + (p - 3) * 24 + j;
    m->trans = fade > 255 ? 255 : fade;
    return 1;
}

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
    g_log0 = log;
    static const BYTE head[6] = { 0x55, 0x8B, 0xEC, 0x53, 0x56, 0x57 };      /* push ebp / mov ebp,esp / push ebx, esi, edi */
    int f = GetPrivateProfileIntA("Style", "Crowd", 2, ini), b = GetPrivateProfileIntA("Style", "Bustle", 1, ini);
    if (f > 5) f = 5;
    if (b > 3) b = 3;
    if (!hds_on()) return;
    g_wpct = GetPrivateProfileIntA("Style", "WalkerPeople", 50, ini);
    if (g_wpct > 100) g_wpct = 100;
    if (g_wpct < 0) g_wpct = 0;
    g_bustle = b > 0 ? b : 0;
    if (g_wpct) log("crowd: %d %% of the traders, businessmen and tax collectors drawn as our persons", g_wpct);
    if (f < 2 && b <= 0) return;
    g_seed ^= GetTickCount();
    if (!g_seed) g_seed = 1;
    memset(g_first, 0xFF, sizeof g_first);
    *(void **)&real_tick = hds_hook_code(FN_WALKER_TICK, head, 6, (void *)hk_tick);
    if (!real_tick) { log("crowd: unexpected code at %08lX; off", (unsigned long)FN_WALKER_TICK); return; }
    g_hooked = 1;
    if (f >= 2) { g_factor = f; log("crowd: %d times the people in the streets", f); }
    if (b > 0) log("crowd: people on buildings x%d", b);
}
