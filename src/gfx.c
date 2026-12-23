#include "gfx.h"
#ifdef SOFT
#include "pre.h"
#endif
#define NEAR 0.08f

#ifndef COPY                            /* the other copies share these */
int W, H;
u8 *fb, *cell;
#endif
real fogfar = 20, fogk = 1 / 400.f, shear[32], pen = 1, penw;
int shearing;
V camR, camU, camF, camE;
#ifdef HOST
long st_steps, st_lines, st_verts;
#define STAT(x) (x)
#else
#define STAT(x)
#endif

static real sintab[1025], focal;
#ifdef PRECALC
real pre_focal(void) { return focal; }
#endif
#ifdef SOFT
static int cax[3][3];                   /* camR, camU, camF in 2.30 */
static real halfW, halfH, fullH;
static int eyei[3], sfar, shear16[32], fogrec, h480, okx16, oky16;    /* 2^48 / fogf16; H / 480, the outcode's slopes in 16.16 */
int focal16;   /* the integer camera: eye in 1/16 m, focal 16.16 */
int fogf16;
short sini[1024];
SHARED DLine dl[2][DL_MAX];                     /* amiga.c's blitter path reads these */
SHARED int dl_n[2], dl_cur, dl_keep;
int layer = LY_NODE;
#ifdef HOST
int st_lvl8;
real st_lvlx;
#endif
#endif
#ifdef __cplusplus
unsigned xf_sqrt0[768];
void xf_init(void)
{
	for (int i = 0; i < 768; i++) {
		unsigned u = (unsigned)(2 * i + 513) << 20, r = 0, b = 1u << 30;   /* the middle of its range */
		for (; b; b >>= 2)                      /* the integer root, bit by bit */
			if (u >= r + b) { u -= r + b; r = (r >> 1) + b; } else r >>= 1;
		xf_sqrt0[i] = r << 15;
	}
}
#endif
static long rowoff[1024];
static u8 share[16][16];                /* [level][fraction]: what the second pixel gets */

real sn(real a) { return sintab[ftoi(a * (1024 / 6.2831853f)) & 1023]; }
real cs(real a) { return sintab[(ftoi(a * (1024 / 6.2831853f)) + 256) & 1023]; }

void gfx_init(void)
{
	int i;
#ifdef __cplusplus
	xf_init();
#endif
	for (i = 0; i <= 256; i++) {            /* a quarter by its series, then mirrored */
		real x = (real)i * (1.5707963f / 256), q = x * x;
		real s = x * (1 - q / 6 * (1 - q / 20 * (1 - q / 42 * (1 - q / 72))));
		sintab[i] = sintab[512 - i] = s;
		sintab[512 + i] = sintab[1024 - i] = -s;
	}
	for (i = 0; i < H; i++) rowoff[i] = (long)i * W;
#ifdef SOFT
	for (i = 0; i < 1024; i++) sini[i] = fixs(sintab[i], 14);
#endif
	for (i = 0; i < 256; i++) share[i >> 4][i & 15] = (i >> 4) * (i & 15) >> 4;
}

void camera(V eye, V at, V up, real roll, real zoom)
{
	V r, u;
	real c = cs(roll), s = sn(roll);
	camE = eye;
	camF = unit(sub(at, eye));
	r = unit(cross(up, camF));
	u = cross(camF, r);
	camR = add(mul(r, c), mul(u, s));
	camU = sub(mul(u, c), mul(r, s));
	focal = H * zoom;
#ifdef SOFT
	{
		const V *a[3] = { &camR, &camU, &camF };
		int i;
		for (i = 0; i < 3; i++) {
			cax[i][0] = fixs(a[i]->x, 30); cax[i][1] = fixs(a[i]->y, 30); cax[i][2] = fixs(a[i]->z, 30);
		}
		halfW = (real)W * .5f; halfH = (real)H * .5f; fullH = H;
	}
#endif
}

