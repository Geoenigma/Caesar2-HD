/* zoom.c: smooth zoom of the city view.  See design\city_hd_sprites.md. */
#ifndef ZOOM_H
#define ZOOM_H
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif

/* reads [Style] SmoothZoom and hooks the game's zoom and view-size routines; scale = c2hd's factor */
void zm_setup(const char *ini, double scale, void (*log)(const char *fmt, ...));
/* smooth zoom is in use (the HD sprite layer must be on too) */
int zm_on(void);
/* hdsprites.c: the game is about to draw a city frame: follow its scrolling, choose the tiles */
void zm_frame(void);
/* the window is the city view */
int zm_is_city(HWND h);
/* how the frame drawn at zoom level z from map cell px, py lies on the window: buffer point b is at
 * real client pixel (b + *e) * *F + *S; *P = real pixels per tile */
void zm_view(int z, int px, int py, double *P, double *F, int *Sx, int *Sy);
/* real client pixel <-> buffer point of the frame the game has now */
void zm_to_buf(int x, int y, int *bx, int *by);
void zm_to_real(int bx, int by, int *x, int *y);
/* a wheel turn at real client point x, y */
void zm_wheel(int delta, int x, int y);
/* once per message loop turn: runs the zoom motion */
void zm_tick(void);
/* is a zoom motion running (the pictures may then be scaled faster, less finely) */
int zm_moving(void);
void zm_stats(char *buf, int n);

#ifdef __cplusplus
}
#endif
#endif
