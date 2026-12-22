/* pre_test MOD: the tables of build/pre.c against the float scene (built -DHOST -DPRECALC with src/gfx.c
   src/scene.c src/player.c build/pre.c). Prints the worst error of each kind; exit 1 if over its limit. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/gfx.h"
#include "../src/player.h"
#include "../src/pre.h"

void pre_state(real *o);
const V *pre_geo(int what, int *n);
V pre_surf(real lon, real lat);
real pre_focal(void);
V pre_wobble(V p);
real pre_viss(V p);
#include <unistd.h>
#include <sys/wait.h>
#include "previs.h"
#define NEAR 0.08f                              /* as gfx.c */

/* the visible runs (a child process: every tick of 200 random slots, from a fresh start): a point of an
   outline on screen, in front of the horizon, with a neighbour there too (so a line is drawn) must be
   in one of its slot's runs. Only bands with the full table (the simplified ones: the frame test) */
static int vistest(void)
{
	static const int (*const full[PRE_NT])[3] = { pre_map_nl, pre_map_eu, pre_map_wo, pre_coast, pre_river };
	static char pick[DEMO_TICKS / PRE_SLOT + 1];
	static int start[64], len[64];
	long t, miss = 0, seen = 0;
	int i, k, n, j;
	real o[16];
	srand(7);
	for (i = 0; i < 200; i++) pick[rand() % (DEMO_TICKS / PRE_SLOT + 1)] = 1;
	for (t = 0; t <= DEMO_TICKS; t++) {
		long slot = t / PRE_SLOT;
		mod_tick();
		if (!pick[slot]) continue;
		scene_draw(t); memset(fb, 0, W * H);
		pre_state(o);
		for (k = 0; k < PRE_NT; k++) {
			const PreOl *ol = &pre_ol[k][pre_band[slot]];
			const V *v = pre_geo(k < 3 ? k : k + 2, &n);
			int nl = pv_lines(k, start, len);
			if (!pv_drawn(k, o[14]) || ol->v != full[k]) continue;
			for (j = 0; j < nl; j++) for (i = start[j]; i < start[j] + len[j]; i++) {
				P2 q = proj(pre_wobble(v[i]));
				int h = k >= 3 || pre_viss(v[i]) > 0, hn = (i > start[j] && (k >= 3 || pre_viss(v[i - 1]) > 0)) || (i + 1 < start[j] + len[j] && (k >= 3 || pre_viss(v[i + 1]) > 0));
				unsigned r, in = 0;
				if (!(q.z > NEAR && q.x >= 0 && q.x < W && q.y >= 0 && q.y < H && h && hn)) continue;
				seen++;
				for (r = pre_vis_at[slot * PRE_NT + k]; r < pre_vis_at[slot * PRE_NT + k + 1]; r++)
					in |= i >= pre_vis[r].first && i < pre_vis[r].first + pre_vis[r].count;
				if (!in) miss++;
			}
		}
	}
	printf("visible runs: %ld points on screen checked, %ld not in a run\n", seen, miss);
	fflush(stdout);
	return miss > 0 || seen < 1000;
}

static int bad;
static void check(const char *what, double err, double lim)
{
	printf("%-28s worst %10.4f  limit %g%s\n", what, err, lim, err > lim ? "  <-- FAILED" : "");
	if (err > lim) bad = 1;
}