#ifdef SOFT
/* the camera from the PC's table (pre.h): eye in 1/16 m, axes in 2.14; then turned by roll, as camera() */
void camera_pre(const int *eye, const short *ax, real roll, real zoom)
{
	V *a[3] = { &camR, &camU, &camF }, r;
	real c = cs(roll), s = sn(roll);
	int i;
	camE = v3(xfloat::mk(eye[0], 0) / PRE_M, xfloat::mk(eye[1], 0) / PRE_M, xfloat::mk(eye[2], 0) / PRE_M);     /* / PRE_M: 30 bits, a float constant has 24 */
	for (i = 0; i < 3; i++) *a[i] = v3(xfloat::mk(ax[i * 3], -14), xfloat::mk(ax[i * 3 + 1], -14), xfloat::mk(ax[i * 3 + 2], -14));
	r = camR;
	camR = add(mul(r, c), mul(camU, s));
	camU = sub(mul(camU, c), mul(r, s));
	for (i = 0; i < 3; i++) { cax[i][0] = fixs(a[i]->x, 30); cax[i][1] = fixs(a[i]->y, 30); cax[i][2] = fixs(a[i]->z, 30); }
	for (i = 0; i < 3; i++) eyei[i] = eye[i];
	focal = H * zoom;
	focal16 = fixs(focal, 16);
	for (sfar = 0; sfar < 20 && !(focal16 >> (29 - sfar)); sfar++) ;     /* |x| < z << sfar: x * focal / z fits */
	halfW = (real)W * .5f; halfH = (real)H * .5f; fullH = H;
}
/* d = p - eye in xfloat, then its three parts to one exponent and the dot products in integers */
static inline int align(real v, int e) { int k = e - v.e; return !v.m || k > 31 ? 0 : v.m >> k; }
V toview(V d)
{
	V o;
	int e = -999, x, y, z;
	if (d.x.m) e = d.x.e;
	if (d.y.m && d.y.e > e) e = d.y.e;
	if (d.z.m && d.z.e > e) e = d.z.e;
	x = align(d.x, e); y = align(d.y, e); z = align(d.z, e);
	o.x = xfloat::mk(dot30(x, y, z, cax[0]), e + 2);
	o.y = xfloat::mk(dot30(x, y, z, cax[1]), e + 2);
	o.z = xfloat::mk(dot30(x, y, z, cax[2]), e + 2);
	return o;
}

void frame_pre(void)
{
	int i;
	fogf16 = km16(fogfar);
	fogrec = fogf16 >= 1 << 18 ? (int)xf_divu(1 << 16, 0, fogf16) : 0;   /* under 2^30; the scene's fogfar is 20 km or more */
	h480 = (H << 16) / 480;
	okx16 = muldiv(W / 2 + 8 + (shearing ? W / 8 : 0), 1 << 16, focal16 >> 16);  /* 8 px out, and the shear's band */
	oky16 = muldiv(H / 2 + 8, 1 << 16, focal16 >> 16);
	for (i = 0; i < 32; i++) shear16[i] = fixs(shear[i], 16);
}
void viewi(Vi p, int *o)
{
	int dx = p.x - eyei[0], dy = p.y - eyei[1], dz = p.z - eyei[2];
	o[0] = dotv(dx, dy, dz, cax[0]); o[1] = dotv(dx, dy, dz, cax[1]); o[2] = dotv(dx, dy, dz, cax[2]);
}
void viewdi(V d, int *o)
{
	int dx = km16(d.x), dy = km16(d.y), dz = km16(d.z);
	o[0] = dotv(dx, dy, dz, cax[0]); o[1] = dotv(dx, dy, dz, cax[1]); o[2] = dotv(dx, dy, dz, cax[2]);
}
static int lov[3];                              /* lo(): the local origin in view space */
void lo_set(V at) { viewi(tovi(at), lov); }
P2i lo(int dx, int dy, int dz)
{
	int v[3] = { lov[0] + dotv(dx, dy, dz, cax[0]), lov[1] + dotv(dx, dy, dz, cax[1]), lov[2] + dotv(dx, dy, dz, cax[2]) };
	return projvi(v);
}
/* a whole object by the view: a sphere against the four sides and the near plane, so none of its
   lines is set up or projected when it is off screen. Conservative: r * 2 covers the sphere's
   slant to a side up to 60 degrees off the axis, s pixels the pens and text, the shear its band */
