/* crowd.c: extra people in the streets, for the eye only.  See design\city_hd_sprites.md. */
#ifndef CROWD_H
#define CROWD_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int image;          /* LTLMEN1B sprite number (its box is used for our own pictures too) */
    int own;            /* 0, or 1 + the picture's number in our own sheet hd\PEOPLE */
    int dx, dy;         /* from the centre of his square to his feet, in pixels of this zoom level */
    int trans;          /* 0 = solid .. 255 = invisible (he comes out of, or goes into, a house) */
} CrowdMan;

/* reads [Style] Crowd and hooks the game's walker tick (no hook at all when it is 1) */
void crowd_setup(const char *ini, void (*log)(const char *fmt, ...));
int crowd_on(void);
/* how many persons hd\PEOPLE holds, 24 pictures each (0 = no such folder: LTLMEN1B's men only) */
void crowd_people(int n);
/* the extra people on the map square at this byte offset of city_map, at most max; returns how many */
int crowd_at(int cell, int zoom, CrowdMan *out, int max);
/* for the log: the game's own walkers, the extra ones, and (test builds) ticks and changed game bytes */
void crowd_stats(int *real, int *extra, int *ticks, int *touched);

#ifdef __cplusplus
}
#endif
#endif