int main(int argc, char **argv)
{
	static u8 mod[1 << 20];
	static const int (*const map[7])[3] = { pre_map_nl, pre_map_eu, pre_map_wo, pre_dots, 0, pre_coast, pre_river };
	FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
	double d, eye = 0, ax = 0, zoom = 0, ll = 0, fog = 0, pts = 0, grid = 0, star = 0;
	real o[16];
	long t;
	int i, k, n;

	if (!f || !mod_init(mod, fread(mod, 1, sizeof mod, f))) return 1;
	W = 64; H = 48;
	fb = calloc(W, H); cell = calloc(W / 16, H);
	gfx_init(); scene_init();
	{
		int pid = fork(), st = 1;
		if (pid < 0) return 1;
		if (!pid) _exit(vistest());
		waitpid(pid, &st, 0);
		if (st) { printf("visible runs  <-- FAILED\n"); bad = 1; }
	}
	for (t = 0; t <= DEMO_TICKS; t++) {
		const PreCam *c = &pre_cam[t >> 1];
		double e[3], r, al, wl;
		mod_tick();
		if (t & 1) continue;
		scene_draw(t);                          /* every even tick, as precalc: gLon, gLat hold over */
		memset(fb, 0, W * H);
		if (t % 100) continue;                  /* checked: every 50th */
		pre_state(o);
		e[0] = c->ex; e[1] = c->ey; e[2] = c->ez;
		r = sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
		for (i = 0; i < 3; i++) if ((d = fabs(e[i] - o[i] * PRE_M) / (1 + r / (1 << 20))) > eye) eye = d;
		for (i = 0; i < 9; i++) if ((d = fabs(c->ax[i] - o[3 + i] * 16384)) > ax) ax = d;
		if ((d = fabs(pre_focal() / H - 1)) > zoom) zoom = d;     /* the table has zoom 1: the kick is added per tick */
		wl = fmod(o[12] * 100 - c->lon + 36000 * 3 + 18000, 36000) - 18000;      /* the same angle */
		if ((d = fabs(wl)) > ll) ll = d;
		if ((d = fabs(c->lat - o[13] * 100)) > ll) ll = d;
		/* what the soft copy works out from the eye: alt and the fog */
		al = sqrt(e[0] * e[0] + (e[1] + 6371. * PRE_M) * (e[1] + 6371. * PRE_M) + e[2] * e[2]) / PRE_M - 6371;
		if (al < .1) al = .1;
		if ((d = fabs(20 + al * 3.2 - o[15]) / o[15]) > fog) fog = d;
		memset(fb, 0, W * H);
	}
	srand(1);
	for (i = 0; i < 1000; i++) {                    /* random points of the maps, the dots, the coast and river */
		const V *v;
		int j;
		k = rand() % 7; if (k == 4) k = 0;
		v = pre_geo(k, &n); j = rand() % n;
		if ((d = fabs(map[k][j][0] - v[j].x * PRE_M)) > pts) pts = d;
		if ((d = fabs(map[k][j][1] - v[j].y * PRE_M)) > pts) pts = d;
		if ((d = fabs(map[k][j][2] - v[j].z * PRE_M)) > pts) pts = d;
	}
	{
		const V *v = pre_geo(4, &n);
		for (i = 0; i < n; i++) for (k = 0; k < 3; k++) {
			double s = k == 0 ? v[i].x : k == 1 ? v[i].y : v[i].z;
			if ((d = fabs(pre_star[i][k] - s * 16384)) > star) star = d;
		}
	}
	for (k = 0; k < 3; k++) {                       /* every grid point */
		const int (*g)[3] = k == 0 ? pre_grid1 : k == 1 ? pre_grid5 : pre_grid15;
		int s = k == 0 ? 1 : k == 1 ? 5 : 15, a, b;
		for (a = 0; a < pre_gdim[k].nlat; a++) for (b = 0; b < pre_gdim[k].nlon; b++) {
			V p = pre_surf(pre_gdim[k].lon0 + b * s, pre_gdim[k].lat0 + a * s);
			const int *q = g[a * pre_gdim[k].nlon + b];
			double m = fabs(q[0] - p.x * PRE_M);
			if (fabs(q[1] - p.y * PRE_M) > m) m = fabs(q[1] - p.y * PRE_M);
			if (fabs(q[2] - p.z * PRE_M) > m) m = fabs(q[2] - p.z * PRE_M);
			if (m > grid) grid = m;
		}
	}
	check("eye (1/16 m per 2^20)", eye, 1);
	check("axes (2.14 units)", ax, 2);
	check("table zoom 1", zoom, 1e-6);
	check("lon, lat (1/100 degree)", ll, .5);
	check("fogfar from the eye (rel)", fog, .001);
	check("map points (1/16 m)", pts, 1);
	check("stars (2.14 units)", star, 1);
	check("grid points (1/16 m)", grid, 1);
	return bad;
}