int seenv(const int *v, int r, int s)
{
	int ax = v[0] < 0 ? -v[0] : v[0], ay = v[1] < 0 ? -v[1] : v[1];
	if (v[2] + r <= NEARI) return 0;        /* behind */
	if (v[2] - r <= NEARI || v[2] >= 1 << 29) return 1;      /* round the eye, or far: keep */
	if (shearing) s += W / 8;
	return ax - 2 * r <= muldiv(v[2], (W / 2 + s) << 16, focal16) && ay - 2 * r <= muldiv(v[2], (H / 2 + s) << 16, focal16);
}
/* outside one side by 8 px or more: a line with both ends out on the same side is one line2i() drops */
int outi(const int *v)
{
	int z = v[2], o = 0, xl, yl;
	if (z <= NEARI || z >= 1 << 28) return 0;
	xl = mul16(z, okx16); yl = mul16(z, oky16);
	if (v[0] < -xl) o = 1; else if (v[0] > xl) o = 2;
	if (v[1] < -yl) o |= 4; else if (v[1] > yl) o |= 8;
	return o;
}
void unviewi(const int *v, int *o)
{
	int k;
	for (k = 0; k < 3; k++) { int c[3] = { cax[0][k], cax[1][k], cax[2][k] }; o[k] = eyei[k] + dotv(v[0], v[1], v[2], c); }
}
void viewd30(const int *d, int *o) { o[0] = dotv(d[0], d[1], d[2], cax[0]); o[1] = dotv(d[0], d[1], d[2], cax[1]); o[2] = dotv(d[0], d[1], d[2], cax[2]); }
int seeni(Vi p, int r, int s) { int v[3]; viewi(p, v); return seenv(v, r, s); }
int lo_seen(int r, int s) { return seenv(lov, r, s); }
P2i proji(Vi p)
{
	int v[3];
	STAT(st_verts++);
	viewi(p, v);
	return projvi(v);
}
P2i projvi(const int *v)
{
	P2i o = { v[0], v[1], v[2], 0 };
	if (o.z > NEARI) {
		int ax = o.x < 0 ? -o.x : o.x, ay = o.y < 0 ? -o.y : o.y;
		if ((ax >> sfar) >= o.z || (ay >> sfar) >= o.z) o.far = 1;
		else {
			o.x = (W << 15) + muldiv(o.x, focal16, o.z);
			o.y = (H << 15) - muldiv(o.y, focal16, o.z);
			if (shearing && o.y > 0 && o.y < H << 16) o.x += shear16[(o.y >> 16) * 32 / H & 31];
		}
	}                                       /* else x, y stay in view space, for the clip */
	return o;
}
P2 top2(P2i p)                           /* for the xfloat path: behind, or far off */
{
	P2 o;
	if (p.z > NEARI && !p.far) { o.x = xfloat::mk(p.x, -16); o.y = xfloat::mk(p.y, -16); o.z = xfloat::mk(p.z, 0) / PRE_M; return o; }
	return projview(v3(xfloat::mk(p.x, 0) / PRE_M, xfloat::mk(p.y, 0) / PRE_M, xfloat::mk(p.z, 0) / PRE_M));
}
static inline int onvi(real v) { return !v.m || v.e <= -14; }   /* |v| < 2^16 km: fits 1/16 m */
P2 proj(V p)
{
	if (onvi(p.x) && onvi(p.y) && onvi(p.z)) return top2(proji(tovi(p)));
	return projview(toview(sub(p, camE)));
}
void linepi(P2i a, P2i b, int hue, int lvl8)
{
	static real kp, kw;                     /* pen and penw as last seen, in 16.16 and 1/16 m */
	static int kp16, kw16;
	int z, t, pen16, xm = (W - 1) << 16, ym = (H - 1) << 16;
	if (a.z <= NEARI && b.z <= NEARI) return;
	if (a.far || b.far || a.z <= NEARI || b.z <= NEARI) { linep(top2(a), top2(b), hue, xfloat::mk(lvl8, -8)); return; }
	if ((a.x < 0 && b.x < 0) || (a.y < 0 && b.y < 0) || (a.x > xm && b.x > xm) || (a.y > ym && b.y > ym)) return;   /* off one side: line2i() drops it */
	z = (a.z >> 1) + (b.z >> 1);
	if (z >= fogf16) return;
	t = fogrec ? mulhi(z, fogrec) : muldiv(z, 1 << 16, fogf16);        /* z / fogfar in 16.16 */
	lvl8 = mul16(lvl8, 65536 - mul16(t, t));
	STAT(st_lvl8 = lvl8);
	if (lvl8 < (!dl_keep ? 129 : layer == LY_NODE ? 896 : 384)) return;     /* the layers show no level under 4 (nodes) or 2 */
	if (pen.m != kp.m || pen.e != kp.e) { kp = pen; kp16 = fixs(pen, 16); }
	pen16 = kp16;
	if (penw.m > 0) {                       /* near lines are thick */
		int w;
		if (penw.m != kw.m || penw.e != kw.e) { kw = penw; kw16 = km16(penw); }
		w = muldiv(kw16, 480 << 16, z);
		if (w > pen16) pen16 = w > 4 << 16 ? 4 << 16 : w;
	}
	line2i(a.x, a.y, b.x, b.y, hue, (lvl8 + 128) >> 8, pen16);
}
P2 projview(V v)
{
	P2 o = { v.x, v.y, v.z };
	STAT(st_verts++);
	if (o.z > NEAR) {
		real k = focal / o.z;
		o.x = halfW + o.x * k;
		o.y = halfH - o.y * k;
		if (shearing && o.y > 0 && o.y < fullH) o.x += shear[ftoi(o.y) * 32 / H & 31];
	}                                       /* else x, y stay in view space, for the clip */
	return o;
}
#else
P2 proj(V p)
{
	P2 o;
	V d = sub(p, camE);
	STAT(st_verts++);
	o.z = dot(d, camF);
	o.x = dot(d, camR); o.y = dot(d, camU);
	if (o.z > NEAR) {
		real k = focal / o.z;
		o.x = (real)W * .5f + o.x * k;
		o.y = (real)H * .5f - o.y * k;
		if (shearing && o.y > 0 && o.y < H) o.x += shear[ftoi(o.y) * 32 / H & 31];
	}                                       /* else x, y stay in view space, for the clip */
	return o;
}
#endif

