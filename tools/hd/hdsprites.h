/* hdsprites.c: the city view drawn with HD art (CITYFIXT terrain, LTLMEN1B people) at screen
 * resolution.  See design\city_hd_sprites.md. */
#ifndef HDSPRITES_H
#define HDSPRITES_H
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

/* reads [Style] HDSprites / HDArt and hooks the game's city blitters (nothing at all when off) */
void hds_setup(const char *game_dir, const char *ini, void (*log)(const char *fmt, ...));
/* the layer is on (may still have no frame to draw) */
int hds_on(void);
/* the last city frame can no longer be re-drawn: the buffer holds something else now */
int hds_lost(void);
/* a finished city frame of this 8-bit buffer is recorded */
int hds_ready(const unsigned char *bits, int stride);
/* draw the recorded frame into out (ow x oh real pixels, the window's top left part): buffer point b
 * lies at ((b.x + 1) * F + Sx, b.y * F + Sy).  cx, cy: for each column / row the two buffer pixels to
 * mix and the weight (c2hd.c axis_at), for what has no detailed picture.  pal = 0xRRGGBB of the 256
 * indices.  0 = the buffer holds no city frame any more, nothing was drawn */
int hds_composite(DWORD *out, int ow, int oh, const int *cx, const int *cy, double F, int Sx, int Sy,
                  const unsigned char *bits, int stride, const DWORD *pal);
/* the recorded frame: zoom level, pm_x, pm_y and the buffer area its tiles cover */
void hds_frame(int *zoom, int *px, int *py, int *x0, int *y0, int *x1, int *y1);
/* jump from a game address to fn; returns a trampoline that runs the n bytes replaced, or NULL */
void *hds_hook_code(unsigned long addr, const unsigned char *expect, int n, void *fn);
/* test builds: switch the re-draw off / on (the recording goes on) */
void hds_toggle(void);
/* test builds: one line of statistics for the log */
void hds_stats(char *buf, int n);

#ifdef __cplusplus
}
#endif
#endif
