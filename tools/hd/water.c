/* water.c - the pattern that moves the water of the HD city pictures.
 *
 * The 1995 game turns eight palette entries, which a full-colour picture does not have.  Here the water in
 * the pictures (NNN_w.png says where) sways gently and light ripples wander over it.  The pattern belongs to
 * the map, not to the tile, so it runs on from one river tile to the next.  It is made at start-up: a loop
 * of 64 pictures, four seconds long and blended from one to the next, that also drifts slowly, so it does
 * not repeat to the eye.  Nothing in the
 * game is read or changed.
 *
 * c2hd.ini  [Style] WaterAnim=1   ; 0 = still water
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdlib.h>
#include "water.h"

#define N      256                  /* texels of one period */
#define CELLS  16                   /* ripple cells in it */
#define LEVELS 5                    /* N, N/2 .. N/16 */
#define FRAME_MS 62.5
#define TAU 6.28318530718

static int g_on;
static DWORD *g_tex[LEVELS];        /* WAT_FRAMES pictures each */
static int g_sum[WAT_FRAMES];
static struct { float x, y, p, q; int f, g; } g_pt[CELLS][CELLS];
static double g_ms;                 /* the water's own time */
static double g_shown;              /* g_ms when it was drawn last */

int wat_setup(const char *ini, void (*log)(const char *fmt, ...))
{
    g_on = GetPrivateProfileIntA("Style", "WaterAnim", 1, ini) != 0;
    if (!g_on) log("water: still (WaterAnim=0)");
    return g_on;
}
int wat_on(void) { return g_on && g_tex[0] != NULL; }

static float rnd(void)
{
    static DWORD s = 0x2545F491;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return (float)(s >> 8) / 16777216.0f;
}

int wat_alloc(void)
{
    int l, i, j;
    size_t n = 0;
    static const signed char f[4] = { 1, 1, -1, 2 }, g[3] = { 1, 1, -1 };
    if (!g_on) return 0;
    for (l = 0; l < LEVELS; l++) n += (size_t)(N >> l) * (N >> l) * WAT_FRAMES;
    if ((g_tex[0] = (DWORD *)malloc(n * 4)) == NULL) { g_on = 0; return 0; }
    for (l = 1; l < LEVELS; l++) g_tex[l] = g_tex[l - 1] + (size_t)(N >> (l - 1)) * (N >> (l - 1)) * WAT_FRAMES;
    for (j = 0; j < CELLS; j++)
        for (i = 0; i < CELLS; i++) {
            g_pt[j][i].x = rnd(); g_pt[j][i].y = rnd();
            g_pt[j][i].p = rnd() * (float)TAU; g_pt[j][i].q = rnd() * (float)TAU;
            g_pt[j][i].f = f[(int)(rnd() * 4)]; g_pt[j][i].g = g[(int)(rnd() * 3)];
        }
    return 1;
}

/* two smooth fields of waves, -1 .. 1; x, y in periods, t in loops: whole numbers of waves and turns, so
 * that both repeat */
static void swell(double x, double y, double t, float *a, float *b)
{
    static const struct { int kx, ky, n; float p; } w[5] = { { 1, 2, 1, .3f }, { -2, 1, 1, 1.7f }, { 3, 1, -1, 4.1f }, { 1, -3, 1, 2.2f }, { 2, 3, 2, 5.0f } };
    double u = 0, v = 0;
    int i;
    for (i = 0; i < 5; i++) {
        u += sin(TAU * (w[i].kx * x + w[i].ky * y + w[i].n * t) + w[i].p);
        v += sin(TAU * (w[i].ky * x - w[i].kx * y + w[i].n * t) + w[i].p * 1.7 + 1);
    }
    *a = (float)(u / 2.6); *b = (float)(v / 2.6);
}

static int byte_of(float v) { int i = (int)(v + 0.5f); return i < 0 ? 0 : i > 255 ? 255 : i; }