#ifndef SOFT                            /* the copy without FPU: a draw list (dlist.h) */
/* An anti-aliased line: two pixels a step share the level. The brighter pixel
   wins, so crossings stay clean and the order does not matter. */
#define PIX(o, l) do { int l_ = l; u8 *p_ = fb_ + (o); if ((*p_ & 15) < l_) *p_ = base | l_; } while (0)

/* The same for a pen wider than a pixel: a run across the line. f: 16.16 across, o: the start along */
static inline void thickrun(int flat, int n, long o, int f, int g, int base, int l, int wl)
{
	long along = flat ? 1 : W, over = flat ? W : 1;
	const u8 *sh = share[l];
	u8 *const fb_ = fb, *const cell_ = cell;
	do {
		int c = l - sh[f >> 12 & 15], r = wl - c;
		long q = o + (flat ? rowoff[f >> 16] : f >> 16);
		cell_[q >> 4] = 1; PIX(q, c);
		do {
			q += over; cell_[q >> 4] = 1;
			PIX(q, r < l ? r : l);
		} while ((r -= l) > 0);
		f += g; o += along;
	} while (--n >= 0);
}
/* one pixel along x, the level shared with the pixel below */
static inline void flatrun(int x, int n, int f, int g, int base, int l)
{
	const u8 *sh = share[l];
	u8 *const fb_ = fb, *const cell_ = cell;
	int wc = W >> 4;
	do {
		int a = sh[f >> 12 & 15];
		long o = rowoff[f >> 16] + x++, c = o >> 4;
		cell_[c] = 1; cell_[c + wc] = 1;
		PIX(o, l - a);
		if (a) PIX(o + W, a);
		f += g;
	} while (--n >= 0);
}
/* one pixel along y, shared with the one to the right */
static inline void steeprun(long o, int n, int f, int g, int base, int l)
{
	const u8 *sh = share[l];
	u8 *const fb_ = fb, *const cell_ = cell;
	do {
		int a = sh[f >> 12 & 15];
		long q = o + (f >> 16);
		cell_[q >> 4] = 1; cell_[(q + 1) >> 4] = 1;
		PIX(q, l - a);
		if (a) PIX(q + 1, a);
		f += g; o += W;
	} while (--n >= 0);
}

static void thick(real x0, real y0, real x1, real y1, int base, int l, real w)
{
	real dx = x1 - x0, dy = y1 - y0, ax = fabsr(dx), ay = fabsr(dy), k, t;
	int flat = ax >= ay, n, f, g, wl;
	long o, along = flat ? 1 : W;

	if (!flat) { t = x0; x0 = y0; y0 = t; t = x1; x1 = y1; y1 = t; t = dx; dx = dy; dy = t; t = ax; ax = ay; ay = t; }
	if (dx < 0) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dx = -dx; dy = -dy; }
	wl = ftoi(w * l * (1 + .41f * ay / (ax + .01f)));       /* a run across is longer on a diagonal */
	y0 -= (w - 1) * .5f;
	n = ftoi(x0); o = n * along;
	k = dx > .01f ? dy / dx : 0;
	f = ftoi((y0 + k * (n - x0)) * 65536); g = ftoi(k * 65536);
	n = ftoi(x1) - n;
	STAT(st_steps += (int)((n + 1) * w));
	thickrun(flat, n, o, f, g, base, l, wl);
}

