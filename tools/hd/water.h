/* water.c: the moving water of the HD city pictures.  See design\city_hd_sprites.md, 4d. */
#ifndef WATER_H
#define WATER_H
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif

/* The pattern: a loop of WAT_FRAMES pictures that repeat in both directions.  A texel holds the light
 * ripples (bits 0-7) and how far the painted water sways across and down (bits 8-15, 16-23, 128 = not). */
#define WAT_FRAMES 64
#define WAT_TILE   96.0            /* texels of level 0 to a tile's width */
typedef struct { const DWORD *t, *t2; int f, n, level, mean; double du, dv; } Wat;   /* between t and t2: f / 256 */

/* reads [Style] WaterAnim; 0 = off */
int wat_setup(const char *ini, void (*log)(const char *fmt, ...));
int wat_on(void);
/* makes the pattern; run by n threads: wat_make(0 .. WAT_FRAMES - 1) after wat_alloc */
int wat_alloc(void);
void wat_make(int frame);
/* the pattern for this moment at P pixels per tile: the picture, and its place (du, dv: texels).  The
 * clock stands still while still != 0 (the game is paused). */
int wat_now(double P, int still, Wat *w);
/* time for the next picture since the last wat_now */
int wat_due(void);

#ifdef __cplusplus
}
#endif
#endif
