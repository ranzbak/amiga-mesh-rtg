/* fix_test: the integer projection and fog of the copy without FPU (src/fix.h) against the same camera in
   double precision (xfloat keeps about 27 bits: 30 cm at 22,000 km, too coarse to judge 1/16 m by). Built as
   C++ -DHOST -DSOFT with src/gfx.c and build/pre.c. 100,000 points from 50 m to 60,000 km in front of
   cameras of the table: on-screen x, y within 0.25 px, depth within 0.1 %. 10,000 lines: the level after
   the fog within 1/16. Exit 1 if over a limit. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "gfx.h"
#include "pre.h"

static double rnd(void) { return rand() / (RAND_MAX + 1.0); }
static double d(real x) { return x.m * ldexp(1, x.e); }
static double ax[3][3], foc;
static int eye[3];
/* the exact projection of an integer point: x, y on the screen, z in km */
static void proj_d(Vi p, double *o)
{
	double q[3] = { (p.x - eye[0]) / 16000., (p.y - eye[1]) / 16000., (p.z - eye[2]) / 16000. }, v[3];
	for (int k = 0; k < 3; k++) v[k] = q[0] * ax[k][0] + q[1] * ax[k][1] + q[2] * ax[k][2];
	o[0] = W * .5 + v[0] * foc / v[2]; o[1] = H * .5 - v[1] * foc / v[2]; o[2] = v[2];
}

int main(void)
{
	double px = 0, pz = 0, lv = 0;
	long n = 0, nl = 0, i;
	W = 320; H = 256;
	fb = (u8 *)calloc(W, H); cell = (u8 *)calloc(W / 16, H);
	gfx_init();
	srand(7);
	for (i = 0; i < 110000; i++) {
		const PreCam *c = &pre_cam[rand() % (DEMO_TICKS / 2)];
		double dist = 0.05 * pow(1.2e6, rnd()), u = rnd() * 2 - 1, v = rnd() * 2 - 1, zoom = 1 + rnd() * .04, a[3], b[3], dir[3], f;
		const V *axv[3] = { &camR, &camU, &camF };
		Vi pi, qi;
		camera_pre(&c->ex, c->ax, xfloat(rnd() * .2 - .1), xfloat(zoom));
		for (int k = 0; k < 3; k++) { ax[k][0] = d(axv[k]->x); ax[k][1] = d(axv[k]->y); ax[k][2] = d(axv[k]->z); eye[k] = (&c->ex)[k]; }
		foc = H * zoom;
		fogfar = xfloat(fmin(dist * (1.2 + rnd() * 3), 67220));     /* the scene's: 20 + alt * 3.2, alt up to 21,000 km */
		fogk = 1 / (fogfar * fogfar); pen = 1; penw = 0;
		frame_pre();
		for (int k = 0; k < 3; k++) dir[k] = ax[2][k] + ax[0][k] * u * .7 + ax[1][k] * v * .55;
		f = dist * 16000 / sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
		pi.x = eye[0] + lround(dir[0] * f); pi.y = eye[1] + lround(dir[1] * f); pi.z = eye[2] + lround(dir[2] * f);
		proj_d(pi, a);
		P2i ai = proji(pi);
		if (i < 100000) {                       /* a point */
			if (ai.far || a[2] < .0808 || !(a[0] > 0 && a[0] < W && a[1] > 0 && a[1] < H)) continue;   /* on the near plane: either side */
			n++;
			if (fabs(ai.x / 65536. - a[0]) > px) px = fabs(ai.x / 65536. - a[0]);
			if (fabs(ai.y / 65536. - a[1]) > px) px = fabs(ai.y / 65536. - a[1]);
			if (fabs(ai.z / 16000. / a[2] - 1) > pz) pz = fabs(ai.z / 16000. / a[2] - 1);
			continue;
		}
		/* a line to a second point near the first */
		f *= rnd() * .3;
		qi.x = pi.x + lround((dir[0] + rnd() - .5) * f); qi.y = pi.y + lround((dir[1] + rnd() - .5) * f); qi.z = pi.z + lround((dir[2] + rnd() - .5) * f);
		proj_d(qi, b);
		{
			int l8 = 256 + rand() % (14 * 256);
			double z = (a[2] + b[2]) * .5, ff = d(fogfar), want = l8 / 256. * (1 - z * z / (ff * ff));
			if (a[2] < .0808 || b[2] < .0808 || z > ff * .999 || want < .6) continue;     /* the near plane, the fog's edge */
			st_lvl8 = -999;
			linepi(ai, proji(qi), 0, l8);
			if (st_lvl8 == -999) continue;      /* the xfloat path: far off */
			nl++;
			if (fabs(st_lvl8 / 256. - want) > lv) lv = fabs(st_lvl8 / 256. - want);
		}
	}
	printf("%ld points: worst x, y %.3f px (limit 0.25), z %.4f %% (limit 0.1 %%)\n", n, px, pz * 100);
	printf("%ld lines: worst level %.4f (limit 0.0625)\n", nl, lv);
	return px > .25 || pz > .001 || lv > .0625 || n < 50000 || nl < 5000;
}