#ifdef LEAN                             /* the integer line2() below, and this for points far off */
static void line2r(real x0, real y0, real x1, real y1, int hue, real lvl)
#else
void line2(real x0, real y0, real x1, real y1, int hue, real lvl)
#endif
{
	real w = pen > 1.2f ? pen * H * (1 / 480.f) : 1, m = w > 1 ? 2 + w : 1;
	/* a wide pen sticks out across the line, not along it */
	const int flat = fabsr(x1 - x0) >= fabsr(y1 - y0);
	const real nx = flat ? 1 : m, ny = flat ? m : 1, mx = W - 1 - nx, my = H - 1 - ny;
	real dx, dy, k, t;
	int base = hue << 4, l = ftoi(lvl), n, f, g;

	if (l < 1) return;
	if (l > 15) l = 15;
	if ((x0 < nx && x1 < nx) || (y0 < ny && y1 < ny) || (x0 > mx && x1 > mx) || (y0 > my && y1 > my)) return;
#define CLIP(a0, b0, a1, b1, lim, op) \
	if (a0 op lim) { b0 += (b1 - b0) * (lim - a0) / (a1 - a0); a0 = lim; } \
	else if (a1 op lim) { b1 += (b0 - b1) * (lim - a1) / (a0 - a1); a1 = lim; }
	CLIP(x0, y0, x1, y1, nx, <) CLIP(x0, y0, x1, y1, mx, >)
	if ((y0 < ny && y1 < ny) || (y0 > my && y1 > my)) return;
	CLIP(y0, x0, y1, x1, ny, <) CLIP(y0, x0, y1, x1, my, >)

	dx = x1 - x0; dy = y1 - y0;
	STAT(st_lines++);
	if (w > 1) { thick(x0, y0, x1, y1, base, l, w); return; }
	if (fabsr(dx) >= fabsr(dy)) {
		int x;
		if (dx < 0) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dx = -dx; dy = -dy; }
		x = ftoi(x0); n = ftoi(x1) - x;
		k = dx > .01f ? dy / dx : 0;
		f = ftoi((y0 + k * (x - x0)) * 65536); g = ftoi(k * 65536);
		STAT(st_steps += n + 1);
		flatrun(x, n, f, g, base, l);
	} else {
		long o;
		if (dy < 0) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dx = -dx; dy = -dy; }
		n = ftoi(y0); o = rowoff[n];
		k = dx / dy;
		f = ftoi((x0 + k * (n - y0)) * 65536); g = ftoi(k * 65536);
		n = ftoi(y1) - n;
		STAT(st_steps += n + 1);
		steeprun(o, n, f, g, base, l);
	}
}
#else
/* a point far off (cut at the near plane): the clip in xfloat, then the draw list */
static void line2r(real x0, real y0, real x1, real y1, int hue, real lvl)
{
	real w = pen > 1.2f ? pen * H * (1 / 480.f) : 1, m = w > 1 ? 2 + w : 1;
	const int flat = fabsr(x1 - x0) >= fabsr(y1 - y0);
	const real nx = flat ? 1 : m, ny = flat ? m : 1, mx = W - 1 - nx, my = H - 1 - ny;
	int l = ftoi(lvl);

	if (l < 1) return;
	if ((x0 < nx && x1 < nx) || (y0 < ny && y1 < ny) || (x0 > mx && x1 > mx) || (y0 > my && y1 > my)) return;
#define CLIP(a0, b0, a1, b1, lim, op) \
	if (a0 op lim) { b0 += (b1 - b0) * (lim - a0) / (a1 - a0); a0 = lim; } \
	else if (a1 op lim) { b1 += (b0 - b1) * (lim - a1) / (a0 - a1); a1 = lim; }
	CLIP(x0, y0, x1, y1, nx, <) CLIP(x0, y0, x1, y1, mx, >)
	if ((y0 < ny && y1 < ny) || (y0 > my && y1 > my)) return;
	CLIP(y0, x0, y1, x1, ny, <) CLIP(y0, x0, y1, x1, my, >)
	line2i(fixs(x0, 16), fixs(y0, 16), fixs(x1, 16), fixs(y1, 16), hue, l, fixs(pen, 16));
}
#endif

#ifdef LEAN
/* On a slower CPU the line is set up in 16.16 fixed point: reject, clip and slope are a few muls.l and
   divs.l. A point 8192 pixels or more off (cut at the near plane) takes line2r(). */
static inline int fix16(real v, int *far)
{
#ifdef SOFT
	if (!v.m) return 0;
	if (v.e > -17) { *far = 1; return 0; }  /* |v| >= 8192 */
	v.e += 16;
	return ftoi(v);
#else
	if (!(fabsr(v) < 8192)) { *far = 1; return 0; }
	return ftoi(v * 65536);
#endif
}
static inline int abs_(int a) { return a < 0 ? -a : a; }

