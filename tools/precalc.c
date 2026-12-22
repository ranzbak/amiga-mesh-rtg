/* precalc MOD > build/pre.c: the tables of pre.h from the float scene (built -DHOST -DPRECALC with
   src/gfx.c src/scene.c src/player.c). It plays the demo tick by tick as the PC renderer does, at
   64 x 48, and records the camera of every even tick and the static geometry in 1/16 m. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "../src/gfx.h"
#include "../src/player.h"
#include "../src/pre.h"

void pre_state(real *o);
const V *pre_geo(int what, int *n);
const u8 (*pre_dotnf(void))[2];
V pre_surf(real lon, real lat);
real pre_focal(void);
extern real pre_roll;

static float ssf(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static int iround(double v) { return (int)floor(v + .5); }
static int wrap(int lon) { lon = (lon + 18000) % 36000; return (lon < 0 ? lon + 36000 : lon) - 18000; }

/* the grid window of pre.h's comment, from the stored lon, lat: the same integers in the soft copy */
static void gwin(int k, int lon, int lat, int *lon0, int *ni, int *lat0, int *nj)
{
	if (k == 0) { *lon0 = pre_fdiv(lon + 50, 100) - 9; *ni = 19; *lat0 = pre_fdiv(lat + 50, 100) - 6; *nj = 13; }
	else if (k == 1) { *lon0 = pre_fdiv(lon + 250, 500) * 5 - 60; *ni = 25; *lat0 = pre_fdiv(lat + 250, 500) * 5 - 30; *nj = 13; }
	else { *lon0 = 0; *ni = 25; *lat0 = -90; *nj = 13; }
}
static float glvl(int k, float alt)                      /* scene_draw()'s graticule levels */
{
	return k == 0 ? 5 * ssf(40, 90, alt) * (1 - ssf(700, 1300, alt)) : k == 1 ? 5 * ssf(700, 1300, alt) * (1 - ssf(4000, 7000, alt))
	     : 4 * ssf(4000, 7000, alt);
}

static void points(const char *name, const V *v, int n)
{
	int i;
	printf("const int %s[][3] = {\n", name);
	for (i = 0; i < n; i++)
		printf("{%d,%d,%d},%s", iround(v[i].x * PRE_M), iround(v[i].y * PRE_M), iround(v[i].z * PRE_M), i % 6 == 5 ? "\n" : "");
	printf("};\n");
}

int main(int argc, char **argv)
{
	static u8 mod[1 << 20];
	static PreCam cam[DEMO_TICKS / 2 + 1];
	static const char *gname[3] = { "pre_grid1", "pre_grid5", "pre_grid15" };
	int box[3][4] = { { 99999, -99999, 99999, -99999 }, { 99999, -99999, 99999, -99999 }, { 99999, -99999, 99999, -99999 } };
	FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
	long t;
	int i, k, n;
	real o[16];

	if (!f || !mod_init(mod, fread(mod, 1, sizeof mod, f))) { fprintf(stderr, "precalc: no module\n"); return 1; }
	W = 64; H = 48;
	fb = calloc(W, H); cell = calloc(W / 16, H);
	gfx_init(); scene_init();
	for (t = 0; t <= DEMO_TICKS; t++) {
		PreCam *c = &cam[t >> 1];
		mod_tick();
		if (t & 1) continue;
		scene_draw(t);
		pre_state(o);
		c->ex = iround(o[0] * PRE_M); c->ey = iround(o[1] * PRE_M); c->ez = iround(o[2] * PRE_M);
		for (i = 0; i < 9; i++) c->ax[i] = iround(o[3 + i] * 16384);
		c->roll = iround(pre_roll * 16384);
		c->lon = wrap(iround(o[12] * 100)); c->lat = iround(o[13] * 100);
		for (k = 0; k < 3; k++) if (glvl(k, o[14]) >= .9f) {   /* this grid is drawn: its window into the box */
			int lon0, ni, lat0, nj, s = k == 0 ? 1 : k == 1 ? 5 : 15;
			gwin(k, c->lon, c->lat, &lon0, &ni, &lat0, &nj);
			if (lon0 < box[k][0]) box[k][0] = lon0;
			if (lon0 + (ni - 1) * s > box[k][1]) box[k][1] = lon0 + (ni - 1) * s;
			if (lat0 < box[k][2]) box[k][2] = lat0;
			if (lat0 + (nj - 1) * s > box[k][3]) box[k][3] = lat0 + (nj - 1) * s;
		}
		memset(fb, 0, W * H);
	}

	printf("/* made by tools/precalc.c: do not edit */\n#include \"gfx.h\"\n#include \"pre.h\"\n");
	printf("const PreCam pre_cam[DEMO_TICKS / 2 + 1] = {\n");
	for (i = 0; i <= DEMO_TICKS / 2; i++) {
		PreCam *c = &cam[i];
		printf("{%d,%d,%d,{%d,%d,%d,%d,%d,%d,%d,%d,%d},%d,%d,%d},\n", c->ex, c->ey, c->ez, c->ax[0], c->ax[1], c->ax[2],
		       c->ax[3], c->ax[4], c->ax[5], c->ax[6], c->ax[7], c->ax[8], c->roll, c->lon, c->lat);
	}
	printf("};\n");
	{
		static const char *gn[7] = { "pre_map_nl", "pre_map_eu", "pre_map_wo", "pre_dots", 0, "pre_coast", "pre_river" };
		for (k = 0; k < 7; k++) if (gn[k]) { const V *v = pre_geo(k, &n); points(gn[k], v, n); }
	}
	{
		const V *v = pre_geo(4, &n);
		printf("const short pre_star[][3] = {\n");
		for (i = 0; i < n; i++) printf("{%d,%d,%d},%s", iround(v[i].x * 16384), iround(v[i].y * 16384), iround(v[i].z * 16384), i % 8 == 7 ? "\n" : "");
		printf("};\n");
		pre_geo(3, &n);
		printf("const unsigned char pre_dotn[][2] = {\n");
		for (i = 0; i < n; i++) printf("{%d,%d},%s", pre_dotnf()[i][0], pre_dotnf()[i][1], i % 12 == 11 ? "\n" : "");
		printf("};\n");
	}
	printf("const PreGrid pre_gdim[3] = {");
	for (k = 0; k < 3; k++) {
		int s = k == 0 ? 1 : k == 1 ? 5 : 15;
		if (box[k][0] > box[k][1]) box[k][0] = box[k][1] = box[k][2] = box[k][3] = 0;   /* never drawn: one point */
		printf("{%d,%d,%d,%d},", box[k][0], box[k][2], (box[k][1] - box[k][0]) / s + 1, (box[k][3] - box[k][2]) / s + 1);
	}
	printf("};\n");
	for (k = 0; k < 3; k++) {
		int s = k == 0 ? 1 : k == 1 ? 5 : 15, lat, lon;
		printf("const int %s[][3] = {\n", gname[k]);
		for (lat = box[k][2]; lat <= box[k][3]; lat += s) {
			for (lon = box[k][0]; lon <= box[k][1]; lon += s) {
				V p = pre_surf(lon, lat);
				printf("{%d,%d,%d},", iround(p.x * PRE_M), iround(p.y * PRE_M), iround(p.z * PRE_M));
			}
			printf("\n");
		}
		printf("};\n");
	}
	return 0;
}
