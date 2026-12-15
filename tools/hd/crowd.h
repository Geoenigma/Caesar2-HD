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

/* reads [Style] Crowd, WalkerPeople and Bustle, and hooks the game's walker tick (no hook when Crowd=1
 * and Bustle=0) */
void crowd_setup(const char *ini, void (*log)(const char *fmt, ...));
int crowd_on(void);
/* how many persons hd\PEOPLE holds, 24 pictures each (0 = no such folder: LTLMEN1B's men only) */
void crowd_people(int n);
/* the extra people on the map square at this byte offset of city_map, at most max; returns how many */
int crowd_at(int cell, int zoom, CrowdMan *out, int max);
/* for the log: the game's own walkers, the extra ones, and (test builds) ticks and changed game bytes */
void crowd_stats(int *real, int *extra, int *ticks, int *touched);

/* place_sprite has to be watched: extra people, walkers drawn as our persons, or people on buildings */
int crowd_place_needed(void);
/* [Style] WalkerPeople: the game's walker number w (1..200), drawn as LTLMEN1B picture image: 0 = as it is,
 * else 1 + the picture of hd\PEOPLE to draw instead (a market trader as a woman with a basket ...) */
int crowd_walker_look(int w, int image);
/* [Style] Bustle: people standing about on buildings (spots in hd\crowds.txt).  How many stand at a spot
 * that asks for n (0 = Bustle is off) */
int crowd_bustle_n(int n);
/* person k of a spot (seed tells the spots apart): where he or she stands now, in zoom-0 pixels from the
 * spot (r = how far they stroll), and which picture (image, own as in CrowdMan) */
int crowd_idle(unsigned seed, int k, int r, int stay0, int stay1, int away, CrowdMan *m);   /* 0 = away now */

#ifdef __cplusplus
}
#endif
#endif