#ifndef SOFT
static void thicki(int x0, int y0, int x1, int y1, int base, int l, int w)
{
	int dx = x1 - x0, dy = y1 - y0, ax = abs_(dx), ay = abs_(dy), flat = ax >= ay, n, f, g, wl, t;

	if (!flat) { t = x0; x0 = y0; y0 = t; t = x1; x1 = y1; y1 = t; t = dx; dx = dy; dy = t; t = ax; ax = ay; ay = t; }
	if (dx < 0) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dx = -dx; dy = -dy; }
	wl = (mul16(w * l, 65536 + mul16(muldiv(ay, 65536, ax + 655), 26870)) + 32768) >> 16;   /* longer on a diagonal: 1 + .41 ay / ax */
	y0 -= (w - 65536) >> 1;
	n = (x0 + 32768) >> 16;
	g = dx > 655 ? muldiv(dy, 65536, dx) : 0;
	f = y0 + mul16(g, (n << 16) - x0);
	t = ((x1 + 32768) >> 16) - n;
	STAT(st_steps += (long)(t + 1) * w >> 16);
	thickrun(flat, t, (long)n * (flat ? 1 : W), f, g, base, l, wl);
}
#endif

#ifdef SOFT
void line2(real fx0, real fy0, real fx1, real fy1, int hue, real lvl)
{
	int far = 0, x0 = fix16(fx0, &far), y0 = fix16(fy0, &far), x1 = fix16(fx1, &far), y1 = fix16(fy1, &far), l = ftoi(lvl);
	if (l < 1) return;
	if (far) { line2r(fx0, fy0, fx1, fy1, hue, lvl); return; }
	line2i(x0, y0, x1, y1, hue, l, fixs(pen, 16));
}
/* clipped as the line of the other copies, then to whole pixels into the draw list */
void line2i(int x0, int y0, int x1, int y1, int hue, int l, int pen16)
{
	int w, m, flat, nx, ny, mx, my, n = dl_n[dl_cur];
	DLine *d;

	if (l < (!dl_keep ? 1 : layer == LY_NODE ? 4 : 2)) return;       /* as linepi() */
	if (l > 15) l = 15;
	w = pen16 > 78643 ? mul16(pen16, h480) : 65536;     /* pen > 1.2 */
	m = w > 65536 ? 2 * 65536 + w : 65536;
	flat = abs_(x1 - x0) >= abs_(y1 - y0);
	nx = flat ? 65536 : m; ny = flat ? m : 65536; mx = ((W - 1) << 16) - nx; my = ((H - 1) << 16) - ny;
	if ((x0 < nx && x1 < nx) || (y0 < ny && y1 < ny) || (x0 > mx && x1 > mx) || (y0 > my && y1 > my)) return;
#define CLIPI(a0, b0, a1, b1, lim, op) \
	if (a0 op lim) { b0 += muldiv(b1 - b0, lim - a0, a1 - a0); a0 = lim; } \
	else if (a1 op lim) { b1 += muldiv(b0 - b1, lim - a1, a0 - a1); a1 = lim; }
	CLIPI(x0, y0, x1, y1, nx, <) CLIPI(x0, y0, x1, y1, mx, >)
	if ((y0 < ny && y1 < ny) || (y0 > my && y1 > my)) return;
	CLIPI(y0, x0, y1, x1, ny, <) CLIPI(y0, x0, y1, x1, my, >)
	if (n >= DL_MAX) return;
	STAT(st_lines++);
	d = &dl[dl_cur][n]; dl_n[dl_cur] = n + 1;
	d->x0 = (x0 + 32768) >> 16; d->y0 = (y0 + 32768) >> 16; d->x1 = (x1 + 32768) >> 16; d->y1 = (y1 + 32768) >> 16;
	w = (w + 32768) >> 16;
	d->hue = hue; d->lvl = l; d->layer = layer; d->w = w < 1 ? 1 : w > 4 ? 4 : w;
}

