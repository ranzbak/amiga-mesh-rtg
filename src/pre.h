/* Tables the PC writes at build time (tools/precalc.c -> build/pre.c) for the copy without FPU: the
   camera of every even tick from the float scene, and the static geometry in the integer world.
   World unit 1/16 m, origin The Hague, x east, y up, z north, as the km world of scene.c. */
#ifndef PRE_H
#define PRE_H
#include "scene.h"

#define PRE_M 16000                     /* world units a kilometre */
/* the camera as fly() has it before roll and zoom: scene.c rolls it (with the wobble), as camera() does
   with its sine table, and adds the kick's zoom; both change every tick; alt, fogfar and the horizon terms (gE, gEl, gLim, gTan) follow from the eye */
typedef struct {
	int ex, ey, ez;                     /* the eye */
	short ax[9];                        /* camR, camU, camF in 2.14 */
	short roll;                         /* fly()'s roll in 2.14: the axes are without it */
	short lon, lat;                     /* gLon, gLat in 1/100 degree; lon taken into [-180, 180) */
} PreCam;
extern const PreCam pre_cam[DEMO_TICKS / 2 + 1];         /* even ticks; an odd tick: halfway to the next */

extern const int pre_map_nl[][3], pre_map_eu[][3], pre_map_wo[][3];   /* mapinit()'s points */
extern const int pre_coast[][3], pre_river[][3];          /* poly()'s points, on the flat map */
extern const int pre_dots[][3];                           /* lights() */
extern const unsigned char pre_dotn[][2];                 /* each dot's two nearest */
extern const short pre_star[][3];                         /* unit 2.14 */
/* graticule points of the 1, 5 and 15 degree grids: row by row from lat0, lon0, nlon a row; only the
   window the demo draws with a level of 1 or more */
typedef struct { short lon0, lat0, nlon, nlat; } PreGrid;
extern const PreGrid pre_gdim[3];
extern const int pre_grid1[][3], pre_grid5[][3], pre_grid15[][3];
/* the map outlines, the coast and the river (tables 0..4: nl, europe, world, coast, river) per band of
   camera height: band b for alt in [2^b, 2^(b+1)) km, simplified to 0.5 px at 2^b km for a 640x480 screen;
   per slot of PRE_SLOT ticks the band (from the slot's lowest alt) and the runs of points that can be on
   screen in it (a run: lines between its consecutive points) */
#define PRE_SLOT 8
#define PRE_NT 5
#define PRE_NB 17
typedef struct { unsigned short first, count; } PreRun;
typedef struct { const int (*v)[3]; int n; } PreOl;
extern const PreOl pre_ol[PRE_NT][PRE_NB];
extern const unsigned char pre_band[DEMO_TICKS / PRE_SLOT + 1];
extern const unsigned pre_vis_at[(DEMO_TICKS / PRE_SLOT + 1) * PRE_NT + 1];    /* slot * PRE_NT + table: its first run */
extern const PreRun pre_vis[];
static inline int pre_fdiv(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }   /* rounded down, b > 0 */
#endif