void wat_make(int frame)
{
    const double t = frame / (double)WAT_FRAMES;
    float px[CELLS][CELLS], py[CELLS][CELLS];
    DWORD *o = g_tex[0] + (size_t)frame * N * N;
    int x, y, i, j, l, sum = 0;
    for (j = 0; j < CELLS; j++)
        for (i = 0; i < CELLS; i++) {
            px[j][i] = g_pt[j][i].x + 0.36f * (float)cos(TAU * g_pt[j][i].f * t + g_pt[j][i].p);
            py[j][i] = g_pt[j][i].y + 0.36f * (float)sin(TAU * g_pt[j][i].g * t + g_pt[j][i].q);
        }
    for (y = 0; y < N; y++)
        for (x = 0; x < N; x++) {
            double fx = x / (double)N, fy = y / (double)N;
            float a, b, X, Y, d1 = 1e9f, d2 = 1e9f, e, h;
            int cx, cy, hb;
            swell(fx, fy, t, &a, &b);
            X = (float)((fx + .024 * a + .008 * sin(TAU * (9 * fy + t))) * CELLS);
            Y = (float)((fy + .024 * b + .008 * sin(TAU * (8 * fx - t))) * CELLS);
            cx = (int)floor(X); cy = (int)floor(Y);
            for (j = -2; j <= 2; j++)        /* the two nearest of the wandering points: ripples run where they are equally far */
                for (i = -2; i <= 2; i++) {
                    float dx = cx + i + px[(cy + j) & (CELLS - 1)][(cx + i) & (CELLS - 1)] - X;
                    float dy = cy + j + py[(cy + j) & (CELLS - 1)][(cx + i) & (CELLS - 1)] - Y, d = dx * dx + dy * dy;
                    if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) d2 = d;
                }
            e = ((float)sqrt(d2) - (float)sqrt(d1)) * 6.5f;
            h = (.55f + .45f * a) / (1 + e * e);
            hb = byte_of(h * 255); sum += hb;
            *o++ = (DWORD)(hb | byte_of(128 + a * 64) << 8 | byte_of(128 + b * 64) << 16);
        }
    g_sum[frame] = sum / (N * N);
    for (l = 1; l < LEVELS; l++) {           /* the same, smaller: for the far views */
        int n = N >> l, m = 2 * n, c;
        const DWORD *s = g_tex[l - 1] + (size_t)frame * m * m;
        o = g_tex[l] + (size_t)frame * n * n;
        for (y = 0; y < n; y++)
            for (x = 0; x < n; x++, o++) {
                const DWORD *p = s + (size_t)2 * y * m + 2 * x;
                DWORD v = 0;
                for (c = 0; c < 24; c += 8) v |= (((p[0] >> c & 255) + (p[1] >> c & 255) + (p[m] >> c & 255) + (p[m + 1] >> c & 255) + 2) >> 2) << c;
                *o = v;
            }
    }
}

static double clock_ms(int still)
{
    static LARGE_INTEGER last, fq;
    LARGE_INTEGER t;
    double d;
    if (!fq.QuadPart) { QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&last); }
    QueryPerformanceCounter(&t);
    d = (t.QuadPart - last.QuadPart) * 1000.0 / fq.QuadPart;
    last = t;
    if (still || d < 0) return g_ms;
    return g_ms += d > 250 ? 250 : d;        /* after a pause it goes on where it stopped */
}

int wat_now(double P, int still, Wat *w)
{
    double ms, r = WAT_TILE / P;             /* texels a pixel */
    int l = 0, f, g;
    if (!wat_on()) return 0;
    ms = clock_ms(still);
    g_shown = ms;
    f = (int)floor(ms / FRAME_MS);
    w->f = (int)((ms / FRAME_MS - f) * 256);
    f %= WAT_FRAMES; g = (f + 1) % WAT_FRAMES;
    while (l < LEVELS - 1 && r > 1.5) { r /= 2; l++; }
    w->level = l; w->n = N >> l; w->mean = (g_sum[f] * (256 - w->f) + g_sum[g] * w->f) >> 8;
    w->t = g_tex[l] + (size_t)f * w->n * w->n;
    w->t2 = g_tex[l] + (size_t)g * w->n * w->n;
    w->du = ms * 0.0012 / (1 << l); w->dv = ms * 0.0030 / (1 << l);
    return 1;
}

int wat_due(void)
{
    return wat_on() && clock_ms(0) - g_shown >= 33;
}