/* a line of the list into fb: one pixel a step, w of them across; the brighter level wins */
static void plot1(int x0, int y0, int x1, int y1, int v)
{
	int dx = x1 - x0, dy = y1 - y0, ax = abs_(dx), ay = abs_(dy), sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -W : W, e, n;
	long o = (long)y0 * W + x0;
	u8 *const f = fb, *const c = cell;
	if (ax >= ay) {
		STAT(st_steps += ax + 1);
		for (e = ax >> 1, n = ax; n >= 0; n--, o += sx) {
			if ((f[o] & 15) < (v & 15)) f[o] = v;
			c[o >> 4] = 1;
			if ((e -= ay) < 0) { e += ax; o += sy; }
		}
	} else {
		STAT(st_steps += ay + 1);
		for (e = ay >> 1, n = ay; n >= 0; n--, o += sy) {
			if ((f[o] & 15) < (v & 15)) f[o] = v;
			c[o >> 4] = 1;
			if ((e -= ax) < 0) { e += ay; o += sx; }
		}
	}
}
void dl_plot(const DLine *l, int n)
{
	for (; n--; l++) {
		int k = -((l->w - 1) >> 1), e = k + l->w, v = l->hue << 4 | l->lvl;
		if (abs_(l->x1 - l->x0) >= abs_(l->y1 - l->y0))
			for (; k < e; k++) plot1(l->x0, l->y0 + k, l->x1, l->y1 + k, v);
		else
			for (; k < e; k++) plot1(l->x0 + k, l->y0, l->x1 + k, l->y1, v);
	}
}
#else
void line2(real fx0, real fy0, real fx1, real fy1, int hue, real lvl)
{
	int far = 0, x0 = fix16(fx0, &far), y0 = fix16(fy0, &far), x1 = fix16(fx1, &far), y1 = fix16(fy1, &far);
	int l = ftoi(lvl), base = hue << 4, w, m, flat, nx, ny, mx, my, dx, dy, n, f, g, t;

	if (l < 1) return;
	if (far) { line2r(fx0, fy0, fx1, fy1, hue, lvl); return; }
	if (l > 15) l = 15;
	w = pen > 1.2f ? fix16(pen * H * (1 / 480.f), &far) : 65536;
	m = w > 65536 ? 2 * 65536 + w : 65536;
	flat = abs_(x1 - x0) >= abs_(y1 - y0);
	nx = flat ? 65536 : m; ny = flat ? m : 65536; mx = ((W - 1) << 16) - nx; my = ((H - 1) << 16) - ny;
	if ((x0 < nx && x1 < nx) || (y0 < ny && y1 < ny) || (x0 > mx && x1 > mx) || (y0 > my && y1 > my)) return;
#define CLIPI(a0, b0, a1, b1, lim, op) \
	if (a0 op lim) { b0 += muldiv(b1 - b0, lim - a0, a1 - a0); a0 = lim; } \
	else if (a1 op lim) { b1 += muldiv(b0 - b1, lim - a1, a0 - a1); a1 = lim; }
	CLIPI(x0, y0, x1, y1, nx, <) CLIPI(x0, y0, x1, y1, mx, >)
	if ((y0 < ny && y1 < ny) || (y0 > my && y1 > my)) return;
	CLIPI(y0, x0, y1, x1, ny, <) CLIPI(y0, x0, y1, x1, my, >)

	dx = x1 - x0; dy = y1 - y0;
	STAT(st_lines++);
	if (w > 65536) { thicki(x0, y0, x1, y1, base, l, w); return; }
	if (abs_(dx) >= abs_(dy)) {
		if (dx < 0) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dx = -dx; dy = -dy; }
		t = (x0 + 32768) >> 16; n = ((x1 + 32768) >> 16) - t;
		g = dx > 655 ? muldiv(dy, 65536, dx) : 0;
		f = y0 + mul16(g, (t << 16) - x0);
		STAT(st_steps += n + 1);
		flatrun(t, n, f, g, base, l);
	} else {
		if (dy < 0) { t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dx = -dx; dy = -dy; }
		t = (y0 + 32768) >> 16; n = ((y1 + 32768) >> 16) - t;
		g = dy ? muldiv(dx, 65536, dy) : 0;
		f = x0 + mul16(g, (t << 16) - y0);
		STAT(st_steps += n + 1);
		steeprun(rowoff[t], n, f, g, base, l);
	}
}
#endif
#endif

#ifdef SOFT
static inline int on16(real v) { return !v.m || v.e <= -16; }   /* |v| < 2^14: fits 16.16 */
#endif
void linep(P2 a, P2 b, int hue, real lvl)
{
#ifdef SOFT                                     /* both ends in front and on a 16.16 screen: the integer path */
	if (a.z > NEAR && b.z > NEAR && on16(a.x) && on16(a.y) && on16(b.x) && on16(b.y) && on16(a.z) && on16(b.z)) {
		P2i p = { fixs(a.x, 16), fixs(a.y, 16), km16(a.z), 0 }, q = { fixs(b.x, 16), fixs(b.y, 16), km16(b.z), 0 };
		linepi(p, q, hue, fixs(lvl, 8));
		return;
	}
#endif
	real z = (a.z + b.z) * .5f;
	if (a.z <= NEAR && b.z <= NEAR) return;
	if (a.z <= NEAR || b.z <= NEAR) {       /* one end is behind: cut at the near plane */
		P2 *n = a.z <= NEAR ? &a : &b, *f = a.z <= NEAR ? &b : &a;
		real k = f->z / focal, vx = (f->x - (real)W * .5f) * k, vy = ((real)H * .5f - f->y) * k;
		real t = (NEAR * 1.01f - n->z) / (f->z - n->z), q = focal / (NEAR * 1.01f);
		n->x = (real)W * .5f + (n->x + (vx - n->x) * t) * q;
		n->y = (real)H * .5f - (n->y + (vy - n->y) * t) * q;
	}
	if (z >= fogfar) return;
#ifdef LEAN
	lvl *= 1 - z * z * fogk;                /* a divide less; the FPU copy keeps its exact levels */
#if defined(SOFT) && defined(HOST)
	st_lvlx = lvl;
#endif
#else
	lvl *= 1 - z * z / (fogfar * fogfar);
#endif
	if (lvl > .5f) {
		real keep = pen, w;
		if (penw > 0 && (w = penw * 480 / z) > pen) pen = w > 4 ? 4 : w;   /* near lines are thick */
		line2(a.x, a.y, b.x, b.y, hue, lvl);
		pen = keep;
	}
}

