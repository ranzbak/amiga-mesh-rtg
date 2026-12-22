/* precalc MOD > build/pre.c: the tables of pre.h from the float scene (built -DHOST -DPRECALC with
   src/gfx.c src/scene.c src/player.c). It plays the demo tick by tick as the PC renderer does, at
   64 x 48, and records the camera of every even tick and the static geometry in 1/16 m. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "../src/gfx.h"
#include "../src/player.h"
#include "../src/pre.h"

void pre_state(real *o);
const V *pre_geo(int what, int *n);
const u8 (*pre_dotnf(void))[2];
V pre_surf(real lon, real lat);
real pre_focal(void);
extern real pre_roll;
V pre_wobble(V p);
real pre_viss(V p);
#include "previs.h"
#define NEAR 0.08f                              /* as gfx.c */

static float ssf(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
/* Douglas-Peucker: keep[] the points of v[a..b] that stay, to tol km off the kept line */
static void dp(const V *v, int a, int b, double tol, char *keep)
{
	double ux = v[b].x - v[a].x, uy = v[b].y - v[a].y, uz = v[b].z - v[a].z, uu = ux * ux + uy * uy + uz * uz, worst = -1;
	int i, w = -1;
	for (i = a + 1; i < b; i++) {
		double px = v[i].x - v[a].x, py = v[i].y - v[a].y, pz = v[i].z - v[a].z, t = uu > 0 ? (px * ux + py * uy + pz * uz) / uu : 0, d;
		t = t < 0 ? 0 : t > 1 ? 1 : t;
		px -= t * ux; py -= t * uy; pz -= t * uz; d = px * px + py * py + pz * pz;
		if (d > worst) { worst = d; w = i; }
	}
	if (w < 0 || worst <= tol * tol) return;
	keep[w] = 1; dp(v, a, w, tol, keep); dp(v, w, b, tol, keep);
}
/* a line of the frame (W x H) can be on screen: 10 % margin; one end behind the eye: yes */
static int seen(P2 a, P2 b)
{
	float mx = W * .1f, my = H * .1f;
	if (a.z <= NEAR && b.z <= NEAR) return 0;
	if (a.z <= NEAR || b.z <= NEAR) return 1;
	return !((a.x < -mx && b.x < -mx) || (a.x > W + mx && b.x > W + mx) || (a.y < -my && b.y < -my) || (a.y > H + my && b.y > H + my));
}
/* what the visibility pass (a child process, from a fresh start of the demo) hands back */
static struct {
	unsigned nrun, at[(DEMO_TICKS / PRE_SLOT + 1) * PRE_NT + 1];
	PreRun run[1 << 16];
	unsigned char band[DEMO_TICKS / PRE_SLOT + 1], used[PRE_NT][PRE_NB];
	int bi[PRE_NT][PRE_NB][1024], bn[PRE_NT][PRE_NB];
} res;
static void xfer(int fd, void *p, size_t n, int wr)
{
	char *c = p;
	while (n) { ssize_t k = wr ? write(fd, c, n) : read(fd, c, n); if (k <= 0) { fprintf(stderr, "precalc: pipe\n"); exit(1); } c += k; n -= k; }
}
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

/* the band of each slot, the outlines simplified per band, and per slot the runs that can be seen */
static void vispass(u8 *mod, const float *alts, real *o)
{
	long t;
	int i, n;
	(void)mod;
{	/* the outlines per band, and per slot the runs that can be seen */
	static float lo[PRE_NT][PRE_NB], salt[DEMO_TICKS / PRE_SLOT + 1];
	static unsigned char mark[PRE_NT][2048];
	static int bl[PRE_NT][PRE_NB][64][2], bln[PRE_NT][PRE_NB];
	unsigned char *band = res.band, (*used)[PRE_NB] = res.used;
	int (*bn)[PRE_NB] = res.bn, (*bi)[PRE_NB][1024] = res.bi;
	unsigned *at = res.at;
	PreRun *run = res.run;
	static int start[64], len[64];
	unsigned nrun = 0;
	long slot;
	int t2, b, j, nl, before = 0, after = 0;
	for (slot = 0; slot <= DEMO_TICKS / PRE_SLOT; slot++) salt[slot] = 1e9;
	for (t = 0; t <= DEMO_TICKS; t += 2) if (alts[t >> 1] < salt[t / PRE_SLOT]) salt[t / PRE_SLOT] = alts[t >> 1];
	for (t2 = 0; t2 < PRE_NT; t2++) for (b = 0; b < PRE_NB; b++) lo[t2][b] = 1e9;
	for (slot = 0; slot <= DEMO_TICKS / PRE_SLOT; slot++) {
		band[slot] = pv_band(salt[slot]);
		for (t2 = 0; t2 < PRE_NT; t2++) {
			int on = 0;
			for (t = slot * PRE_SLOT; t < (slot + 1) * PRE_SLOT && t <= DEMO_TICKS; t += 2) on |= pv_drawn(t2, alts[t >> 1]);
			if (on) { used[t2][band[slot]] = 1; if (salt[slot] < lo[t2][band[slot]]) lo[t2][band[slot]] = salt[slot]; }
		}
	}
	for (t2 = 0; t2 < PRE_NT; t2++) for (b = 0; b < PRE_NB; b++) if (used[t2][b]) {   /* simplify */
		const V *v = pre_geo(t2 < 3 ? t2 : t2 + 2, &n);
		double tol = getenv("PRE_FULL") ? 0 : .5 * (lo[t2][b] < .1f ? .1f : lo[t2][b]) / (480 * 1.035);   /* PRE_FULL: nothing left out, for the test */
		char keep[1024];
		nl = pv_lines(t2, start, len);
		memset(keep, 0, sizeof keep);
		for (j = 0; j < nl; j++) { keep[start[j]] = keep[start[j] + len[j] - 1] = 1; dp(v, start[j], start[j] + len[j] - 1, tol, keep); }
		for (j = 0; j < nl; j++) {
			bl[t2][b][j][0] = bn[t2][b];
			for (i = start[j]; i < start[j] + len[j]; i++) if (keep[i]) bi[t2][b][bn[t2][b]++] = i;
			bl[t2][b][j][1] = bn[t2][b] - bl[t2][b][j][0];
		}
		bln[t2][b] = nl;
		fprintf(stderr, "precalc: table %d band %2d (alt from %7.1f km): %4d of %4d points\n", t2, b, lo[t2][b], bn[t2][b], n);
	}
	/* every tick: where the lines are */
	for (t = 0; t <= DEMO_TICKS; t++) {
		slot = t / PRE_SLOT;
		mod_tick();
		scene_draw(t);
		memset(fb, 0, W * H);
		pre_state(o);
		for (t2 = 0; t2 < PRE_NT; t2++) {
			const V *v = pre_geo(t2 < 3 ? t2 : t2 + 2, &n);
			int *x = bi[t2][band[slot]];
			P2 pa = { 0, 0, 0 }, pb;
			if (!pv_drawn(t2, o[14])) continue;
			for (j = 0; j < bln[t2][band[slot]]; j++) {
				int s0 = bl[t2][band[slot]][j][0], c = bl[t2][band[slot]][j][1], ha = 0, hb;
				for (i = s0; i < s0 + c; i++, pa = pb, ha = hb) {
					pb = proj(pre_wobble(v[x[i]]));
					hb = t2 >= 3 || pre_viss(v[x[i]]) > 0;
					if (i > s0 && ha && hb && seen(pa, pb)) mark[t2][i] = 1;    /* the line i-1 .. i */
				}
			}
		}
		if ((t + 1) % PRE_SLOT && t < DEMO_TICKS) continue;
		for (t2 = 0; t2 < PRE_NT; t2++) {   /* the slot is done: its runs */
			b = band[slot];
			at[slot * PRE_NT + t2] = nrun;
			for (j = 0; j < bln[t2][b]; j++) {
				int s0 = bl[t2][b][j][0], c = bl[t2][b][j][1];
				for (i = s0 + 1; i < s0 + c; i++) if (mark[t2][i]) {
					int e = i;
					while (e + 1 < s0 + c && mark[t2][e + 1]) e++;
					run[nrun].first = i - 1; run[nrun++].count = e - i + 2;
					after += e - i + 1;
					i = e;
				}
			}
			memset(mark[t2], 0, sizeof mark[t2]);
		}
	}
	at[(DEMO_TICKS / PRE_SLOT + 1) * PRE_NT] = nrun;
	(void)before;
	fprintf(stderr, "precalc: %u runs, %d lines in all slots\n", nrun, after);
	res.nrun = nrun;
}
}

int main(int argc, char **argv)
{
	static u8 mod[1 << 20];
	static PreCam cam[DEMO_TICKS / 2 + 1];
	static const char *gname[3] = { "pre_grid1", "pre_grid5", "pre_grid15" };
	int box[3][4] = { { 99999, -99999, 99999, -99999 }, { 99999, -99999, 99999, -99999 }, { 99999, -99999, 99999, -99999 } };
	FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
	static float alts[DEMO_TICKS / 2 + 1];
	struct { unsigned nrun, *at; PreRun *run; unsigned char *band, *used; int *bi, *bn; } vis;
	long t;
	int pa[2], pb[2], pid;
	int i, k, n;
	real o[16];

	if (!f || !mod_init(mod, fread(mod, 1, sizeof mod, f))) { fprintf(stderr, "precalc: no module\n"); return 1; }
	W = 64; H = 48;
	fb = calloc(W, H); cell = calloc(W / 16, H);
	gfx_init(); scene_init();
	if (pipe(pa) || pipe(pb) || (pid = fork()) < 0) return 1;
	if (!pid) {                             /* the child: the alts of the parent's pass, then every tick once more */
		xfer(pa[0], alts, sizeof alts, 0);
		vispass(mod, alts, o);
		xfer(pb[1], &res, sizeof res, 1);
		_exit(0);
	}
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
		alts[t >> 1] = o[14];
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

	xfer(pa[1], alts, sizeof alts, 1);
	xfer(pb[0], &res, sizeof res, 0);
	waitpid(pid, 0, 0);
	vis.nrun = res.nrun; vis.at = res.at; vis.run = res.run; vis.band = res.band; vis.bi = &res.bi[0][0][0]; vis.bn = &res.bn[0][0]; vis.used = &res.used[0][0];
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
	{
		int t2, b;
		static const char *const full[PRE_NT] = { "pre_map_nl", "pre_map_eu", "pre_map_wo", "pre_coast", "pre_river" };
		for (t2 = 0; t2 < PRE_NT; t2++) for (b = 0; b < PRE_NB; b++) if (vis.used[t2 * PRE_NB + b] && vis.bn[t2 * PRE_NB + b] < (pre_geo(t2 < 3 ? t2 : t2 + 2, &n), n)) {
			const V *v = pre_geo(t2 < 3 ? t2 : t2 + 2, &n);
			const int *x = vis.bi + (t2 * PRE_NB + b) * 1024;
			printf("static const int ol%d_%d[][3] = {\n", t2, b);
			for (i = 0; i < vis.bn[t2 * PRE_NB + b]; i++)
				printf("{%d,%d,%d},%s", iround(v[x[i]].x * PRE_M), iround(v[x[i]].y * PRE_M), iround(v[x[i]].z * PRE_M), i % 6 == 5 ? "\n" : "");
			printf("};\n");
		}
		printf("const PreOl pre_ol[PRE_NT][PRE_NB] = {\n");
		for (t2 = 0; t2 < PRE_NT; t2++) {
			printf("{");
			for (b = 0; b < PRE_NB; b++)
				if (!vis.used[t2 * PRE_NB + b]) printf("{0,0},");
				else if (vis.bn[t2 * PRE_NB + b] < (pre_geo(t2 < 3 ? t2 : t2 + 2, &n), n)) printf("{ol%d_%d,%d},", t2, b, vis.bn[t2 * PRE_NB + b]);
				else printf("{%s,%d},", full[t2], n);       /* nothing to leave out: the full table */
			printf("},\n");
		}
		printf("};\nconst unsigned char pre_band[DEMO_TICKS / PRE_SLOT + 1] = {\n");
		for (i = 0; i <= DEMO_TICKS / PRE_SLOT; i++) printf("%d,%s", vis.band[i], i % 32 == 31 ? "\n" : "");
		printf("};\nconst unsigned pre_vis_at[(DEMO_TICKS / PRE_SLOT + 1) * PRE_NT + 1] = {\n");
		for (i = 0; i <= (DEMO_TICKS / PRE_SLOT + 1) * PRE_NT; i++) printf("%u,%s", vis.at[i], i % 16 == 15 ? "\n" : "");
		printf("};\nconst PreRun pre_vis[] = {\n");
		for (i = 0; i < (int)vis.nrun; i++) printf("{%d,%d},%s", vis.run[i].first, vis.run[i].count, i % 12 == 11 ? "\n" : "");
		printf("{0,0}};\n");
	}
	return 0;
}