void line3(V a, V b, int hue, real lvl) { linep(proj(a), proj(b), hue, lvl); }

/* The font: pen strokes on a 4 x 6 grid, "xy" pairs, a space lifts the pen;
   y 0 is the base line. */
static const char *glyph(int c)
{
	switch (c) {
	case 'd': return "46401001021343";
	case 'e': return "024243341403011040";
	case 'A': return "0004264440 0242";
	case 'B': return "00063645443303 3342413000";
	case 'C': return "4536160501103041";
	case 'D': return "00062644422000";
	case 'E': return "46060040 0333";
	case 'F': return "000646 0333";
	case 'G': return "45361605011030414323";
	case 'H': return "0006 4046 0343";
	case 'I': return "2026";
	case 'J': return "4641301001";
	case 'K': return "0006 460340";
	case 'L': return "060040";
	case 'M': return "0006234640";
	case 'N': return "00064046";
	case 'O': return "103041453616050110";
	case 'P': return "00063645443303";
	case 'Q': return "103041453616050110 2240";
	case 'R': return "00063645443303 2340";
	case 'S': return "453616050413334241301001";
	case 'T': return "0646 2620";
	case 'U': return "060110304146";
	case 'V': return "062046";
	case 'W': return "0610233046";
	case 'X': return "0046 0640";
	case 'Y': return "062346 2320";
	case 'Z': return "06460040";
	case '0': return "103041453616050110";
	case '1': return "152620 1030";
	case '2': return "0516364544010040";
	case '3': return "0516364544334241301001";
	case '4': return "30360242";
	case '5': return "460603334241301001";
	case '6': return "453616050110304142330302";
	case '7': return "064610";
	case '8': return "133342413010010213040516364544 4433";
	case '9': return "011030414536160504133344";
	case '.': return "2021";
	case ',': return "2110";
	case '!': return "2622 2120";
	case '?': return "05163645442322 2120";
	case '-': return "1333";
	case '+': return "1333 2224";
	case ':': return "2122 2425";
	case '/': return "0046";
	case '\'': return "2624";
	case '&': return "40050616250110304142";
	default: return 0;
	}
}

real textw(const char *s, real size)
{
	real w = 0;
	for (; *s; s++) w += *s == 'I' || *s == '.' || *s == '!' || *s == '\'' ? .75f : 1;
	return w * size * .92f;
}

real text(real x, real y, real size, const char *s, int n, int hue, real lvl)
{
	real k = size / 6;
#ifdef SOFT                                     /* on a 16.16 screen: in integers */
	int far = 0, x16 = fix16(x, &far), y16 = fix16(y, &far), k16 = fixs(k, 16), a16 = fixs(size * .92f, 16), l = ftoi(lvl);
	if (!far && l >= 1 && !(k16 >> 22)) {
		int pen16 = fixs(pen, 16);
		for (; *s && n > 0; s++, n--) {
			const char *p = glyph(*s);
			int narrow = *s == 'I' || *s == '.' || *s == '!' || *s == '\'';
			int ox = x16 - (narrow ? k16 : 0);
			for (; p && *p; p += p[2] == ' ' ? 3 : 2)
				if (p[2] && p[2] != ' ')
					line2i(ox + (p[0] - '0') * k16, y16 - (p[1] - '0') * k16, ox + (p[2] - '0') * k16, y16 - (p[3] - '0') * k16, hue, l > 15 ? 15 : l, pen16);
			x16 += narrow ? a16 - (a16 >> 2) : a16;
		}
		return xfloat::mk(x16, -16);
	}
#endif
	for (; *s && n > 0; s++, n--) {
		const char *p = glyph(*s);
		int narrow = *s == 'I' || *s == '.' || *s == '!' || *s == '\'';
		real ox = x - (narrow ? k : 0);
		for (; p && *p; p += p[2] == ' ' ? 3 : 2)
			if (p[2] && p[2] != ' ')
				line2(ox + (p[0] - '0') * k, y - (p[1] - '0') * k,
				      ox + (p[2] - '0') * k, y - (p[3] - '0') * k, hue, lvl);
		x += (narrow ? .75f : 1) * size * .92f;
	}
	return x;
}
