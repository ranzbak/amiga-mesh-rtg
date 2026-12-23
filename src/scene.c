/* The story. Everything is a function of M, the music position in patterns, and
   of the drum hits the player reports. World units are kilometres: x east,
   z north, y up, the origin is the centre of The Hague; the Earth is a real
   sphere below it. P is the clock of the scenes near The Hague: it stands still
   while the mesh is out in Europe and the world. R is M without the two
   patterns (13.5 to 15.5) in which the hero is alone and gets an answer. */
#include "gfx.h"
#include "scene.h"
#include "player.h"
#include "logos.h"
#include "map.h"
#if defined(SOFT) || defined(PRECALC)
#include "pre.h"
#endif

enum { GREY, AMBER, TEAL, BLUE, GREEN, MAGENTA, VIOLET, ORANGE, YELLOW, PINK, RED, SEA, TEXT, LAND, CITY, TEAR };
enum { I_KICK = 1, I_KSOFT, I_SNARE, I_HAT, I_OHAT, I_ANVIL, I_STAT = 17 };       /* mkmod.py's order */

static const u8 huergb[16][3] = {
	{ 200, 208, 220 }, { 255, 168, 24 }, { 0, 232, 200 }, { 64, 128, 255 }, { 80, 240, 80 },
	{ 255, 64, 208 }, { 160, 96, 255 }, { 255, 112, 32 }, { 255, 232, 48 }, { 255, 128, 168 },
	{ 255, 24, 16 }, { 84, 104, 132 }, { 255, 255, 255 }, { 150, 154, 160 }, { 220, 224, 232 }, { 96, 190, 255 },
};
#ifndef COPY
unsigned char pal[768];
#endif

/* STATS on the Amiga: the copy without FPU times its parts with amiga.c's E clock (sc_clock) */
#if defined(SOFT) && !defined(HOST)
extern "C" { SHARED unsigned long (*sc_clock)(void) = 0; SHARED unsigned long sc_t[20] = { 0 }; }
static unsigned long sc_last;
#define PART_START do { if (sc_clock) sc_last = sc_clock(); } while (0)
#define PART(k) do { if (sc_clock) { unsigned long t_ = sc_clock(); sc_t[k] += t_ - sc_last; sc_last = t_; } } while (0)
#else
#define PART_START
#define PART(k)
#endif
static real M, R, P, T, eKick, eSnare, eAnvil;       /* position, seconds, drum envelopes */
static real sad, glad, calm, alone;                   /* the hero at its lowest; jumping for joy; out of the confusion */
static real sat, wob;                          /* colour left in the world, its wobble */

static real cl(real x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
#ifdef SOFT                                     /* the smooth step in 2.30: one divide, two mulhi */
static real ss(real a, real b, real x)
{
	int u;
	x = (x - a) / (b - a);
	if (x.m <= 0) return 0;
	if (!(x < 1)) return 1;
	u = fixs(x, 30);
	return xfloat::mk(mulhi(mulhi(u, u) << 2, (3 << 28) - (u >> 1)) << 4, -30);
}
#else
static real ss(real a, real b, real x) { x = cl((x - a) / (b - a)); return x * x * (3 - 2 * x); }
#endif
static real win(real a, real b, real f, real x) { return ss(a, a + f, x) * (1 - ss(b - f, b, x)); }
static real fr(real x) { x -= ftoi(x - .5f); return x < 0 ? x + 1 : x >= 1 ? x - 1 : x; }
static real hash(int n) { unsigned i = n * 7919u + 13; i ^= i >> 5; i = i * 6151 + 77; return (real)((i >> 6) & 1023) * (1 / 1024.f); }
#ifdef SOFT
static int hashi(int n) { unsigned i = n * 7919u + 13; i ^= i >> 5; i = i * 6151 + 77; return (i >> 6) & 1023; }   /* hash() * 1024 */
#endif
static real env(int ins, real ticks)
{
	real d = 1 - (mod_ticks - mod_hit[ins]) / ticks;
	return d > 0 ? d * d * mod_hitvol[ins] / 64 : 0;
}

/* ------------------------------------------------------------------ places */
#define LON(l) (((l) - 4.31f) * 68.4f)
#define LAT(l) (((l) - 52.08f) * 111.3f)
#define RE 6371.f
static const V GC = { 0, -RE, 0 };              /* the centre of the Earth */
#ifdef SOFT
static real sindt(real d)                     /* the series: for sinq[] only */
#else
static real sind(real d)                      /* degrees; the table behind sn() is too coarse for maps */
#endif
{
	real x, q;
	d -= 360 * ftoi(d * (1 / 360.f));
	if (d > 90) d = 180 - d; else if (d < -90) d = -180 - d;
	x = d * .017453293f; q = x * x;
	return x * (1 - q / 6 * (1 - q / 20 * (1 - q / 42 * (1 - q / 72 * (1 - q / 110)))));
}
#ifdef SOFT
/* sind() from a quarter wave in 2.30, 1024 steps, linear between: about 2 m on the Earth's radius */
static int sinq[1026];
static real sind(real d)
{
	int a = fixs(d, 16) % (360 << 16), p, i, s, neg;        /* degrees in 16.16: |d| < 32768 */
	if (a > 180 << 16) a -= 360 << 16; else if (a < -(180 << 16)) a += 360 << 16;
	if (a > 90 << 16) a = (180 << 16) - a; else if (a < -(90 << 16)) a = -(180 << 16) - a;
	neg = a < 0; if (neg) a = -a;
	p = muldiv(a, 1024, 90); i = p >> 16;
	s = sinq[i] + mul16(sinq[i + 1] - sinq[i], p & 0xffff);
	return xfloat::mk(neg ? -s : s, -30);
}
#endif
/* a direction from the centre of the Earth; sines and cosines of the longitude from The Hague, and of the latitude */
static V turn(real so, real co, real s, real c)
{
	return v3(c * so, s * .7888701f + c * co * .6145603f, s * .6145603f - c * co * .7888701f);
}
static V globe(real lon, real lat)
{
	return turn(sind(lon - 4.31f), sind(lon + 85.69f), sind(lat), sind(lat + 90));
}
static V surf(real lon, real lat) { return add(GC, mul(globe(lon, lat), RE)); }
static void frame(real lon, real lat, V *u, V *e, V *n)
{
	*u = globe(lon, lat);
	*e = unit(sub(globe(lon + 1, lat), globe(lon - 1, lat)));
	*n = cross(*e, *u);
}

/* four circles of friends: the west, the country, Europe, the world */
enum { NW = 15, NC = NW + 10, NE = NC + 16, NN = NE + 14 };
static const struct { const char *name; real lon, lat; u8 hue; real on; const char *hi; } N[NN] = {
	{ "KIJKDUIN",     4.210f, 52.065f, AMBER,   -1, 0 },
	{ "LEIDSCHENDAM", 4.420f, 52.090f, TEAL,    2.75f, 0 },
	{ "THE HAGUE",    4.310f, 52.080f, GREEN,   4.000f, 0 },
	{ "DELFT",        4.360f, 52.010f, BLUE,    4.500f, 0 },
	{ "ZOETERMEER",   4.500f, 52.050f, MAGENTA, 5.000f, 0 },
	{ "ROTTERDAM",    4.470f, 51.905f, YELLOW,  5.375f, 0 },
	{ "HOEK V HOLLAND", 4.130f, 51.980f, VIOLET, 5.562f, 0 },
	{ "GOUDA",        4.710f, 52.010f, ORANGE,  5.938f, 0 },
	{ "LEIDEN",       4.490f, 52.160f, PINK,    6.312f, 0 },
	{ "ALPHEN",       4.660f, 52.130f, GREEN,   6.500f, 0 },
	{ "HAARLEM",      4.640f, 52.380f, VIOLET,  6.688f, 0 },
	{ "AMSTERDAM",    4.900f, 52.370f, MAGENTA, 7.062f, 0 },
	{ "UTRECHT",      5.120f, 52.090f, TEAL,    7.250f, 0 },
	{ "DORDRECHT",    4.690f, 51.810f, BLUE,    7.438f, 0 },
	{ "ALKMAAR",      4.750f, 52.630f, YELLOW,  7.625f, 0 },

	{ "MIDDELBURG",   3.61f, 51.50f, BLUE,    8.125f, 0 },
	{ "EINDHOVEN",    5.47f, 51.44f, ORANGE,  8.375f, 0 },
	{ "MAASTRICHT",   5.69f, 50.85f, PINK,    8.500f, 0 },
	{ "NIJMEGEN",     5.86f, 51.84f, GREEN,   8.625f, 0 },
	{ "ENSCHEDE",     6.89f, 52.22f, VIOLET,  8.875f, 0 },
	{ "ZWOLLE",       6.09f, 52.51f, TEAL,    9.000f, 0 },
	{ "EMMEN",        6.90f, 52.78f, YELLOW,  9.125f, 0 },
	{ "GRONINGEN",    6.57f, 53.22f, MAGENTA, 9.250f, "MOI!" },
	{ "LEEUWARDEN",   5.80f, 53.20f, BLUE,    9.375f, "GOEIE!" },
	{ "TEXEL",        4.80f, 53.06f, GREEN,   9.500f, 0 },

	{ "LONDON",      -0.12f, 51.51f, PINK,    10.125f, "HELLO!" },
	{ "PARIS",        2.35f, 48.86f, BLUE,    10.250f, "BONJOUR!" },
	{ "BERLIN",      13.40f, 52.52f, GREEN,   10.375f, "HALLO!" },
	{ "COPENHAGEN",  12.57f, 55.68f, MAGENTA, 10.500f, "HEJ!" },
	{ "DUBLIN",      -6.26f, 53.35f, GREEN,   10.562f, 0 },
	{ "OSLO",        10.75f, 59.91f, ORANGE,  10.625f, 0 },
	{ "STOCKHOLM",   18.07f, 59.33f, YELLOW,  10.750f, 0 },
	{ "HELSINKI",    24.94f, 60.17f, TEAL,    10.875f, "MOI!" },
	{ "WARSAW",      21.01f, 52.23f, PINK,    11.000f, 0 },
	{ "PRAGUE",      14.42f, 50.09f, VIOLET,  11.062f, "AHOJ!" },
	{ "VIENNA",      16.37f, 48.21f, ORANGE,  11.125f, 0 },
	{ "ZURICH",       8.54f, 47.38f, TEAL,    11.188f, 0 },
	{ "MADRID",      -3.70f, 40.42f, YELLOW,  11.250f, "HOLA!" },
	{ "LISBON",      -9.14f, 38.72f, MAGENTA, 11.375f, 0 },
	{ "ROME",        12.50f, 41.90f, GREEN,   11.500f, "CIAO!" },
	{ "ATHENS",      23.73f, 37.98f, BLUE,    11.625f, 0 },

	{ "NEW YORK",   -74.00f, 40.71f, YELLOW,  16.625f, "HEY!" },
	{ "RIO",        -43.20f,-22.90f, GREEN,   16.750f, "OI!" },
	{ "QUITO",      -78.47f, -0.18f, ORANGE,  16.875f, "IMANALLA!" },        /* Kichwa */
	{ "MEXICO CITY",-99.13f, 19.43f, PINK,    17.000f, "HOLA!" },
	{ "BUENOS AIRES",-58.4f,-34.60f, BLUE,    17.125f, 0 },
	{ "SAN FRANCISCO",-122.4f,37.77f, VIOLET, 17.250f, "HI!" },
	{ "HAWAII",    -157.86f, 21.31f, TEAL,    17.375f, "ALOHA!" },
	{ "AUCKLAND",   174.76f,-36.85f, GREEN,   17.500f, "KIA ORA!" },
	{ "SYDNEY",     151.21f,-33.87f, ORANGE,  17.625f, "G'DAY!" },
	{ "TOKYO",      139.69f, 35.69f, MAGENTA, 17.750f, "KONNICHIWA!" },
	{ "SINGAPORE",  103.82f,  1.35f, YELLOW,  17.875f, 0 },
	{ "DELHI",       77.21f, 28.61f, PINK,    18.000f, "NAMASTE!" },
	{ "NAIROBI",     36.82f, -1.29f, TEAL,    18.375f, "JAMBO!" },
	{ "CAPE TOWN",   18.42f,-33.92f, VIOLET,  18.500f, "HOWZIT!" },
};
static int circle(int i) { return i < NW ? 0 : i < NC ? 1 : i < NE ? 2 : 3; }

/* links: from, to; first light and, after the confusion, back again. Zeros are filled in by scene_init. */
static struct { u8 a, b; real on, re; } L[] = {
	{ 0, 1, 2.750f, 14.10f }, { 0, 2, 4.000f, 14.00f }, { 2, 1, 4.250f, 14.20f }, { 2, 3, 4.500f, 13.92f },
	{ 1, 4, 5.000f, 14.25f }, { 3, 4, 5.188f, 14.30f }, { 3, 5, 5.375f, 13.84f }, { 0, 6, 5.562f, 14.35f },
	{ 6, 5, 5.750f, 14.38f }, { 4, 7, 5.938f, 14.42f }, { 5, 7, 6.125f, 14.46f }, { 1, 8, 6.312f, 14.50f },
	{ 8, 9, 6.500f, 14.54f }, { 9, 7, 6.594f, 14.58f }, { 8, 10, 6.688f, 14.62f }, { 10, 11, 7.062f, 14.66f },
	{ 9, 11, 7.156f, 14.70f }, { 9, 12, 7.250f, 14.74f }, { 7, 12, 7.344f, 14.78f }, { 5, 13, 7.438f, 14.82f },
	{ 13, 7, 7.531f, 14.86f }, { 10, 14, 7.625f, 14.90f }, { 14, 11, 7.719f, 14.94f }, { 12, 11, 7.812f, 14.98f },
#define G(a, b) { a, b, 0, 0 }
	G(5, 15), G(6, 15), G(13, 16), G(16, 17), G(16, 18), G(12, 18), G(18, 19), G(12, 20), G(11, 20), G(20, 19),
	G(20, 21), G(21, 22), G(22, 23), G(20, 23), G(23, 24), G(14, 24),
	G(0, 25), G(0, 26), G(25, 26), G(0, 27), G(0, 28), G(27, 28), G(25, 29), G(28, 30), G(30, 31), G(28, 31),
	G(31, 32), G(27, 33), G(32, 33), G(27, 34), G(33, 34), G(34, 35), G(26, 36), G(35, 36), G(26, 37), G(37, 38),
	G(25, 38), G(36, 39), G(35, 39), G(37, 39), G(39, 40), G(35, 40),
	G(0, 41), G(0, 42), G(41, 43), G(42, 43), G(41, 44), G(43, 44), G(42, 45), G(43, 45), G(41, 46), G(44, 46),
	G(46, 47), G(47, 48), G(48, 49), G(47, 50), G(49, 50), G(49, 51), G(50, 51), G(50, 52), G(51, 52), G(52, 53),
	G(53, 0), G(52, 0), G(53, 54), G(54, 42), G(54, 0),
#undef G
};
#define NL ((int)(sizeof L / sizeof *L))

static const real coast[][2] = {
	{ 3.87f, 51.80f }, { 4.02f, 51.85f }, { 4.07f, 51.88f }, { 3.99f, 51.97f }, { 4.11f, 51.98f }, { 4.21f, 52.066f },
	{ 4.28f, 52.115f }, { 4.39f, 52.205f }, { 4.45f, 52.27f }, { 4.525f, 52.375f }, { 4.575f, 52.463f },
	{ 4.625f, 52.62f }, { 4.655f, 52.77f }, { 4.74f, 52.96f }, { 5.00f, 52.93f }, { 5.11f, 52.77f }, { 5.30f, 52.70f },
	{ 5.06f, 52.64f }, { 5.06f, 52.51f }, { 5.10f, 52.43f }, { 4.98f, 52.38f }, { 5.07f, 52.33f }, { 5.32f, 52.28f },
};
static const real river[][2] = {
	{ 4.11f, 51.98f }, { 4.25f, 51.92f }, { 4.40f, 51.90f }, { 4.49f, 51.915f }, { 4.58f, 51.89f },
	{ 4.66f, 51.82f }, { 4.80f, 51.83f }, { 5.00f, 51.82f }, { 5.30f, 51.85f },
};
/* along the coast and out to sea, from the hero's dune */
#define UX .59f
#define UZ .81f
static V H0;
static V shore(real s, real d, real y) { return v3(H0.x + UX * s - UZ * d, y, H0.z + UZ * s + UX * d); }
static real alt;                               /* the camera's height above the Earth */
static real gLon, gLat;                        /* what the high camera looks at */
static V wobble(V p)
{
	if (wob > 0) {
		real a = wob * (1 + alt * .012f), k = 1 / (1 + alt * .012f);
		p.y += a * 3 * sn(p.x * k * .21f + T * 5) * cs(p.z * k * .17f - T * 4);
		p.x += a * 1.5f * sn(p.z * k * .3f + T * 7);
	}
	return p;
}
#ifdef SOFT
/* wobble() in integers: the same waves through the 2.14 sine table */
static int wobon, wA3, wA15, wkx, wkz, wkz2, wo1, wo2, wo3;
static void wobble_pre(void)
{
	real k, a, q = 1024 / 6.2831853f / PRE_M * 128;            /* sine table steps a world unit, << 7 */
	if (!(wobon = wob > 0)) return;
	a = wob * (1 + alt * .012f); k = 1 / (1 + alt * .012f);
	wA3 = km16(a * 3); wA15 = km16(a * 1.5f);
	wkx = fixs(k * .21f * q, 32); wkz = fixs(k * .17f * q, 32); wkz2 = fixs(k * .3f * q, 32);
	wo1 = fixs(T * 5 * (1024 / 6.2831853f), 7) + 64; wo2 = fixs(T * -4 * (1024 / 6.2831853f), 7) + 64 + (256 << 7);
	wo3 = fixs(T * 7 * (1024 / 6.2831853f), 7) + 64;
}
static inline Vi wobblei(Vi p)
{
	if (wobon) {
		int s = sini[(mulhi(p.x, wkx) + wo1) >> 7 & 1023], c = sini[(mulhi(p.z, wkz) + wo2) >> 7 & 1023];
		p.y += mul14(mul14(wA3, s), c);
		p.x += mul14(wA15, sini[(mulhi(p.z, wkz2) + wo3) >> 7 & 1023]);
	}
	return p;
}
#endif
static V home[NN];
static V town(int i) { return wobble(home[i]); }

/* --------------------------------------------------------------- the camera */
/* x, y, z of the eye, then of the target; h: relative to the hero's shore frame */
static const struct { real p; char h; real e[3], a[3], roll; } K[] = {
	{ -.10f, 1, { -4, 8, 1.0f },     { 0, 0, .9f },    0 },
	{ 1.05f, 1, { -1.2f, 2.6f, .75f }, { 0, 0, .55f },  0 },
	{ 1.90f, 1, { .5f, 1.6f, .55f }, { 0, 0, .40f },   0 },
	{ 2.60f, 1, { 1.0f, 2.1f, 1.0f }, { 0, -.3f, .5f }, 0 },
	{ 2.95f, 1, { -.7f, 1.7f, 1.3f }, { 2, -5, .5f },   0 },
	{ 3.25f, 0, { -1.0f, 1.6f, -3.0f }, { 7.5f, .5f, 1.1f }, .10f },
	{ 3.60f, 0, { 5.4f, .8f, -.6f }, { 7.5f, .55f, 1.1f }, 0 },
	{ 4.00f, 0, { 9.0f, 1.1f, -1.4f }, { 7.3f, .6f, 1.1f }, 0 },
	{ 4.45f, 0, { 6.0f, 7, -13 },    { 1, 0, -1 },     0 },
	{ 5.00f, 0, { -6, 9, -22 },      { 5, 0, -7 },     .10f },
	{ 5.45f, 0, { 3, 3.2f, -25 },    { 10.9f, .8f, -19.4f }, -.08f },
	{ 5.95f, 0, { 12.5f, 1.2f, -23.2f }, { 10.6f, 1.1f, -19.4f }, 0 },
	{ 6.40f, 0, { 19, 5, -17 },      { 27, 0, -7 },    .12f },
	{ 6.80f, 0, { 22, 5, -2 },       { 13, 0, 9 },     -.12f },
	{ 7.05f, 0, { 17, 4, -3 },       { 21, 0, 8 },     .06f },
	{ 7.32f, 0, { 13, 4.5f, 19 },    { 22.6f, 0, 33 }, -.10f },
	{ 7.68f, 0, { 37.2f, 1.7f, 27.8f }, { 40.2f, .7f, 32 }, 0 },
	{ 7.92f, 0, { 41.5f, 1.3f, 27.6f }, { 40.2f, .8f, 32 }, 0 },
	{ 8.15f, 0, { 45, 8, 14 },       { 50, 0, 2 },     .14f },
	{ 8.50f, 0, { 28, 48, -48 },     { 22, 0, 8 },     0 },
	{ 9.00f, 0, { -4, 62, -40 },     { 20, 0, 14 },    0 },
	{ 9.40f, 0, { 52, 34, -26 },     { 18, 0, 8 },     .55f },
	{ 9.80f, 0, { 8, 16, -30 },      { 6, 0, -3 },     -.45f },
	{ 10.15f, 1, { -1.2f, 3.6f, 1.6f }, { 0, 0, .4f },  -.10f },
	{ 10.55f, 1, { .4f, 1.5f, .55f }, { 0, 0, .40f },   0 },
	{ 10.85f, 1, { -.8f, 2.4f, 1.3f }, { 1, -4, .4f },  0 },
	{ 11.20f, 0, { -9, 6, -14 },     { 3, 0, -3 },     0 },
	{ 11.70f, 0, { 6, 15, -30 },     { 13, 0, -2 },    .08f },
	{ 12.05f, 0, { -3, 3, -6 },      { 9, .8f, 6 },    .10f },
	{ 12.35f, 0, { 9, 4.2f, 1 },     { 14, 1, 14 },    -.12f },
	{ 12.60f, 0, { 13, 5, 17 },      { 24, 1, 33 },    -.12f },
	{ 12.88f, 0, { 28, 4.5f, 24 },   { 41, .6f, 33 },  .15f },
	{ 14.95f, 1, { -4, 30, -9 },     { 0, 0, 3 },      0 },
	{ 15.22f, 1, { -2, 7.5f, 1.8f },  { 0, 0, 1.6f },   0 },
	{ 15.45f, 1, { -1.5f, 6.6f, 1.2f }, { 0, 0, 1.5f }, 0 },
	{ 16.00f, 1, { -.8f, 6.0f, 1.0f }, { 0, 0, 1.45f }, 0 },
	{ 18.10f, 1, { .5f, 6.8f, 1.1f }, { 0, 0, 1.60f }, 0 },
	{ 19.00f, 1, { .9f, 7.2f, 1.1f }, { 0, 0, 1.60f }, 0 },    /* only for the last tangent */
};
#define NK ((int)(sizeof K / sizeof *K))
static V kv(int i, int at)
{
	const real *f = at ? K[i].a : K[i].e;
	return K[i].h ? shore(f[0], f[1], f[2]) : v3(f[0], f[1], f[2]);
}
/* the high camera: when, over which place, how far, degrees from straight down; it looks north */
static real G[][6] = {
	{ 7.60f,    4.65f, 52.15f,    75, 48, 0 },
	{ 8.30f,    4.90f, 52.15f,   170, 40, 0 },
	{ 9.00f,    5.35f, 52.15f,   330, 30, .06f },
	{ 9.90f,    5.45f, 52.15f,   420, 28, -.04f },
	{ 10.50f,   5,     51.5f,   1300, 30, 0 },
	{ 11.20f,   8,     50,      3000, 28, .05f },
	{ 12.00f,  10,     49.5f,   3500, 26, 0 },
	{ 12.50f,   9,     50,      3000, 35, .5f },
	{ 12.95f,   4.5f,  52.1f,     60, 50, -.3f },
	{ 14.60f,   4.5f,  52,        45, 50, 0 },
	{ 15.00f,   4.9f,  52.2f,    250, 35, 0 },
	{ 15.40f,   6,     52,       900, 30, .05f },
	{ 15.75f,   8,     50,      2800, 28, 0 },
	{ 16.00f,   8,     47,      5500, 18, 0 },
	{ 16.50f,  -8,     34,      9200, 0, .1f },
	{ 17.10f, -80,     12,      9200, 0, .1f },
	{ 17.44f, -141,   -22,    11500, 0, .1f },     /* south, for Antarctica */
	{ 17.78f, -202,    0,      9200, 0, .1f },
	{ 18.10f, -236,    6,      9200, 0, .1f },
	{ 18.60f, -305,    12,     9200, 0, .1f },
	{ 19.00f, -343,    28,     12000, 0, 0 },
	{ 19.40f, -355,    38,     21000, 0, 0 },
	{ 19.85f, -355,    38,     18000, 0, 0 },
	{ 20.00f, -355,    51,      4000, 0, 0 },
	{ 20.15f, -355.7f, 52.1f,    100, 10, 0 },
	{ 20.40f, -355.7f, 52.1f,     20, 20, 0 },
};
#define NG ((int)(sizeof G / sizeof *G))
static real path[NK][8];                       /* K in kilometres */

static real lg2(real x)
{
	real n = 0, y, q;
	while (x >= 1.41f) { x *= .5f; n++; }
	y = (x - 1) / (x + 1); q = y * y;
	return n + 2.8853901f * y * (1 + q * (1 / 3.f + q * (.2f + q / 7)));
}
#ifndef SOFT                                    /* the copy without FPU has the camera from the PC */
static real exp2i(real x)                     /* x >= 0 */
{
	int i = ftoi(x);
	real f = x - i;
	return (real)(1L << i) * (1 + f * (.6931472f + f * (.2402265f + f * (.0555041f + f * .0096181f))));
}
/* a smooth path through keys of m floats, the first is the time */
static void spline(const real *k, int m, int n, real t, real *o)
{
	const real *a, *b;
	real dt, u, q, c, ga, gb;
	int i = 0, j;
	while (i < n - 2 && t >= k[(i + 1) * m]) i++;
	a = k + i * m; b = a + m;
	dt = b[0] - a[0]; u = cl((t - a[0]) / dt); q = u * u; c = q * u;
	ga = i ? dt / (b[0] - a[-m]) : 1;
	gb = i < n - 2 ? dt / (b[m] - a[0]) : 1;
	for (j = 1; j < m; j++) {
		real ta = (b[j] - (i ? a[j - m] : a[j])) * ga, tb = ((i < n - 2 ? b[j + m] : b[j]) - a[j]) * gb;
		o[j - 1] = a[j] * (2 * c - 3 * q + 1) + ta * (c - 2 * q + u) + b[j] * (3 * q - 2 * c) + tb * (c - q);
	}
}
#endif

static V gE;                                    /* from the Earth's centre to the eye: direction, length */
static real gEl, gLim, gTan;                   /* the horizon's plane, the shadow behind it */
#ifndef SOFT
#ifdef PRECALC
real pre_roll;
#endif
static void fly(void)
{
	real o[7], g[5], r, w;
	V e, at, up = v3(0, 1, 0);

	spline(path[0], 8, NK, P, o);
	e = v3(o[0], o[1], o[2]); at = v3(o[3], o[4], o[5]); r = o[6];
	if (e.y < .3f) e.y = .3f;
	e = mix(e, at, (.32f * ss(13.5f, 14.2f, M) * (1 - ss(14.62f, 14.9f, M)) - .45f * win(14.95f, 15.95f, .25f, M)));     /* closer, slowly; and back for the jump */
	w = ss(7.7f, 8.35f, R) * (1 - ss(12.75f, 13.1f, R)) + ss(14.7f, 15.1f, R) * (1 - ss(20.12f, 20.32f, R));
	if (w > 0) {
		V u, x, n, s;
		real d, c, k;
		spline(G[0], 6, NG, R, g);
		gLon = g[0]; gLat = g[1];
		frame(gLon, gLat, &u, &x, &n);
		d = exp2i(g[2]); s = add(GC, mul(u, RE)); c = sind(g[3] + 90); k = sind(g[3]);
		e = mix(e, add(s, add(mul(u, d * c), mul(n, -d * k))), w);
		at = mix(at, s, w);
		up = mix(up, add(mul(n, c), mul(u, k)), w);
		r = r + (g[4] - r) * w;
	}
	gE = sub(e, GC); gEl = len(gE); gE = mul(gE, 1 / gEl);
	alt = gEl - RE; if (alt < .1f) alt = .1f;
	gLim = RE * RE / gEl; gTan = RE / sqrtr(alt * (2 * RE + alt));
	/* the kick punches the lens */
#ifdef PRECALC                                  /* the table: the copy without FPU rolls and zooms per tick */
	camera(e, at, up, 0, 1.0f); pre_roll = r;
#else
	camera(e, at, up, r + wob * .05f * sn(T * 23), 1.0f + .035f * eKick * ss(4.8f, 5, R));
#endif
	fogfar = 20 + alt * 3.2f;
#ifdef LEAN
	fogk = 1 / (fogfar * fogfar);               /* for linep() */
#endif
}
#endif
#ifdef SOFT
static int gLonI, gLatI;                        /* gLon, gLat in 1/100 degree, from the table */
static void visi_pre(void), wobble_pre(void);
/* the camera of the float scene from the PC's table; the horizon terms as fly() has them */
static void flypre(long ticks)
{
	long t = ticks < 0 ? 0 : ticks >= DEMO_TICKS ? DEMO_TICKS : ticks;
	const PreCam *c = &pre_cam[t >> 1], *d = c + (t & 1);     /* an odd tick: halfway to the next */
	int eye[3] = { (c->ex + d->ex) >> 1, (c->ey + d->ey) >> 1, (c->ez + d->ez) >> 1 }, i;
	short ax[9];
	V e;
	for (i = 0; i < 9; i++) ax[i] = (c->ax[i] + d->ax[i]) >> 1;
	camera_pre(eye, ax, xfloat::mk(c->roll + d->roll, -15) + wob * .05f * sn(T * 23), 1.0f + .035f * eKick * ss(4.8f, 5, R));      /* as fly() */
	e = camE;
	gLon = (real)c->lon * .01f; gLat = (real)c->lat * .01f;
	gE = sub(e, GC); gEl = len(gE); gE = mul(gE, 1 / gEl);
	alt = gEl - RE; if (alt < .1f) alt = .1f;
	gLim = RE * RE / gEl; gTan = RE / sqrtr(alt * (2 * RE + alt));
	fogfar = 20 + alt * 3.2f;
	fogk = 1 / (fogfar * fogfar);
	gLonI = c->lon; gLatI = c->lat;
	frame_pre();
	visi_pre(); wobble_pre();
}
#endif
/* 0: behind the Earth, 1: in sight; the ground fades out towards the horizon */
static real vis(V p)
{
	real d, c;
	V q;
	if (alt < 30) return 1;
	q = sub(p, GC); d = dot(q, gE); c = (gEl - d) * gTan;
	if (dot(q, q) - d * d > c * c * 1.0002f) return 1;
	return cl(4 * (d - gLim) / (RE - gLim));
}

/* the same for a point on the sphere: the cone test of vis() never holds there */
static real viss(V p)
{
	if (alt < 30) return 1;
	return cl(4 * (dot(sub(p, GC), gE) - gLim) / (RE - gLim));
}
#ifdef SOFT
/* viss() for a point of the integer world: 0..1 in 16.16 */
#define RE16 (6371 * PRE_M)
static int vison, gEi[3], gLim4, gLimq, visk;
static void visi_pre(void)
{
	int re4 = 6371 * 4000;
	vison = alt >= 30;
	gEi[0] = fixs(gE.x, 30); gEi[1] = fixs(gE.y, 30); gEi[2] = fixs(gE.z, 30);
	gLim4 = fixs(gLim * 1000, 2);
	gLimq = (re4 - gLim4) >> 2; if (gLimq < 1) gLimq = 1;
	visk = muldiv(1 << 30, 16, re4 - gLim4 > 4 ? re4 - gLim4 : 4);      /* 4 << 32 / (RE - gLim), in 1/4 m */
}
static inline int vissi(const int *p)
{
	int d;
	if (!vison) return 65536;
	d = dot30(p[0], p[1] + RE16, p[2], gEi) - gLim4;
	return d <= 0 ? 0 : d >= gLimq ? 65536 : mul16(d, visk);
}
#endif
/* --------------------------------------------------------------- the pieces */
#ifndef SOFT
static void poly(const real (*c)[2], int n, int hue, real lvl)
{
	P2 a, b;
	int i;
	for (i = 0; i < n; i++, a = b) {
		b = proj(wobble(v3(LON(c[i][0]), 0, LAT(c[i][1]))));
		if (i) linep(a, b, hue, lvl);
	}
}
#endif

/* LOWDETAIL (Mesh's switch, off by default; sc_lod = 1): without FPU about half the lines: every second
   point of the outlines and of the Earth's rim, every second line of the 5 and 15 degree grids, half the
   stars, half the link segments, three of a city's six houses, thinner mills, waves and dunes, the nodes
   without their back faces, the names gone once they are grey */
#ifdef SOFT
extern "C" { SHARED int sc_lod = 0; }
#define LOD sc_lod
#else
#define LOD 0
#endif
#ifndef SOFT
static V mapnl[NL_POINTS], mapeu[EUROPE_POINTS], mapwo[WORLD_POINTS];
static void mapinit(const short *m, V *v)
{
	int n;
	while ((n = *m++)) for (; n; n--, m += 2) *v++ = surf((real)m[0] * .01f, (real)m[1] * .01f);
}
static void outline(const short *m, const V *v, int hue, real lvl)
{
	P2 a = { 0, 0, 0 }, b;
	real f = 0, g;
	int i, n;
	if (lvl <= 0) return;
	for (; (n = *m); m += 1 + 2 * n)
		for (i = 0; i < n; i++, v++, a = b, f = g) {
			if (LOD && m != map_nl && (i & 1) && i + 1 < n) { b = a; g = f; continue; }
			g = viss(*v); if (g > 0) b = proj(wobble(*v)); else b = a;
			if (i && f > 0 && g > 0) linep(a, b, hue, lvl * (f < g ? f : g));
		}
}
#endif
#ifdef SOFT
static long gTicks;                            /* scene_draw()'s tick, for the slot of the visible runs */
/* outline table t (pre.h) in this slot's band, only its runs that can be seen; horizon: fade with vissi() */
static void outliner(int t, int horizon, int hue, real lvl)
{
	long slot = gTicks / PRE_SLOT;
	const PreOl *o = &pre_ol[t][pre_band[slot]];
	unsigned k, e = pre_vis_at[slot * PRE_NT + t + 1];
	int l8 = fixs(lvl, 8);
	if (l8 <= 0 || !o->v) return;
	for (k = pre_vis_at[slot * PRE_NT + t]; k < e; k++) {
		const int (*v)[3] = o->v + pre_vis[k].first;
		P2i a = { 0, 0, 0, 0 }, b;
		int i, n = pre_vis[k].count, f = 0, g;
		for (i = 0; i < n; i++, v++, a = b, f = g) {
			if (LOD && (i & 1) && i + 1 < n) { b = a; g = f; continue; }
			g = horizon ? vissi(*v) : 65536;
			if (g > 0) b = proji(wobblei(vi(*v))); else b = a;
			if (i && f > 0 && g > 0) linepi(a, b, hue, mul16(l8, f < g ? f : g));
		}
	}
}
#endif
/* meridians and parallels: ni x nj lines, every so many degrees */
#ifdef SOFT                                     /* the points from the PC's tables: k 0, 1, 2 for 1, 5, 15 degrees */
static void graticulei(int k, int lon, int ni, int lat, int nj, real lvl)
{
	static P2i q[25][13];
	static int f[25][13];
	const PreGrid *gd = &pre_gdim[k];
	const int (*t)[3] = k == 0 ? pre_grid1 : k == 1 ? pre_grid5 : pre_grid15;
	int step = k == 0 ? 1 : k == 1 ? 5 : 15, i, j, l8 = fixs(lvl, 8);
	if (lvl < 1) return;
	for (i = 0; i < ni; i++) for (j = 0; j < nj; j++) {
		int c = (lon + i * step - gd->lon0) / step, r = (lat + j * step - gd->lat0) / step, w;
		int oi = LOD && step > 1 && ((lon / step + i) & 1), oj = LOD && step > 1 && ((lat / step + j) & 1);
		f[i][j] = 0;
		if ((oi && oj) || c < 0 || c >= gd->nlon || r < 0 || r >= gd->nlat) continue;     /* not in the table: not drawn */
		f[i][j] = vissi(t[r * gd->nlon + c]);
		if (f[i][j] <= 0) continue;
		q[i][j] = proji(wobblei(vi(t[r * gd->nlon + c])));
		w = mul16(l8, f[i][j]);
		if (i && f[i - 1][j] > 0 && !oj) linepi(q[i - 1][j], q[i][j], LAND, w);
		if (j && f[i][j - 1] > 0 && !oi) linepi(q[i][j - 1], q[i][j], LAND, w);
	}
}
#else
static void graticule(int step, int lon, int ni, int lat, int nj, real lvl)
{
	static P2 q[25][13];
	static real f[25][13];
	real s[13], c[13], so = 0, co = 0;
	int i, j;
	if (lvl < 1) return;
	for (j = 0; j < nj; j++) { s[j] = RE * sind(lat + j * step); c[j] = RE * sind(lat + j * step + 90); }
	for (i = 0; i < ni; i++) for (j = 0; j < nj; j++) {
		V p;
		if (!j) { so = sind((real)(lon + i * step) - 4.31f); co = sind((real)(lon + i * step) + 85.69f); }
		int oi = LOD && step > 1 && ((lon / step + i) & 1), oj = LOD && step > 1 && ((lat / step + j) & 1);   /* odd lines: left out */
		if (oi && oj) { f[i][j] = 0; continue; }
		p = add(GC, turn(so, co, s[j], c[j]));
		f[i][j] = viss(p);
		if (f[i][j] <= 0) continue;
		q[i][j] = proj(wobble(p));
		if (i && f[i - 1][j] > 0 && !oj) linep(q[i - 1][j], q[i][j], LAND, lvl * f[i][j]);
		if (j && f[i][j - 1] > 0 && !oi) linep(q[i][j - 1], q[i][j], LAND, lvl * f[i][j]);
	}
}
#endif
#define NSTAR 260
#ifndef SOFT                                    /* the copy without FPU: pre_star[] */
static V star[NSTAR];
#endif
static real rim[65][2], wav[41][2], rng[29][2];   /* cosine and sine of the fixed angles in space(), wave(), ring() */
/* the edge of the Earth, a glow of air around it, and the stars behind */
static void space(real lvl)
{
	V x, y, c;
	P2 a = { 0, 0, 0 }, b;
	real r;
	int i, k;
	if (lvl <= 0) return;
	x = unit(cross(camU, gE)); y = cross(gE, x);
#ifdef SOFT                                     /* the rim around the local origin c, in integers */
	static int rimi[65][2], ready;
	if (!ready) { ready = 1; for (i = 0; i <= 64; i++) { rimi[i][0] = fixs(rim[i][0], 30); rimi[i][1] = fixs(rim[i][1], 30); } }
	lo_set(add(GC, mul(gE, gLim)));
	for (k = 0; k < 2; k++) {
		P2i p = { 0, 0, 0, 0 }, q;
		int l8 = fixs(lvl * (k ? 5 : 13), 8), xr[3], yr[3];
		r = (gEl - gLim) * gTan * (k ? 1.025f + .02f * eKick : 1);
		xr[0] = km16(x.x * r); xr[1] = km16(x.y * r); xr[2] = km16(x.z * r);
		yr[0] = km16(y.x * r); yr[1] = km16(y.y * r); yr[2] = km16(y.z * r);
		pen = k ? 1 : 2 + 1.5f * eKick;
		for (i = 0; i <= 64; i += 1 + LOD, p = q) {
			q = lo((mulhi(xr[0], rimi[i][0]) + mulhi(yr[0], rimi[i][1])) << 2, (mulhi(xr[1], rimi[i][0]) + mulhi(yr[1], rimi[i][1])) << 2,
			       (mulhi(xr[2], rimi[i][0]) + mulhi(yr[2], rimi[i][1])) << 2);
			if (i) linepi(p, q, k ? TEAL : BLUE, l8);
		}
	}
	(void)a; (void)b; (void)c;
#else
	for (k = 0; k < 2; k++) {
		c = add(GC, mul(gE, gLim)); r = (gEl - gLim) * gTan * (k ? 1.025f + .02f * eKick : 1);
		pen = k ? 1 : 2 + 1.5f * eKick;
		for (i = 0; i <= 64; i++, a = b) {
			b = proj(add(c, add(mul(x, r * rim[i][0]), mul(y, r * rim[i][1]))));
			if (i) linep(a, b, k ? TEAL : BLUE, lvl * (k ? 5 : 13));
		}
	}
#endif
	pen = 1;
#ifdef SOFT
	{                                       /* the stars: directions in 2.14, in the camera's frame */
		static const V *ax[3] = { &camR, &camU, &camF };
		int c[3][3], e30[3] = { fixs(gE.x, 30), fixs(gE.y, 30), fixs(gE.z, 30) };
		int thr = fixs(1 - RE * RE / (gEl * gEl), 30), lv = fixs(lvl, 16);
		unsigned t16 = fixs(T * 2 * (1024 / 6.2831853f), 16) + 32768;
		for (k = 0; k < 3; k++) { c[k][0] = fixs(ax[k]->x, 30); c[k][1] = fixs(ax[k]->y, 30); c[k][2] = fixs(ax[k]->z, 30); }
		for (i = 0; i < (LOD ? NSTAR / 2 : NSTAR); i++) {
			const short *s = pre_star[i];
			int fw = mul14(c[2][0], s[0]) + mul14(c[2][1], s[1]) + mul14(c[2][2], s[2]), se, x, y, l;
			if (fw < 1 << 29) continue;
			se = mul14(e30[0], s[0]) + mul14(e30[1], s[1]) + mul14(e30[2], s[2]);
			if (se < 0 && mulhi(se, se) << 2 > thr) continue;
			x = (W << 15) + muldiv(mul14(c[0][0], s[0]) + mul14(c[0][1], s[1]) + mul14(c[0][2], s[2]), focal16, fw);
			y = (H << 15) - muldiv(mul14(c[1][0], s[0]) + mul14(c[1][1], s[1]) + mul14(c[1][2], s[2]), focal16, fw);
			if (shearing && y > 0 && y < H << 16) x += fixs(shear[(y >> 16) * 32 / H & 31], 16);
			l = (mul16(lv, (8 << 8) + (hashi(i + 400) * 3 >> 1) + (sini[(t16 + i * 10680771u) >> 16 & 1023] >> 5)) + 128) >> 8;
			line2i(x, y, x + ((1 + (i % 9 == 0)) << 16), y, GREY, l, 1 << 16);
		}
	}
#else
	for (i = 0; i < (LOD ? NSTAR / 2 : NSTAR); i++) {
		V s = star[i];
		real d = dot(s, gE) * gEl;
		if (dot(s, camF) < .5f || (d < 0 && gEl * gEl - d * d < RE * RE)) continue;
		b = proj(add(camE, mul(s, 8)));
		line2(b.x, b.y, b.x + 1 + (i % 9 == 0), b.y, GREY, lvl * (8 + 6 * hash(i + 400) + 2 * sn(T * 2 + i)));
	}
#endif
}

/* everyone else out there: a light on each dot, and its two nearest neighbours */
#define ND ((int)(sizeof map_dots / sizeof *map_dots))
#ifdef SOFT
static real don[ND];                            /* when each dot lights up, from scene_init() */
static void lights(real lvl)
{
	static P2i q[ND];
	static int f[ND];
	int i, k, beat, l8 = fixs(lvl, 8), p16 = fixs(2.2f, 16);
	if (lvl <= 0) return;
	beat = (int)(T * 125 / 60.f) * 7;
	for (i = 0; i < ND; i++) {
		real a = R - don[i], z;
		int z16;
		f[i] = a > 0 ? vissi(pre_dots[i]) : 0;
		if (f[i] <= 0) continue;
		q[i] = proji(vi(pre_dots[i]));
		if (q[i].z <= NEARI || q[i].far) continue;      /* the light: only on the screen; its links may be cut */
		z = (real)H / 480.f * (1.7f + eKick * 2.2f * hash(i + beat) + (a < .1f ? (.1f - a) * 50 : 0));
		z16 = fixs(z, 16);
		layer = LY_NODE;
		line2i(q[i].x - z16, q[i].y, q[i].x + z16, q[i].y, i % 11 + 1, (mul16(l8 * 14, f[i]) + 128) >> 8, p16);
	}
	layer = LY_LINK;
	for (i = 0; i < ND; i++) for (k = 0; k < 2 - LOD; k++) {
		int j = pre_dotn[i][k];
		if (f[i] > 0 && f[j] > 0) linepi(q[i], q[j], TEAL, mul16(l8 * 7, f[i] < f[j] ? f[i] : f[j]));
	}
}
#else
static V dotp[ND];
static u8 dotn[ND][2];
static void lights(real lvl)
{
	static P2 q[ND];
	static real f[ND];
	int i, k, beat;
	if (lvl <= 0) return;
	beat = (int)(T * 125 / 60.f) * 7;               /* once: a float to int cast sets the FPCR on a 68040 */
	for (i = 0; i < ND; i++) {
		real dl = (real)map_dots[i][0] * .01f + 8, on, a, z;
		if (dl > 0) dl -= 360;                  /* they join as the Earth turns: westward */
		on = 16.45f + dl * (-1.95f / 360) + hash(i) * .25f;
		a = R - on; f[i] = a > 0 ? viss(dotp[i]) : 0;
		if (f[i] <= 0) continue;
		q[i] = proj(dotp[i]);
		z = (real)H / 480.f * (1.7f + eKick * 2.2f * hash(i + beat) + (a < .1f ? (.1f - a) * 50 : 0));
		pen = 2.2f; line2(q[i].x - z, q[i].y, q[i].x + z, q[i].y, i % 11 + 1, lvl * 14 * f[i]); pen = 1;
	}
	for (i = 0; i < ND; i++) for (k = 0; k < 2; k++) {
		int j = dotn[i][k];
		if (f[i] > 0 && f[j] > 0) linep(q[i], q[j], TEAL, lvl * 7 * (f[i] < f[j] ? f[i] : f[j]));
	}
}
#endif

static real dune(real s, real d)     /* d: 0 = the top row, + = to the sea */
{
	real h = .22f + .10f * sn(s * 2.1f + 1) + .07f * sn(s * 4.7f + d * 3);
	return h * (1 - ss(.1f, .9f, d)) * (1 - ss(.5f, 2.6f, -d));
}

#ifdef SOFT
/* the shore frame in integers: s along the coast, d to the sea, y up, all in 1/16 m */
#define UX30 633507676                          /* UX, UZ in 2.30 */
#define UZ30 869730877
#define KS (1024 / 6.2831853f * 65536)          /* radians to sini[] steps in 16.16 */
static int H0i[3];
static inline Vi shorei(int s, int d, int y)
{
	Vi o = { H0i[0] + ((mulhi(s, UX30) - mulhi(d, UZ30)) << 2), y, H0i[2] + ((mulhi(s, UZ30) + mulhi(d, UX30)) << 2) };
	return o;
}
static inline int phase16(real a) { return fixs(fr(a * (1 / 6.2831853f)), 26); }   /* radians to sini[] steps in 16.16, mod 1024 */
static inline int sinph(int ph) { return sini[(ph + 32768) >> 16 & 1023]; }     /* sn() of a 16.16 phase */
/* a row of the shore in view space, 1/4096 m: the base at s = 0, d = 0, y = 0, plus s, d and y along the
   shore frame's axes in view space (2.30); the s part steps by addition */
static int sv[3], dv[3], yv[3], b12[3];     /* b12 fits while the eye is within 524 km: seaside() draws within 20 */
static void shore_view(void)
{
	static const int s30[3] = { UX30, 0, UZ30 }, d30[3] = { -UZ30, 0, UX30 }, y30[3] = { 0, 1 << 30, 0 };
	int b[3];
	Vi h = { H0i[0], 0, H0i[2] };
	viewd30(s30, sv); viewd30(d30, dv); viewd30(y30, yv);
	viewi(h, b);
	b12[0] = b[0] << 8; b12[1] = b[1] << 8; b12[2] = b[2] << 8;
}
static inline int m22(int a, int c) { return mulhi(a, c) << 10; }        /* 1/16 m x 2.30 to 1/4096 m */
/* a row of n points: s from s0 by ds, d[i] and y[i] in 1/16 m; the lines between neighbours, and
   to the row before (r[-1]) when lp8 is not 0. Only the points a line with an end on screen needs
   are divided (pr: done) */
typedef struct { int v[27][3], out[27], pr[27]; P2i q[27]; } ShoreRow;
static void shore_row(int n, int s0, int ds, const int *d, const int *y, int hue, int l8, ShoreRow *r, ShoreRow *p, int lp8)
{
	int k, i, sk[3], st[3];
	for (k = 0; k < 3; k++) { sk[k] = b12[k] + m22(s0, sv[k]); st[k] = m22(ds, sv[k]); }
	for (i = 0; i < n; i++) {
		for (k = 0; k < 3; k++) {
			r->v[i][k] = (sk[k] + m22(d[i], dv[k]) + m22(y[i], yv[k]) + 128) >> 8;
			sk[k] += st[k];
		}
		r->out[i] = outi(r->v[i]); r->pr[i] = 0;
	}
	for (i = 0; i < n; i++) {
		if (i && !(r->out[i] & r->out[i - 1])) {
			if (!r->pr[i - 1]) { r->q[i - 1] = projvi(r->v[i - 1]); r->pr[i - 1] = 1; }
			r->q[i] = projvi(r->v[i]); r->pr[i] = 1;
			linepi(r->q[i - 1], r->q[i], hue, l8);
		}
		if (p && !(r->out[i] & p->out[i])) {
			if (!r->pr[i]) { r->q[i] = projvi(r->v[i]); r->pr[i] = 1; }
			if (!p->pr[i]) { p->q[i] = projvi(p->v[i]); p->pr[i] = 1; }
			linepi(p->q[i], r->q[i], hue, lp8);
		}
	}
}
static void seaside(real lvl)
{
	static int duny[6][27];                 /* the dunes' heights, 1/16 m */
	static Vi grass[22];                    /* the foot of the grass */
	static ShoreRow row[2];
	static int ready;
	int i, j;

	if (lvl <= 0) return;
	if (!ready) {
		ready = 1;
		for (j = 0; j < 6; j++) for (i = 0; i <= 26; i++) {
			real d = .7f - (real)j * .42f, s = (real)(i - 13) * .46f;
			duny[j][i] = km16(dune(s, d));
		}
		for (i = 0; i < 22; i++) {
			real s = (hash(i) - .5f) * 7, d = -hash(i + 50) * .8f;
			grass[i] = tovi(shore(s, d, dune(s, d)));
		}
	}
	shore_view();
	for (j = 0; j < 11; j += 1 + LOD) {     /* the waves roll in, closer rows are denser */
		real d = 1.3f + (j + fr(T * .22f)) * (.35f + (real)j * .06f);
		real near = cl((d - 1.1f) * 2.5f);
		int l8 = fixs(lvl * 11 * near * (1 - (real)j / 12.f), 8), n16 = fixs(near, 16), d16 = km16(d);
		int p1 = phase16(T * 1.1f + j), p2 = phase16((real)j * 2.4f - T * 1.7f), p3 = phase16(j), dw[25], yw[25];
		const int k1 = (int)(.62f * 1.7f * KS), k2 = (int)(.62f * 3.9f * KS), k3 = (int)(.62f * 1.3f * KS);
		for (i = 0; i <= 24; i++) {
			int y = mul14(1600, sinph(p1 + (i - 12) * k1)) + mul14(960, sinph(p2 + (i - 12) * k2));
			dw[i] = d16 + mul14(1920, sinph(p3 + (i - 12) * k3)); yw[i] = mul16(y, n16) - 800;
		}
		if (LOD) for (i = 0; i <= 12; i++) { dw[i] = dw[2 * i]; yw[i] = yw[2 * i]; }
		shore_row(LOD ? 13 : 25, -12 * 9920, 9920 << LOD, dw, yw, SEA, l8, &row[0], 0, 0);
	}
	for (j = 0; j < 6; j += 1 + LOD) {
		int l9 = fixs(lvl * 9, 8), l5 = fixs(lvl * 5, 8), dd[27], yy[27], d = km16(.7f - (real)j * .42f), n = LOD ? 14 : 27, r = j >> LOD;
		for (i = 0; i < n; i++) { dd[i] = d; yy[i] = duny[j][i << LOD]; }
		shore_row(n, -13 * 7360, 7360 << LOD, dd, yy, LAND, l9, &row[r & 1], r ? &row[~r & 1] : 0, l5);
	}
	for (i = 0; i < 22; i += 1 + LOD) {     /* marram grass in the wind */
		real s = (hash(i) - .5f) * 7;
		int w = km16(.05f + .03f * sn(T * 2 + s * 3)), w8 = mul16(w, 117965), l9 = fixs(lvl * 9, 8), l7 = fixs(lvl * 7, 8);   /* 117965: 1.8 */
		Vi b = grass[i], t = b, u = b;
		P2i a = proji(b);
		t.x += (mulhi(w, UX30) << 2); t.z += (mulhi(w, UZ30) << 2); t.y += 2080;
		u.x += (mulhi(w8, UX30) << 2); u.z += (mulhi(w8, UZ30) << 2); u.y += 1440;
		linepi(a, proji(t), LAND, l9);
		linepi(a, proji(u), LAND, l7);
	}
}
#else
static void seaside(real lvl)
{
	static P2 prev[27];
	P2 q, last;
	int i, j;

	if (lvl <= 0) return;
	last.x = last.y = last.z = 0;
	for (j = 0; j < 11; j++) {              /* the waves roll in, closer rows are denser */
		real d = 1.3f + (j + fr(T * .22f)) * (.35f + (real)j * .06f);
		real near = cl((d - 1.1f) * 2.5f), l = lvl * 11 * near * (1 - (real)j / 12.f);
		for (i = 0; i <= 24; i++, last = q) {
			real s = (real)(i - 12) * .62f;
			real y = .10f * sn(s * 1.7f + T * 1.1f + j) + .06f * sn(s * 3.9f - T * 1.7f + (real)j * 2.4f);
			q = proj(shore(s, d + .12f * sn(s * 1.3f + j), y * near - .05f));
			if (i) linep(last, q, SEA, l);
		}
	}
	for (j = 0; j < 6; j++) {
		real d = .7f - (real)j * .42f;
		for (i = 0; i <= 26; i++, last = q) {
			real s = (real)(i - 13) * .46f;
			q = proj(shore(s, d, dune(s, d)));
			if (i) linep(last, q, LAND, lvl * 9);
			if (j) linep(prev[i], q, LAND, lvl * 5);
			prev[i] = q;
		}
	}
	for (i = 0; i < 22; i++) {              /* marram grass in the wind */
		real s = (hash(i) - .5f) * 7, d = -hash(i + 50) * .8f, y = dune(s, d);
		real w = .05f + .03f * sn(T * 2 + s * 3);
		P2 a = proj(shore(s, d, y));
		linep(a, proj(shore(s + w, d, y + .13f)), LAND, lvl * 9);
		linep(a, proj(shore(s + w * 1.8f, d, y + .09f)), LAND, lvl * 7);
	}
}

#endif

static void sky(real lvl)
{
	int i;
	if (lvl <= 0) return;
#ifdef SOFT                                     /* the points stand still around the eye: only the turn of the camera */
	static int d[70][3], ready;
	int pen16 = fixs(pen, 16);
	if (!ready) {
		ready = 1;
		for (i = 0; i < 70; i++) {
			real a = hash(i) * 6.2831f, e = .06f + hash(i + 200) * .9f;
			d[i][0] = km16(cs(a) * 8); d[i][1] = km16(e * 8); d[i][2] = km16(sn(a) * 8);
		}
	}
	lo_set(camE);
	for (i = 0; i < 70; i++) {
		P2i q;
		int l;
		q = lo(d[i][0], d[i][1], d[i][2]);
		if (q.z <= 1600 || q.far) continue;
		l = ftoi(lvl * (4 + 8 * hash(i + 400) + 3 * sn(T * 2 + i)));
		if (l >= 1) line2i(q.x, q.y, q.x + 65536, q.y, GREY, l > 15 ? 15 : l, pen16);
	}
	return;
#endif
	for (i = 0; i < 70; i++) {
		real a = hash(i) * 6.2831f, e = .06f + hash(i + 200) * .9f, z;
		P2 q = proj(add(camE, mul(v3(cs(a), e, sn(a)), 8)));
		if (q.z <= .1f) continue;
		z = lvl * (4 + 8 * hash(i + 400) + 3 * sn(T * 2 + i));
		line2(q.x, q.y, q.x + 1, q.y, GREY, z);
	}
}

static void lighthouse(real lvl)               /* Scheveningen */
{
	V b = v3(LON(4.262f), .1f, LAT(52.103f)), t = b;
	real a = T * .8f;
	int i;
	if (lvl <= 0) return;
	t.y = 1.25f;
	for (i = 0; i < 4; i++) {
		real x = cs((real)i * 1.571f), z = sn((real)i * 1.571f);
		line3(add(b, v3(x * .16f, 0, z * .16f)), add(t, v3(x * .09f, 0, z * .09f)), LAND, lvl * 12);
		line3(add(t, v3(x * .09f, 0, z * .09f)), add(t, v3(x * .02f, .2f, z * .02f)), LAND, lvl * 12);
	}
	t.y += .08f;
	for (i = -1; i < 2; i++)
		line3(t, add(t, v3(cs(a + (real)i * .03f) * 9, 0, sn(a + (real)i * .03f) * 9)), i ? GREY : TEXT, lvl * (i ? 5 : 9));
}

static void polder(real lvl)                   /* ditches: straight, wet and Dutch */
{
	/* a patch of the endless grid in front of the camera, never west of the dunes */
	real fx = camE.x + camF.x * fogfar * .45f - H0.x, fz = camE.z + camF.z * fogfar * .45f - H0.z;
	int s0 = ftoi((UX * fx + UZ * fz) / 1.5f), d0 = ftoi((UZ * fx - UX * fz) / 3.f), i, j;
	P2 a = { 0, 0, 0 }, b;
	if (lvl <= 0) return;
	if (d0 < 6) d0 = 6;
#ifdef SOFT
	if (!wobon) {                           /* the grid in view space by additions; points off one side with all their lines are not divided */
		static int v[21][11][3], out[21][11], pr[21][11];
		static P2i q[21][11];
		int l8 = fixs(lvl * 5, 8), k, a[3], si[3], dj[3];
		shore_view();
		for (k = 0; k < 3; k++) {
			a[k] = b12[k] + m22((s0 - 10) * 24000, sv[k]) + m22((d0 - 5) * -48000, dv[k]);
			si[k] = m22(24000, sv[k]); dj[k] = m22(-48000, dv[k]);
		}
		for (i = 0; i < 21; i++) for (j = 0; j < 11; j++) {
			for (k = 0; k < 3; k++) v[i][j][k] = (a[k] + i * si[k] + j * dj[k] + 128) >> 8;
			out[i][j] = outi(v[i][j]); pr[i][j] = 0;
		}
#define PQ(i, j) (pr[i][j] ? q[i][j] : (pr[i][j] = 1, q[i][j] = projvi(v[i][j])))
		for (i = 0; i < 21; i += 1 + LOD) for (j = 0; j < 10; j += 2) if (!(out[i][j] & out[i][j + 2])) { P2i e = PQ(i, j); linepi(e, PQ(i, j + 2), LAND, l8); }
		for (j = 0; j < 11; j++) for (i = 0; i < 20; i += 5) if (!(out[i][j] & out[i + 5][j])) { P2i e = PQ(i, j); linepi(e, PQ(i + 5, j), LAND, l8); }
#undef PQ
		return;
	} else {
		P2i p = { 0, 0, 0, 0 }, q;
		int l8 = fixs(lvl * 5, 8);
		for (i = -10; i <= 10; i++)
			for (j = -5; j <= 5; j += 2, p = q) {
				q = proji(wobblei(shorei((s0 + i) * 24000, (d0 + j) * -48000, 0)));
				if (j > -5) linepi(p, q, LAND, l8);
			}
		for (j = -5; j <= 5; j++)
			for (i = -10; i <= 10; i += 5, p = q) {
				q = proji(wobblei(shorei((s0 + i) * 24000, (d0 + j) * -48000, 0)));
				if (i > -10) linepi(p, q, LAND, l8);
			}
		return;
	}
#endif
	for (i = -10; i <= 10; i++)
		for (j = -5; j <= 5; j += 2, a = b) {
			b = proj(wobble(shore((real)(s0 + i) * 1.5f, (real)(d0 + j) * -3.f, 0)));
			if (j > -5) linep(a, b, LAND, lvl * 5);
		}
	for (j = -5; j <= 5; j++)
		for (i = -10; i <= 10; i += 5, a = b) {
			b = proj(wobble(shore((real)(s0 + i) * 1.5f, (real)(d0 + j) * -3.f, 0)));
			if (i > -10) linep(a, b, LAND, lvl * 5);
		}
}

#ifdef SOFT
static void mill(V at, real size, real phase, real lvl)
{
	static const real r[4][2] = { { .26f, 0 }, { .20f, .35f }, { .13f, .75f }, { .04f, .95f } };
	static int tab[4][6][3], ready;         /* the tower's corners in 1/16 m for a size of 1 */
	static P2i q[4][6];
	int i, j, sz = fixs(size, 16), l8 = fixs(lvl, 8), l88 = fixs(lvl * .8f, 8), l14 = fixs(lvl * 1.4f, 8);
	Vi hb;

	if (!ready) {
		ready = 1;
		for (i = 0; i < 4; i++) for (j = 0; j < 6; j++) {
			tab[i][j][0] = km16(r[i][0] * cs((real)j * 1.0472f)); tab[i][j][1] = km16(r[i][1]); tab[i][j][2] = km16(r[i][0] * sn((real)j * 1.0472f));
		}
	}
	if (len(sub(at, camE)) > fogfar) return;
	lo_set(at);
	if (!lo_seen(km16(size * 1.7f), 4)) return;          /* the sails reach 1.65 x size from the foot */
	for (i = 0; i < 4; i++) for (j = 0; j < 6; j += 1 + LOD) {    /* LOWDETAIL: a three sided tower */
		q[i][j] = lo(mul16(tab[i][j][0], sz), mul16(tab[i][j][1], sz), mul16(tab[i][j][2], sz));
		if (i) linepi(q[i - 1][j], q[i][j], LAND, l8);
	}
	for (i = 0; i < 4; i++) for (j = 0; j < 6; j += 1 + LOD) linepi(q[i][j], q[i][(j + 1 + LOD) % 6], LAND, l88);
	hb.x = mul16(km16(.5f * .2f), sz); hb.y = mul16(km16(.82f), sz); hb.z = mul16(km16(-.86f * .2f), sz);
	for (i = 0; i < 4; i++) {
		real a = T * 1.6f + phase + (real)i * 1.5708f, c = cs(a), s = sn(a), kd = size * .72f, kw = size * .11f;
		int dx = km16(.86f * c * kd), dy = km16(s * kd), dz = km16(.5f * c * kd), wx = km16(-.86f * s * kw), wy = km16(c * kw), wz = km16(-.5f * s * kw);
		P2i h = lo(hb.x, hb.y, hb.z), t = lo(hb.x + dx, hb.y + dy, hb.z + dz);
		P2i k = lo(hb.x + dx / 5 + wx, hb.y + dy / 5 + wy, hb.z + dz / 5 + wz), m = lo(hb.x + dx + wx, hb.y + dy + wy, hb.z + dz + wz);
		linepi(h, t, CITY, l14); linepi(k, m, CITY, l8); linepi(m, t, CITY, l8);
		for (j = 1; j < 5 && !LOD; j++) {     /* the slats */
			int ex = hb.x + dx * j / 5, ey = hb.y + dy * j / 5, ez = hb.z + dz * j / 5;
			linepi(lo(ex, ey, ez), lo(ex + wx, ey + wy, ez + wz), CITY, l88);
		}
	}
}

static void box(V at, real w, real h, real d, real lvl)
{
	P2i q[8];
	int i, wi = km16(w), hi = km16(h), di = km16(d), l8 = fixs(lvl, 8);
	lo_set(at);
	for (i = 0; i < 8; i++) q[i] = lo(i & 1 ? wi : -wi, i & 4 ? hi : 0, i & 2 ? di : -di);
	for (i = 0; i < 4; i++) linepi(q[i], q[i + 4], CITY, l8);
	for (i = 0; i < 8; i += 4) {
		linepi(q[i], q[i + 1], CITY, l8); linepi(q[i + 1], q[i + 3], CITY, l8);
		linepi(q[i + 3], q[i + 2], CITY, l8); linepi(q[i + 2], q[i], CITY, l8);
	}
}
#else
static void mill(V at, real size, real phase, real lvl)
{
	static const real r[4][2] = { { .26f, 0 }, { .20f, .35f }, { .13f, .75f }, { .04f, .95f } };
	static P2 q[4][6];
	V hub, ax, up = v3(0, 1, 0);
	int i, j;

	if (len(sub(at, camE)) > fogfar) return;
	for (i = 0; i < 4; i++) for (j = 0; j < 6; j++) {
		q[i][j] = proj(add(at, mul(v3(r[i][0] * cs((real)j * 1.0472f), r[i][1], r[i][0] * sn((real)j * 1.0472f)), size)));
		if (i) linep(q[i - 1][j], q[i][j], LAND, lvl);
	}
	for (i = 0; i < 4; i++) for (j = 0; j < 6; j++) linep(q[i][j], q[i][(j + 1) % 6], LAND, lvl * .8f);
	ax = v3(.86f, 0, .5f);                  /* the sails turn across the camera's usual side */
	hub = add(at, mul(v3(.5f * .2f, .82f, -.86f * .2f), size));
	for (i = 0; i < 4; i++) {
		real a = T * 1.6f + phase + (real)i * 1.5708f, c = cs(a), s = sn(a);
		V d = mul(add(mul(ax, c), mul(up, s)), size * .72f), w = mul(add(mul(ax, -s), mul(up, c)), size * .11f);
		P2 h = proj(hub), t = proj(add(hub, d)), k = proj(add(hub, add(mul(d, .2f), w))), m = proj(add(hub, add(d, w)));
		linep(h, t, CITY, lvl * 1.4f); linep(k, m, CITY, lvl); linep(m, t, CITY, lvl);
		for (j = 1; j < 5; j++)
			line3(add(hub, mul(d, (real)j * .2f)), add(hub, add(mul(d, (real)j * .2f), w)), CITY, lvl * .8f);
	}
}

static void box(V at, real w, real h, real d, real lvl)
{
	P2 q[8];
	int i;
	for (i = 0; i < 8; i++)
		q[i] = proj(add(at, v3(i & 1 ? w : -w, i & 4 ? h : 0, i & 2 ? d : -d)));
	for (i = 0; i < 4; i++) linep(q[i], q[i + 4], CITY, lvl);
	for (i = 0; i < 8; i += 4) {
		linep(q[i], q[i + 1], CITY, lvl); linep(q[i + 1], q[i + 3], CITY, lvl);
		linep(q[i + 3], q[i + 2], CITY, lvl); linep(q[i + 2], q[i], CITY, lvl);
	}
}

#endif

static void city(int n, real grow, real lvl)
{
	V c = town(n);
	int i;
	real dist = len(sub(c, camE));

	if (grow <= 0 || dist > fogfar * .85f) return;
#ifdef SOFT
	if (!seeni(tovi(c), 3 * PRE_M + PRE_M / 4, 4)) return;    /* houses to 2.2 km out, 2.1 km high */
#endif
	for (i = 0; i < 6; i += 1 + LOD) {
		real a = hash(n * 16 + i) * 6.28f, r = .8f + 1.1f * hash(n * 16 + i + 7);
		real h = (.35f + 1.1f * hash(n * 16 + i + 3)) * grow * (1 + .45f * eKick * hash(i));
		box(add(c, v3(cs(a) * r, 0, sn(a) * r)), .14f + .12f * hash(i + n), h, .14f + .1f * hash(i * 3 + n), lvl);
	}
	if (n == 3) {                           /* Delft: the New Church */
		V b = add(c, v3(-.55f, 0, .25f));
		box(b, .13f, 1.0f * grow, .13f, lvl * 1.2f);
		for (i = 0; i < 4; i++)
			line3(add(b, v3(i & 1 ? .13f : -.13f, grow, i & 2 ? .13f : -.13f)), add(b, v3(0, 1.75f * grow, 0)), CITY, lvl * 1.3f);
	} else if (n == 11) {                   /* Amsterdam: a row of canal houses */
		for (i = 0; i < 6; i++) {
			V b = add(c, v3(-1.5f + (real)i * .42f, 0, -1.2f + (real)i * .10f));
			real h = (.6f + .25f * hash(i + 91)) * grow, s = .05f + .02f * (real)(i & 1);
			P2 q[8];
			int j;
			q[0] = proj(add(b, v3(-.19f, 0, 0)));      q[1] = proj(add(b, v3(-.19f, h, 0)));
			q[2] = proj(add(b, v3(-s, h + .12f, 0)));  q[3] = proj(add(b, v3(-s, h + .24f, 0)));
			q[4] = proj(add(b, v3(s, h + .24f, 0)));   q[5] = proj(add(b, v3(s, h + .12f, 0)));
			q[6] = proj(add(b, v3(.19f, h, 0)));       q[7] = proj(add(b, v3(.19f, 0, 0)));
			for (j = 0; j < 8; j++) linep(q[j], q[(j + 1) & 7], CITY, lvl * 1.4f);
			for (j = 1; j < 4; j++)
				line3(add(b, v3(-.1f, h * j * .25f, 0)), add(b, v3(.1f, h * j * .25f, 0)), YELLOW, lvl * (.5f + eSnare));
		}
	}
}

static void rotterdam(real grow, real lvl)
{
	V c = town(5), b = add(c, v3(1.1f, 0, .1f));
	P2 top, f1, f2;
	int i, k;

	if (grow <= 0 || len(sub(c, camE)) > fogfar) return;
#ifdef SOFT
	if (!seeni(tovi(c), 6 * PRE_M + PRE_M / 2, 4)) return;    /* the cranes reach 6 km west */
#endif
	/* the Erasmus Bridge: a bent pylon, its cables, the deck */
	top = proj(add(b, v3(.35f, 1.55f * grow, 0)));
	for (k = -1; k < 2; k += 2) {
		f1 = proj(add(b, v3(0, 0, (real)k * .16f))); f2 = proj(add(b, v3(-.12f, .75f * grow, (real)k * .07f)));
		linep(f1, f2, CITY, lvl * 1.5f); linep(f2, top, CITY, lvl * 1.5f);
		line3(add(b, v3(-1.9f, .16f, (real)k * .13f)), add(b, v3(1.0f, .16f, (real)k * .13f)), CITY, lvl * 1.3f);
		linep(top, proj(add(b, v3(1.0f, .16f, (real)k * .13f))), CITY, lvl);
		for (i = 1; i < 9; i++)
			linep(top, proj(add(b, v3(-.2f * (real)i - .1f, .16f, (real)k * .13f))), GREY, lvl * (.6f + .8f * eSnare));
	}
	/* the Euromast: a stem, the crow's nest, the needle */
	b = add(c, v3(-1.25f, 0, -.35f));
	for (k = -1; k < 2; k += 2) line3(add(b, v3((real)k * .05f, 0, 0)), add(b, v3((real)k * .035f, 1.25f * grow, 0)), CITY, lvl * 1.4f);
	for (i = 0; i < 8; i++) {
		V p = v3(cs((real)i * .7854f), 0, sn((real)i * .7854f)), n = v3(cs((real)i * .7854f + .7854f), 0, sn((real)i * .7854f + .7854f));
		V lo = add(b, v3(0, .82f * grow, 0)), hi = add(b, v3(0, .98f * grow, 0));
		line3(add(lo, mul(p, .15f)), add(lo, mul(n, .15f)), CITY, lvl * 1.3f);
		line3(add(hi, mul(p, .24f)), add(hi, mul(n, .24f)), CITY, lvl * 1.3f);
		line3(add(lo, mul(p, .15f)), add(hi, mul(p, .24f)), CITY, lvl * 1.3f);
	}
	line3(add(b, v3(0, 1.25f * grow, 0)), add(b, v3(0, 1.75f * grow, 0)), RED, lvl * (.6f + eKick));
	/* the port: cranes that lift on the anvil */
	for (i = 0; i < 4; i++) {
		V a = add(c, v3(-3.0f - (real)i * .9f, 0, -.9f - .1f * (real)i));
		real j = .5f + .5f * sn(T * .7f + i) * .4f + .25f * eAnvil;
		V m = add(a, v3(0, .85f * grow, 0)), t = add(m, v3(0, j * .7f, .95f)), h = add(m, v3(0, .1f, -.4f));
		line3(add(a, v3(-.14f, 0, -.14f)), m, CITY, lvl); line3(add(a, v3(.14f, 0, -.14f)), m, CITY, lvl);
		line3(add(a, v3(-.14f, 0, .14f)), m, CITY, lvl); line3(add(a, v3(.14f, 0, .14f)), m, CITY, lvl);
		line3(m, t, CITY, lvl * 1.2f); line3(m, h, CITY, lvl); line3(h, add(m, v3(0, .4f, 0)), CITY, lvl);
		line3(add(m, v3(0, .4f, 0)), t, CITY, lvl); line3(m, add(m, v3(0, .4f, 0)), CITY, lvl);
		line3(t, add(t, v3(0, -.5f - .3f * eAnvil, 0)), GREY, lvl);
	}
}

/* ------------------------------------------------------------- the big heart */
static V HC, HX, HY, HZ;                        /* it hangs in space, over Europe */
static real gHeart;                            /* 0 the map .. 1 the heart */
static V heart(real a, real r, real z)
{
	real s = sn(a), b = 1 + .10f * eKick, y = 2.5f + 13 * cs(a) - 5 * cs(2 * a) - 2 * cs(3 * a) - cs(4 * a);
	real x = 16 * s * s * s * r * b, sp = sn(T * .5f) * .5f, c = cs(sp), q = sn(sp);
	z *= b; y *= r * b;
	return add(HC, add(mul(HX, x * c + z * q), add(mul(HY, y), mul(HZ, z * c - x * q))));
}
static void bigheart(real lvl)
{
	static const real rz[5][2] = { { .55f, -4.5f }, { .88f, -2.6f }, { 1, 0 }, { .88f, 2.6f }, { .55f, 4.5f } };
	static P2 q[5][25];
	int i, j;
	if (lvl <= 0) return;
	for (j = 0; j < 5; j++) for (i = 0; i <= 24; i += 1 + LOD) {      /* LOWDETAIL: 12 points a ring */
		pen = j == 2 ? 2 + 2.5f * eKick : 1;
		q[j][i] = i == 24 ? q[j][0] : proj(heart((real)i * .2618f, rz[j][0], rz[j][1]));
		if (i) linep(q[j][i - 1 - LOD], q[j][i], RED, lvl * (j == 2 ? 13 : 8));
		pen = 1;
		if (j && !(i & 1)) linep(q[j - 1][i], q[j][i], PINK, lvl * 6);
	}
}

/* ----------------------------------------------------------------- the nodes */
static V npos[NN], ntip[NN];                    /* feet, antenna tip */
#ifdef SOFT
/* the pose in view space (proposal 7 of docs/maths-nofpu.md): there the camera's axes are the unit
   axes, so it is four sines and a few products, and no world pose is built nor turned back */
static int npv[NN][4][3];                       /* o, r, u, f in view space, 1/16 m */
static int ntipv[NN][3], ntv[NN][3];            /* the antenna tip in view space, for links() (faded to the foot) and node() */
#define NTIP(i) ntipw(i)
#else
static struct { V o, r, u, f; } pose[NN];       /* the body's middle and its axes */
#define NTIP(i) ntip[i]
#endif
static real nsz[NN], njoy[NN], nage[NN], nconf;
static real nfade[NN], lfade[NN];              /* the body, and the light and links it has from afar */
static real gBeach;                            /* 1: the first friends are on the hero's beach */
static real hop(int i)
{
	real a = fr(T * (125 / 60.f) * .5f + (real)(i & 1) * .5f);
	return 4 * a * (1 - a);
}
#ifndef SOFT                                    /* SOFT: in view space, in place() */
static V part(int i, real x, real y, real z)
{
	return add(add(pose[i].o, mul(pose[i].r, x)), add(mul(pose[i].u, y), mul(pose[i].f, z)));
}
static V tip(int i)                             /* it droops when all is lost, and springs back */
{
	real s = i ? 0 : sad;
	return part(i, .36f + .05f * sn(T * 7 + i) * (1 - s) + .42f * s + (i ? 0 : .22f * (glad + win(14.62f, 14.85f, .04f, M)) * sn(T * 22)), 1.35f - .55f * s, 0);
}
#endif
static void place(void)
{
	/* each circle has its own height to be seen from */
	real body[4], far[4];
	int i;

	body[0] = 1 - ss(150, 330, alt);                                far[0] = 1 - ss(500, 1100, alt);
	body[1] = ss(50, 120, alt) * (1 - ss(600, 1200, alt));          far[1] = ss(50, 120, alt) * (1 - ss(2000, 4000, alt));
	body[2] = ss(500, 900, alt) * (1 - ss(4500, 7500, alt));        far[2] = ss(500, 900, alt) * (1 - .55f * ss(4500, 7500, alt));
	body[3] = far[3] = ss(4500, 7500, alt);
	nconf = win(9.0f, 10.9f, .15f, P);
	for (i = 0; i < NN; i++) {
		int c = circle(i);
		V m = town(i), r, u;
		real k, a, b, up, conf = nconf * (i ? 1 : 1 - calm);

		nage[i] = R - N[i].on;
		nfade[i] = i ? body[c] : 1; lfade[i] = i ? far[c] : 1;
		if (c == 3 && R < 16.3f) nfade[i] = lfade[i] = 0;
		if (!i) m.y = dune(0, 0);
		else if (!c) m.y += ss(-.03f, .05f, nage[i]) * .15f;
		if (gBeach > 0 && !c) {                 /* two rows: tall dune, low beach */
			real s = (real)((i + 1) / 2) * (i & 1 ? -.62f : .62f), d = i % 4 < 2 ? 0 : .55f;
			m = shore(s, d, dune(s, d));
		}
		if (gHeart > 0 && (!i || c == 3)) {
			int slot = i ? i - NE + 1 : 0;
			real g = ss(0, 1, gHeart * 1.4f - .4f * (real)slot / 15);
			m = mix(m, heart((real)slot * (6.2832f / 15) + T * .35f, 1, 0), g);
			m = add(m, mul(HY, 12 * g * (1 - g)));
		}
		npos[i] = m;
		njoy[i] = (i ? ss(-.02f, .03f, nage[i]) : ss(2.75f, 2.9f, R)) * (1 - conf);
		if (!i && M > 14.6f && M < 16.2f) njoy[0] = ss(15.1f, 15.2f, M);
		k = (c == 3 ? .020f : .024f) * len(sub(m, camE));       /* far away they keep a size on the screen */
		nsz[i] = (k > .28f ? k : .28f) * (1 + .4f * gHeart);

#ifdef SOFT
		viewi(tovi(m), ntipv[i]);
#endif
		if (nfade[i] <= 0 || (i && P < 2.6f)) { ntip[i] = m; continue; }    /* not drawn: no pose */
		/* the pose: it sways, rocks and hops; the links hang on the tip of its antenna */
		a = .35f * sn(T * 1.3f + i * 2) * (i ? 1 : 1 - .8f * sad) + conf * .5f * sn(T * 11 + i);
		b = conf * .25f * sn(T * 8 + i * 3) + njoy[i] * .12f * sn(T * 6.545f + i);
		up = 1.0f + njoy[i] * .55f * hop(i) * (R > 5 ? 1 : .5f);
		if (!i) {                               /* a slump, a sob, a jump */
			b += .13f * sad + .03f * sad * sn(T * 17) * ss(.3f, 1, sn(T * 1.9f));
			up += .8f * glad * hop(0) - .10f * sad;
		}
#ifdef SOFT
		{
			int ca = fixs(cs(a), 30), sa = fixs(sn(a), 30), s16 = km16(nsz[i]), k, tx, ty, nf = fixs(nfade[i], 16), up16 = fixs(up, 16);
			int cbs = mulhi(fixs(cs(b), 30), s16) << 2, sbs = mulhi(fixs(sn(b), 30), s16) << 2;
			int *o = npv[i][0], *rv = npv[i][1], *uv = npv[i][2], *fv = npv[i][3], *mv = ntipv[i], *t = ntv[i];
			real sd = i ? 0 : sad;
			rv[0] = mulhi(cbs, ca) << 2; rv[1] = sbs; rv[2] = -(mulhi(cbs, sa) << 2);
			uv[0] = -(mulhi(sbs, ca) << 2); uv[1] = cbs; uv[2] = mulhi(sbs, sa) << 2;
			fv[0] = mulhi(s16, sa) << 2; fv[1] = 0; fv[2] = mulhi(s16, ca) << 2;
			tx = fixs(.36f + .05f * sn(T * 7 + i) * (1 - sd) + .42f * sd + (i ? 0 : .22f * (glad + win(14.62f, 14.85f, .04f, M)) * sn(T * 22)), 16);   /* tip() */
			ty = fixs(1.35f - .55f * sd, 16);
			for (k = 0; k < 3; k++) {
				o[k] = mv[k] + mul16(uv[k], up16);
				t[k] = o[k] + mul16(rv[k], tx) + mul16(uv[k], ty);
				mv[k] += mul16(t[k] - mv[k], nf);
			}
		}
#else
		r = sub(mul(camR, cs(a)), mul(camF, sn(a)));
		pose[i].f = mul(add(mul(camF, cs(a)), mul(camR, sn(a))), nsz[i]);
		u = sub(mul(camU, cs(b)), mul(r, sn(b)));
		pose[i].r = mul(add(mul(r, cs(b)), mul(camU, sn(b))), nsz[i]);
		pose[i].u = mul(u, nsz[i]);
		pose[i].o = add(m, mul(pose[i].u, up));
		ntip[i] = mix(m, tip(i), nfade[i]);
#endif
	}
}

static void heartlet(real x, real y, real r, int hue, real lvl)
{
	int i;
	real px = 0, py = 0;
	for (i = 0; i <= 12; i++) {
		real a = (real)i * .5236f, s = sn(a), nx = x + 16 * s * s * s * r * .06f;
		real ny = y - (13 * cs(a) - 5 * cs(2 * a) - 2 * cs(3 * a) - cs(4 * a)) * r * .06f;
		if (i) line2(px, py, nx, ny, hue, lvl);
		px = nx; py = ny;
	}
}

static int nn;
#ifdef SOFT                                     /* the pose in the camera's frame, from node(): a corner is 9 multiplies */
static P2i npt(real x, real y, real z)
{
	int a = fixs(x, 16), b = fixs(y, 16), c = fixs(z, 16), v[3], k;
	const int (*n)[3] = npv[nn];
	for (k = 0; k < 3; k++) v[k] = n[0][k] + mul16(n[1][k], a) + mul16(n[2][k], b) + mul16(n[3][k], c);
	return projvi(v);
}
#define NP2 P2i
#define LINEP(a, b, h, l) linepi(a, b, h, fixs(l, 8))
#define PROJ(v) proji(tovi(v))
#define TOP2(p) top2(p)
#else
static P2 npt(real x, real y, real z) { return proj(part(nn, x, y, z)); }
#endif
#ifdef SOFT
static void node(int i, real lvl)
{
	real dist = len(sub(npos[i], camE)), s, px, awake = ss(-.02f, .03f, nage[i]);
	real joy = njoy[i], mood, lid, conf = nconf * (i ? 1 : 1 - calm), lost = win(9.9f, 10.9f, .2f, P);
	int hue = awake > .5f ? N[i].hue : GREY, j;
	NP2 q[8], a, b;
	int back;

	if (dist > fogfar * .95f || lvl <= .02f) return;
	nn = i;
	s = nsz[i];
	px = s * H / dist;                      /* its half size on the screen */
	/* the face: sad and alone, glad with friends, lost in the confusion */
	mood = i ? 1 : -.7f + .5f * win(1.1f, 1.8f, .15f, P) + 1.7f * ss(2.74f, 2.8f, P);
	if (i && !(awake > .5f)) mood = 0;
	mood = mood * (1 - conf) + conf * (.8f * sn(T * 9 + i)) * (1 - lost) - lost;
	if (!i && M > 14.6f && M < 16.2f) mood = .25f * ss(14.63f, 14.8f, M) + .95f * ss(15.08f, 15.22f, M);
	lid = fr(T * .23f + hash(i)) < .03f ? .15f : 1;
	if (!i) lid += .35f * win(14.64f, 15.12f, .05f, M);
	if (!i && sad > 0) {
		mood = mood * (1 - sad) - 1.25f * sad;
		lid = 1 - .45f * ss(13.5f, 13.8f, M) - .25f * ss(13.9f, 14.15f, M) - .14f * ss(14.3f, 14.4f, M) + .84f * ss(14.62f, 14.66f, M);
	}
	if (awake < .5f) { lid = .1f; lvl *= .55f; }
	else lvl *= 1 - .45f * lost * (i > 0);

	for (j = 0; j < 8; j++) q[j] = npt(j & 1 ? .55f : -.55f, j & 2 ? .7f : -.7f, j & 4 ? .3f : -.3f);
	{                                       /* level of detail (proposal 3c): a back face within 0.75 px of the front is not drawn, nor the depth edges */
		int d = 0, k;
		for (k = 0; k < 8; k++) if (q[k].z <= NEARI || q[k].far) d = 1 << 30;
		for (k = 0; k < 4 && d < 49152; k++) {
			int dx = q[k + 4].x - q[k].x, dy = q[k + 4].y - q[k].y, e = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
			if (e > d) d = e;
		}
		back = !LOD && d >= 49152;
	}
	for (j = 0; j < (back ? 8 : 4); j += 4) {            /* a bold front, a thin back */
		real l = lvl * (j ? 8 : 15);
		penw = j ? 0 : s * .065f;
		LINEP(q[j], q[j + 1], hue, l); LINEP(q[j + 1], q[j + 3], hue, l);
		LINEP(q[j + 3], q[j + 2], hue, l); LINEP(q[j + 2], q[j], hue, l);
	}
	penw = 0;
	if (back) for (j = 0; j < 4; j++) LINEP(q[j], q[j + 4], hue, lvl * 8);
	a = npt(.36f, .7f, 0); b = projvi(ntv[i]);
	penw = s * .05f;
	if (!i && sad > 0) { NP2 m = npt(.36f + .14f * sad, .7f + .33f, 0); LINEP(a, m, hue, lvl * 14); a = m; }
	LINEP(a, b, hue, lvl * 14); penw = 0;
	{                                       /* the antenna's tip pulses with the beat */
		P2 B = TOP2(b);
		real r = px * (.09f + .10f * eKick + .06f * eSnare);
		if (r < 1) line2(B.x - r, B.y, B.x + r, B.y, TEXT, lvl * 14);     /* under a pixel: one line (3c) */
		else if (LOD) { line2(B.x - r, B.y, B.x + r, B.y, TEXT, lvl * 14); line2(B.x, B.y - r, B.x, B.y + r, TEXT, lvl * 14); }
		else {
		line2(B.x - r, B.y, B.x, B.y - r, TEXT, lvl * 14); line2(B.x, B.y - r, B.x + r, B.y, TEXT, lvl * 14);
		line2(B.x + r, B.y, B.x, B.y + r, TEXT, lvl * 14); line2(B.x, B.y + r, B.x - r, B.y, TEXT, lvl * 14);
		}
	}
	if (px < 7) return;
	penw = s * .04f;
	for (j = -1; j < 2; j += 2) {
		real x = (real)j * .24f;
		LINEP(npt(x, -.7f, 0), npt(x, -.95f, 0), hue, lvl * 12);        /* feet */
		LINEP(npt(x, -.95f, 0), npt(x + (real)j * .12f, -.95f, -.1f), hue, lvl * 12);
		if (joy > .7f && lid == 1 && (i || P > 3) && fr(T * .11f + hash(i + 9)) < .6f) {   /* ^ ^ */
			NP2 t = npt(x, .33f, -.3f);
			LINEP(npt(x - .12f, .15f, -.3f), t, TEXT, lvl * 15); LINEP(t, npt(x + .12f, .15f, -.3f), TEXT, lvl * 15);
		} else {
			real h = .16f * lid * (1 + conf * .5f * j), w = .09f;
			NP2 l, r, t = npt(x, .2f + h, -.3f), u = npt(x, .2f - h, -.3f);
			if (LOD) { LINEP(t, u, TEXT, lvl * 15); continue; }         /* LOWDETAIL: an eye is a stroke */
			l = npt(x - w, .2f, -.3f); r = npt(x + w, .2f, -.3f);
			LINEP(l, t, TEXT, lvl * 15); LINEP(t, r, TEXT, lvl * 15); LINEP(r, u, TEXT, lvl * 15); LINEP(u, l, TEXT, lvl * 15);
		}
	}
	if (!i && sad > .05f) {
		real t = M - 14.2f, y = .2f - .16f * lid - .10f, r = .055f * ss(0, .07f, t), v;
		for (j = -1; j < 2; j += 2)             /* the brows */
			LINEP(npt((real)j * .12f, .56f, -.3f), npt((real)j * .38f, .46f - .06f * sad, -.3f), TEXT, 13 * sad);
		v = ss(.08f, .20f, t);                  /* the tear: it wells up, runs down the cheek, drops in the sand */
		if (t > .08f) LINEP(npt(.27f, y, -.3f), npt(.27f, y - .62f * v, -.3f), TEAR, 7 * sad);
		y -= .62f * v; v = cl((t - .20f) / .0375f); y -= 1.0f * v * v;
		if (t > 0 && v < 1) {
			NP2 p, q = npt(.27f, y + 1.9f * r, -.3f);
			for (j = 1; j <= 8; j++, q = p) {
				p = npt(.27f + r * (j < 8 ? sn((real)j * .7854f) : 0) * (j == 1 || j == 7 ? .8f : 1), j == 8 ? y + 1.9f * r : y + r * cs((real)j * .7854f), -.3f);
				LINEP(q, p, TEAR, 15);
			}
		} else if (v >= 1 && t < .32f)          /* a splash */
			for (j = -1; j < 2; j++) {
				real k = (t - .2375f) * 12;
				LINEP(npt(.27f + (real)j * .16f * k, -.95f + .22f * k * (2 - k) * (j ? 1 : 1.5f), -.3f), npt(.27f + (real)j * .22f * k, -.95f + .30f * k * (2 - k) * (j ? 1 : 1.5f), -.3f), TEAR, 15 * (1 - k));
			}
	}
	for (j = 0; j <= 6; j += 1 + LOD, a = b) {
		real x = (real)(j - 3) / 3.f;
		b = npt(x * .28f, -.27f + mood * .17f * (x * x - .5f) + conf * (1 - lost) * .05f * sn((real)j * 2.6f + T * 12), -.3f);
		if (j) LINEP(a, b, TEXT, lvl * 15);
	}
	penw = 0;
	/* what it says */
	{
	P2 a = TOP2(npt(0, 1.75f, 0));
	s = px * .62f; s = s > 26 ? 26 : s < 8 ? 8 : s;
	if (a.z <= .1f) return;
	if (conf > .5f && !lost && px > 9)
		text(a.x - s * .3f, a.y + s * .3f * sn(T * 6 + i), s * 1.4f, "?", 1, RED, 14 * lvl);
	{                                       /* a small heart when a link is made, and in the end */
		real h = nage[i];
		if (!i && M > 15.2f && M < 15.8f) {      /* joy! */
			h = fr((M - 15.2f) * (1 / .3f));
			pen = 2; heartlet(a.x, a.y - h * H * .12f, s * 1.1f, RED, 15 * (1 - h * h)); pen = 1;
		}
		if (i && h > 0 && h < .35f && !N[i].hi)
			heartlet(a.x, a.y - h * 60, s * .8f, RED, 15 * (1 - h * 2.6f) * lvl);
		if (gBeach > .9f && R > 20 && fr(T * .16f + hash(i)) < .35f) {
			h = fr(T * .16f + hash(i)) * 2.86f;
			heartlet(a.x, a.y - h * H * .1f, s * .6f, RED, 14 * (1 - h));
		}
	}
	}
}
#else
static void node(int i, real lvl)
{
	real dist = len(sub(npos[i], camE)), s, px, awake = ss(-.02f, .03f, nage[i]);
	real joy = njoy[i], mood, lid, conf = nconf * (i ? 1 : 1 - calm), lost = win(9.9f, 10.9f, .2f, P);
	int hue = awake > .5f ? N[i].hue : GREY, j;
	P2 q[8], a, b;

	if (dist > fogfar * .95f || lvl <= .02f) return;
	nn = i;
	s = nsz[i];
	px = s * H / dist;                      /* its half size on the screen */
	/* the face: sad and alone, glad with friends, lost in the confusion */
	mood = i ? 1 : -.7f + .5f * win(1.1f, 1.8f, .15f, P) + 1.7f * ss(2.74f, 2.8f, P);
	if (i && !(awake > .5f)) mood = 0;
	mood = mood * (1 - conf) + conf * (.8f * sn(T * 9 + i)) * (1 - lost) - lost;
	if (!i && M > 14.6f && M < 16.2f) mood = .25f * ss(14.63f, 14.8f, M) + .95f * ss(15.08f, 15.22f, M);
	lid = fr(T * .23f + hash(i)) < .03f ? .15f : 1;
	if (!i) lid += .35f * win(14.64f, 15.12f, .05f, M);
	if (!i && sad > 0) {
		mood = mood * (1 - sad) - 1.25f * sad;
		lid = 1 - .45f * ss(13.5f, 13.8f, M) - .25f * ss(13.9f, 14.15f, M) - .14f * ss(14.3f, 14.4f, M) + .84f * ss(14.62f, 14.66f, M);
	}
	if (awake < .5f) { lid = .1f; lvl *= .55f; }
	else lvl *= 1 - .45f * lost * (i > 0);

	for (j = 0; j < 8; j++) q[j] = npt(j & 1 ? .55f : -.55f, j & 2 ? .7f : -.7f, j & 4 ? .3f : -.3f);
	for (j = 0; j < 8; j += 4) {            /* a bold front, a thin back */
		real l = lvl * (j ? 8 : 15);
		penw = j ? 0 : s * .065f;
		linep(q[j], q[j + 1], hue, l); linep(q[j + 1], q[j + 3], hue, l);
		linep(q[j + 3], q[j + 2], hue, l); linep(q[j + 2], q[j], hue, l);
	}
	penw = 0;
	for (j = 0; j < 4; j++) linep(q[j], q[j + 4], hue, lvl * 8);
	a = npt(.36f, .7f, 0); b = proj(tip(i));
	penw = s * .05f;
	if (!i && sad > 0) { P2 m = npt(.36f + .14f * sad, .7f + .33f, 0); linep(a, m, hue, lvl * 14); a = m; }
	linep(a, b, hue, lvl * 14); penw = 0;
	{                                       /* the antenna's tip pulses with the beat */
		real r = px * (.09f + .10f * eKick + .06f * eSnare);
		line2(b.x - r, b.y, b.x, b.y - r, TEXT, lvl * 14); line2(b.x, b.y - r, b.x + r, b.y, TEXT, lvl * 14);
		line2(b.x + r, b.y, b.x, b.y + r, TEXT, lvl * 14); line2(b.x, b.y + r, b.x - r, b.y, TEXT, lvl * 14);
	}
	if (px < 7) return;
	penw = s * .04f;
	for (j = -1; j < 2; j += 2) {
		real x = (real)j * .24f;
		linep(npt(x, -.7f, 0), npt(x, -.95f, 0), hue, lvl * 12);        /* feet */
		linep(npt(x, -.95f, 0), npt(x + (real)j * .12f, -.95f, -.1f), hue, lvl * 12);
		if (joy > .7f && lid == 1 && (i || P > 3) && fr(T * .11f + hash(i + 9)) < .6f) {   /* ^ ^ */
			P2 t = npt(x, .33f, -.3f);
			linep(npt(x - .12f, .15f, -.3f), t, TEXT, lvl * 15); linep(t, npt(x + .12f, .15f, -.3f), TEXT, lvl * 15);
		} else {
			real h = .16f * lid * (1 + conf * .5f * j), w = .09f;
			P2 l = npt(x - w, .2f, -.3f), r = npt(x + w, .2f, -.3f), t = npt(x, .2f + h, -.3f), u = npt(x, .2f - h, -.3f);
			linep(l, t, TEXT, lvl * 15); linep(t, r, TEXT, lvl * 15); linep(r, u, TEXT, lvl * 15); linep(u, l, TEXT, lvl * 15);
		}
	}
	if (!i && sad > .05f) {
		real t = M - 14.2f, y = .2f - .16f * lid - .10f, r = .055f * ss(0, .07f, t), v;
		for (j = -1; j < 2; j += 2)             /* the brows */
			linep(npt((real)j * .12f, .56f, -.3f), npt((real)j * .38f, .46f - .06f * sad, -.3f), TEXT, 13 * sad);
		v = ss(.08f, .20f, t);                  /* the tear: it wells up, runs down the cheek, drops in the sand */
		if (t > .08f) linep(npt(.27f, y, -.3f), npt(.27f, y - .62f * v, -.3f), TEAR, 7 * sad);
		y -= .62f * v; v = cl((t - .20f) / .0375f); y -= 1.0f * v * v;
		if (t > 0 && v < 1) {
			P2 p, q = npt(.27f, y + 1.9f * r, -.3f);
			for (j = 1; j <= 8; j++, q = p) {
				p = npt(.27f + r * (j < 8 ? sn((real)j * .7854f) : 0) * (j == 1 || j == 7 ? .8f : 1), j == 8 ? y + 1.9f * r : y + r * cs((real)j * .7854f), -.3f);
				linep(q, p, TEAR, 15);
			}
		} else if (v >= 1 && t < .32f)          /* a splash */
			for (j = -1; j < 2; j++) {
				real k = (t - .2375f) * 12;
				linep(npt(.27f + (real)j * .16f * k, -.95f + .22f * k * (2 - k) * (j ? 1 : 1.5f), -.3f), npt(.27f + (real)j * .22f * k, -.95f + .30f * k * (2 - k) * (j ? 1 : 1.5f), -.3f), TEAR, 15 * (1 - k));
			}
	}
	for (j = 0; j <= 6; j++, a = b) {
		real x = (real)(j - 3) / 3.f;
		b = npt(x * .28f, -.27f + mood * .17f * (x * x - .5f) + conf * (1 - lost) * .05f * sn((real)j * 2.6f + T * 12), -.3f);
		if (j) linep(a, b, TEXT, lvl * 15);
	}
	penw = 0;
	/* what it says */
	a = npt(0, 1.75f, 0); s = px * .62f; s = s > 26 ? 26 : s < 8 ? 8 : s;
	if (a.z <= .1f) return;
	if (conf > .5f && !lost && px > 9)
		text(a.x - s * .3f, a.y + s * .3f * sn(T * 6 + i), s * 1.4f, "?", 1, RED, 14 * lvl);
	{                                       /* a small heart when a link is made, and in the end */
		real h = nage[i];
		if (!i && M > 15.2f && M < 15.8f) {      /* joy! */
			h = fr((M - 15.2f) * (1 / .3f));
			pen = 2; heartlet(a.x, a.y - h * H * .12f, s * 1.1f, RED, 15 * (1 - h * h)); pen = 1;
		}
		if (i && h > 0 && h < .35f && !N[i].hi)
			heartlet(a.x, a.y - h * 60, s * .8f, RED, 15 * (1 - h * 2.6f) * lvl);
		if (gBeach > .9f && R > 20 && fr(T * .16f + hash(i)) < .35f) {
			h = fr(T * .16f + hash(i)) * 2.86f;
			heartlet(a.x, a.y - h * H * .1f, s * .6f, RED, 14 * (1 - h));
		}
	}
}
#endif

#ifdef SOFT
static V ntipw(int i)                           /* the tip in the world, for say() and label() */
{
	int w[3];
	unviewi(ntipv[i], w);
	return v3(xfloat::mk(w[0], 0) / PRE_M, xfloat::mk(w[1], 0) / PRE_M, xfloat::mk(w[2], 0) / PRE_M);
}
#endif
static void say(int i, const char *s, real from, real to)
{
	V p = add(NTIP(i), mul(camU, nsz[i] * .5f));
	real z = (real)H / 30.f, l = win(from, to, .03f, M);
	P2 q;
	if (l <= 0) return;
	q = proj(p);
	if (q.z <= .1f) return;
	text(q.x - textw(s, z) * .5f, q.y - z * .6f, z, s, ftoi((M - from) * 110), i ? N[i].hue : AMBER, 15 * l);
}

static void label(int i, real lvl)
{
	real age = nage[i], l, z = (real)H / 48.f;
	int c = circle(i);
	P2 q;
	if (age < 0 || R < 3.9f || R > 19.2f || (R > 12.2f && c < 3)) return;
	if (N[i].hi && age < .42f) {                    /* everyone says hello in their own way */
		q = proj(add(NTIP(i), mul(camU, nsz[i] * .6f)));
		if (q.z > .1f) { pen = 1.5f; text(q.x - textw(N[i].hi, z * 1.5f) * .5f, q.y, z * 1.5f, N[i].hi, ftoi(age * 160), N[i].hue, 15 * lvl * (1 - ss(.3f, .42f, age))); pen = 1; }
	}
	l = 14 - age * 14; if (l < 5) l = 5;
	if (c == 3) l *= 1 - ss(.7f, 1, age);
	if (c == 1) l *= 1 - ss(440, 600, alt);
	if (!c && alt < 5 && age > .5f) return;
	if (!c && alt > 25 && age > .4f && (i < 2 || i == 4)) return;   /* too close together from up here */
	if (!c && alt > 60 && i != 5 && i != 11 && i != 12) l *= 1 - ss(60, 110, alt);
	l *= lvl * (1 - ss(12, 12.2f, R) * (c < 3));
	if (LOD && age >= .4f) return;                  /* LOWDETAIL: the name while it has its colour */
	q = proj(c ? npos[i] : town(i));
	if (q.z <= .1f || q.z > fogfar * .8f) return;
	text(q.x - textw(N[i].name, z) * .5f, q.y + z * (c ? 1.6f : 2), z, N[i].name, ftoi(age * 200), age < .4f ? N[i].hue : GREY, l);
}

/* ------------------------------------------------------------- the wildlife */
/* strokes in pairs of letters, x and y from a to z, a space lifts the pen */
enum { LLAMA, CAMEL, ELEPHANT, PANDA, KANGAROO, WHALE, MOOSE, PENGUIN, KIWI, PYRAMIDS, PALMS, POND, ROCKET, BUN, LETTUCE, PATTY,
	BAOBAB, LEAVES, PEAKS, SNOW, SNOWMAN, CARROT, VOLCANO, LAVA, MOAI,
	EIFFEL, BIGBEN, COLOSSEUM, PISA, GATE, TEMPLE, DOM, MARTINI, DISH, ECHO, EUROMAST, HACK, RING,
	CHRIST, SHIP, COW, VIKING, SAIL };
static const char *const beast[] = {
	"dadgcjcnepjoopqrqwpzrxtztxwwxuuttnrirapapgmhhhgfgada cnaoal gogkmkmo gmikjmlkmm tvuv",
	"eaehdkenhojsltnrpnsmupuuvwyvztwswnujrhrapaphhhgfgaea dlbkbg wuxu",
	"dadlfqksprsuwtypyhzezcxcwfvjsirgranangigiada qsmpmkpjsmspqs vjyizk dmbjbg upvp",
	"mxqwstspqmmlimgpgtiwmx gyixivguevexgy syuxuvsuqvqxsy jtkskqjpiqisjt ptqsqqppoqospt lonomnlo hnejedharaudujrn ejijjgff ujwlumrj hejdjbhafbfdhe retdtbrapbpdre uevlxw wqzswqtt xuzx",
	"abfcifiklposovnzpxqzrwuuutrsqprnunvlrlqiqfoctbtamakcfaab jjmkpipf rusu",
	"aibmfplprmvkwnuqxpzrznxjugndgdbfai aiehii hkik gqguewcu guiwku lfnbpf",
	"wawixmvpppmrjrhqcmbkdjhljkkhkamamhthufuawa irgtcsawdvdygwizjvjr krmuqtsxpwozmxku fkfh goho",
	"mzjyiufofgicqctgtoqupymz msjqijkeoeqjpqms kumrouku fochfj towhtj icgalalc ncnasaqc kwlw nwow",
	"ckdohrmrpuswvvwtyozhwourropjlgggdick gnjlmn igjdiala mhndmapa ttut",
	"gcorzeragc orra jhqgvj lmplsn igekaefcgc ekfc",
	"gdgjjs boetjsotro eyhwjsmwpx emgpjsmoml uduk pirmukxmzi soukxo",
	"ngtgxezdxctanahadbbddehgng jdmd ocsc",
	"nzkukgqgqunz kuqu nsprppnolplrns kmgekg qmueqg lgkeqepg",
	"cndshvnwtvxsyncn hrir mtnt srtr cfyfwaeacf",
	"aldjgmjjmmpjsmvjzm",
	"cjbicgygziyj",
	"iainepbrfrhvjrlqnwpqrruvuryruormraia lbll ocom",
	"cveuescrasaucv hykxkvhuevexhy nzqyqwnvkwkynz uyxxxvuurvrxuy xuztzrxqvrvtxu",
	"aahokjpvukwnzaaa pongpa uksf",
	"mopvspqnppommo fkhojlijhlgjfk",
	"nkrjthtdrbnajbhdhhjjnk nqpprormplnklljmjolpnq nwpvquqsprnqlrkskulvnw iwsw kwkzqzqw jnercq ereu rnwryq wrwu nnon ngog lumu oupu",
	"nttsnsnt",
	"aafgjolnonqougzaaa gfid tfrc",
	"jolnonqo lnkjmhld onpjog",
	"gahffigrfthzszuttruisftaga ftlrorut lrjjminiqjor hpko posp jfngqf frdrdjfj urwrwjuj",
	"dahajengretaxarjpqoxnzmxlqjjda iisi koqo jjpo rjlo",
	"jajpipivnzsvsprpraja ipsp ivsv nuotpsornqmrlsmtnu nunsos mbmn obon",
	"bdbnerjtptpovnykydsahabd bjhhshyi bnhmpmvn ecefgegb jajelela oaoeqeqa tbtevfvc",
	"ganasvlvga nvnyryrv hfof ijpj jnqn krrr",
	"babn fafn jajn qaqn uaun yayn anznzraran hrhtstsr jtkwmvnyovqt",
	"aonvzoao bobmymyo bcyczaaabc dcdm gcgm lclm ocom tctm wcwm",
	"hahksksaha ikirrrrk krkvnzpvpr lblgniogob lllonpoool",
	"iailrlraia jljqqqql kqktptpq ltnzot nkpjphnglhljnk laleoeoa",
	"fweqhknhvifw fwrtvi kigapali",
	"qxuwvs tzxyyu",
	"laln onoala inrnuqusfsfqin fquq lsmxnxos kupu mxmz jaqa",
	"elgt ilkt dnkn erlr mokjpj omof rnvnvjrjrfvf",
	"mzryvvyrzmyiverbnaibeebiambreviymz",
	"kakoepaqasktlupuqtzszqvpqoqaka nzoypxownvmwlxmynz eqgnkm vqtnqm mpmb orob",
	"bgfbtbygbg mgmz nxniwinx lwlieilw aadbgajbmapbsavbza",
	"wawixmvqjqhsftbpbnemhnijiakakitiuawa ftev hsju mqmmplrnrq pipgsgsi wozkzf eqfq jqjnlnlq titkwl",
	"eidnbncqfqgmhiuivnxpwitdhdei ninz khlgkfjgkh ohpgofngoh shtgsfrgsh abecibmcqbuczb",
	"hwtwvlflhw kwjl qwrl",
};
/* z pixels for a step, turned by the angle of cosine c and sine k */
static void sketch(int what, real ox, real oy, real z, real c, real k, real up, int hue, real l)
{
	const char *t = beast[what];
#ifdef SOFT                                     /* on a 16.16 screen: in integers */
	int far = 0, x16 = fx16(ox, &far), y16 = fx16(oy, &far), z16 = fixs(z, 16), u16 = fixs(up, 16), c14 = fixs(c, 14), k14 = fixs(k, 14), li = ftoi(l);
	if (!far && !(z16 >> 22) && !(u16 >> 26)) {
		int px = 0, py = 0, pen16 = fixs(pen, 16), go = 0;
		if (li < 1) return;
		for (; *t; t++) {
			int dx, dy, x, y;
			if (*t == ' ') { go = 0; continue; }
			if (LOD && (go & 1) && t[2] && t[2] != ' ') { t++; go++; continue; }  /* LOWDETAIL: every second point of a stroke, its ends kept */
			dx = mul16(((*t++ - 'a') << 16) - (25 << 15), z16); dy = mul16(((*t - 'a') << 16) + u16, z16);
			x = x16 + mul14(dx, c14) + mul14(dy, k14); y = y16 - mul14(dy, c14) + mul14(dx, k14);
			if (go) line2i(px, py, x, y, hue, li > 15 ? 15 : li, pen16);
			px = x; py = y; go++;
		}
		return;
	}
#endif
	real x0 = 0, y0 = 0;
	int on = 0;
	for (; *t; t++) {
		real x, y, dx, dy;
		if (*t == ' ') { on = 0; continue; }
		dx = ((real)(*t++ - 'a') - 12.5f) * z; dy = (*t - 'a' + up) * z;
		x = ox + dx * c + dy * k; y = oy - dy * c + dx * k;
		if (on) line2(x0, y0, x, y, hue, l);
		x0 = x; y0 = y; on = 1;
	}
}
typedef struct { u8 what, hue; real lon, lat, size; } FIG;
/* size: a step in the drawing, in km on the globe and in pixels of a 480 high screen on a map; there dx pixels put it beside its city */
static void crowd(const FIG *a, int n, real lvl, int map, real dx)
{
	if (lvl <= 0) return;
	pen = 1.4f;
	for (; n--; a++) {
		V p = surf(a->lon, a->lat);
		int w = a->what, still = w >= PYRAMIDS && w < CHRIST;
		real l = lvl * 14 * viss(p), b = still ? 0 : (w == CHRIST ? .2f : .09f) * sn(T * 6.545f + a->lon), c = cs(b), k = sn(b);
		real up = still ? 0 : hop((int)a->lon) * (w == KANGAROO ? 7 : 1.5f), z;
		P2 q;
		if (l < 1) continue;
		q = proj(map ? wobble(p) : p);
		if (q.z < .1f) continue;
		z = a->size * (map ? (real)H / 480.f : H / q.z); q.x += dx * H / 480.f;
#ifdef SOFT
		{                                       /* the drawing within 26 + up steps of q, turned a little, hopping */
			real e = z * (36 + up) + 4;          /* 36: the samba's step and hop come after this */
			if (q.x < -e || q.x > W + e || q.y < -e || q.y > H + e) continue;
		}
#endif
		if (w == KANGAROO) { c = -c; k = -k; }  /* down under */
		if (w == CHRIST) {                      /* samba: a hop on every beat, a step to each side */
			real h = fr(T * (125 / 60.f));
			up = 14 * h * (1 - h); q.x += 3 * z * sn(T * 6.545f + a->lon);
		}
		if (w >= BUN && w <= PATTY) z *= 1 + .12f * eKick;
		if (w == ECHO) l *= .35f + .65f * eKick;
		sketch(w, q.x, q.y, z, c, k, up, a->hue, l);
	}
	pen = 1;
}
#define CROWD(a, lvl, map, dx) crowd(a, sizeof a / sizeof *a, lvl, map, dx)
static void zoo(real lvl)
{
	static const FIG A[] = {
		{ LLAMA, YELLOW, -67, -17, 34 }, { MOOSE, ORANGE, -104, 53, 34 }, { WHALE, BLUE, -140, -8, 36 },
		{ PENGUIN, TEXT, -130, -79, 32 }, { KANGAROO, ORANGE, 131, -15, 36 }, { PANDA, TEXT, 107, 27, 32 },
		{ ELEPHANT, GREY, 19, -9, 38 }, { ELEPHANT, GREY, 7, 1, 22 }, { CAMEL, AMBER, 13, 18, 32 }, { CAMEL, AMBER, -8, 19, 22 },
		{ POND, BLUE, 2, 19, 26 }, { PALMS, GREEN, 2, 19, 30 }, { PYRAMIDS, YELLOW, 29, 25, 32 }, { KIWI, PINK, -166, -42, 30 },
		{ BUN, AMBER, -98, 35, 27 }, { LETTUCE, GREEN, -98, 35, 27 }, { PATTY, RED, -98, 35, 27 },
		{ SHIP, TEXT, -40, 14, 28 }, { BAOBAB, AMBER, 47, -22, 26 }, { LEAVES, GREEN, 47, -22, 26 }, { PEAKS, GREY, 90, 35, 24 },
		{ SNOW, TEXT, 90, 35, 24 }, { SNOWMAN, TEXT, 98, 60, 28 }, { VOLCANO, GREY, -18.5f, 64.4f, 21 }, { LAVA, RED, -18.5f, 64.4f, 21 },
		{ MOAI, GREY, -109, -28, 30 }, { CHRIST, TEXT, -37, -10, 27 }, { CARROT, ORANGE, 98, 60, 28 },
	};
	CROWD(A, lvl, 0, 0);
}
static void landmarks(void)
{
	static const FIG HOLLAND[] = {
		{ EUROMAST, TEXT, 3.75f, 51.95f, 1.6f }, { DOM, YELLOW, 5.5f, 52.12f, 1.3f }, { RING, BLUE, 6.17f, 52.0f, 1.25f }, { HACK, TEXT, 6.17f, 52.0f, 1.25f },
		{ MARTINI, ORANGE, 7.05f, 53.3f, 1.3f }, { DISH, TEXT, 6.5f, 52.72f, 1.2f }, { ECHO, AMBER, 6.5f, 52.72f, 1.2f }, { COW, TEXT, 5.65f, 52.76f, 1.15f },
	}, EUROPE[] = {
		{ VIKING, AMBER, 2, 64, 1.6f }, { SAIL, RED, 2, 64, 1.6f }, { PISA, TEXT, 10.4f, 43.7f, 1.2f },
	}, WEST[] = { { BIGBEN, YELLOW, -.12f, 51.51f, 1.3f }, { TEMPLE, TEXT, 23.73f, 37.98f, 1.2f },
	}, EAST[] = { { EIFFEL, AMBER, 2.35f, 48.86f, 1.25f }, { COLOSSEUM, TEXT, 12.5f, 41.9f, 1.2f }, { GATE, YELLOW, 13.4f, 52.52f, 1.1f },
	};
	real nl = ss(90, 170, alt) * (1 - ss(420, 650, alt)), eu = ss(700, 1300, alt) * (1 - ss(4200, 6500, alt));
	CROWD(HOLLAND, nl, 1, 0);
	CROWD(EUROPE, eu, 1, 0); CROWD(WEST, eu, 1, -25); CROWD(EAST, eu, 1, 25);
	if (nl > 0) { pen = 3; line3(wobble(surf(5.05f, 52.93f)), wobble(surf(5.37f, 53.07f)), TEXT, 13 * nl); pen = 1; }     /* the Afsluitdijk */
}
static void eruption(real lvl)                 /* Iceland: stones fly on every beat, over a glow */
{
	V p = surf(-18.5f, 64.4f);
	real l = 15 * lvl * vis(p), z, b = T * (125 / 60.f);
	P2 q;
	int i;
	if (l < 1) return;
	q = proj(p); z = 21 * H / q.z; q.y -= 13.5f * z;
	for (i = 0; i < 9; i++) {
		int n = ftoi(b - .5f);
		real t = b - n, h = hash(n * 9 + i), u = t + .12f, vx = (h - .5f) * 26, vy = 34 + 18 * hash(n * 9 + i + 40);
		pen = i % 3 ? 2 : 2.8f;
		line2(q.x + vx * t * z, q.y - (vy - 38 * t) * t * z, q.x + vx * u * z, q.y - (vy - 38 * u) * u * z,
		      i % 3 == 0 ? YELLOW : i % 3 == 1 ? ORANGE : RED, l * (1 - t * t));
	}
	pen = 1;
}
/* it stands in Florida, lights up on the beat and curves away over the Atlantic */
#define LIFTOFF 17.0f
static void arcaway(real u, real *x, real *y)
{
	real s = (real)H * .75f * u * u, a = .15f + .55f * u;
	*x += s * sn(a); *y -= s * cs(a);
}
static void rocket(real lvl)
{
	V p = surf(-79, 24.5f);
	real t = R - LIFTOFF, u = t > 0 ? t / .32f : 0, a = .15f + .75f * u, c = cs(a), k = sn(a), l = 14 * lvl, z, x, y, px, py;
	P2 q;
	int i, j;
	if (R < 16.3f || u > 1.3f) return;
	l *= u > 0 ? 1 : vis(p);
	if (l < 1) return;
	q = proj(p); z = 25 * H / q.z;
	if (t < -.06f) { c = 1; k = 0; }
	else if (t < 0) { a = (t + .06f) * 2.5f; c = cs(a); k = sn(a); q.x += z * .5f * sn(T * 60); }   /* it shakes */
	if (t > -.06f)                                  /* clouds at the pad */
		for (j = 0; j < 4; j++) {
			real g = (t + .06f) / .3f, m = z * (3 + 9 * g), ox = q.x + ((real)j - 1.5f) * z * (3 + 12 * g), oy = q.y - m * .5f;
			if (g < 1) for (i = 0; i < 8; i++)
				line2(ox + m * sn((real)i * .7854f), oy + m * .7f * cs((real)i * .7854f), ox + m * sn((real)i * .7854f + .7854f), oy + m * .7f * cs((real)i * .7854f + .7854f), GREY, l * .7f * (1 - g));
		}
	px = q.x; py = q.y;
	if (u > 0) for (i = 1; i <= 12; i++) {          /* the trail */
		x = q.x; y = q.y; arcaway(u * i / 12, &x, &y);
		pen = 1 + (real)i * .15f; line2(px, py, x, y, GREY, l * .06f * i * (1.3f - u));
		px = x; py = y;
	}
	z *= 1 + .5f * u;
	if (t > -.04f)
		for (j = 0; j < 2; j++) {
			real n = z * (j ? 6 : 12) * (.7f + .6f * hash((int)(T * 50) + j)) * (.5f + ss(-.04f, .05f, t)), b = z * (j ? 1.2f : 2.4f);
			real ex = px - n * k + 4 * z * k, ey = py + n * c - 4 * z * c, mx = px + 4 * z * k, my = py - 4 * z * c;
			pen = 2;
			line2(mx - b * c, my - b * k, ex, ey, j ? YELLOW : ORANGE, l + 1); line2(mx + b * c, my + b * k, ex, ey, j ? YELLOW : ORANGE, l + 1);
		}
	pen = 1.5f; sketch(ROCKET, px, py, z, c, k, 0, TEXT, l); pen = 1;
}

/* ------------------------------------------------------------ links and pings */
static real gRound;                            /* 1: the link follows the curve of the Earth */
#ifdef LEAN
static real gRa, gRb;                          /* the radii of the link's two ends, from links() */
#define RADII real ra = gRa, r = len(q), rb = gRb
#else                                           /* the same here keeps the FPU copy's frames as they were */
#define RADII real ra = len(sub(a, GC)), r = len(q), rb = len(sub(b, GC))
#endif
#ifndef SOFT
static V arc(V a, V b, real t, real h)
{
	V p = mix(a, b, t);
	h *= 4 * t * (1 - t);
	if (gRound > 0) {
		V q = sub(p, GC);
		RADII;
		q = add(GC, mul(q, (ra + (rb - ra) * t + h) / r));
		return mix(p, q, gRound);
	}
	p.y += h;
	return p;
}
#endif
#ifdef SOFT
/* the links in view space (proposal 6 of docs/maths-nofpu.md): a link's ends are turned once, its points
   are a + t (b - a) there, bent by the Earth's round or lifted by the hang; no point goes through viewi() */
static int gcv[3], gev[3], gyv[3];              /* a frame: the Earth's centre, the eye's direction and up, in view space */
static V gEv;
static int lva[3], ldv[3], lr;                  /* a link: a and b - a in view space, |q| of its last point */
/* vis() of a view point, 0..1 in 16.16: the cone test only where the plane's is not 1 */
static int visv(const int *v)
{
	int q[3] = { v[0] - gcv[0], v[1] - gcv[1], v[2] - gcv[2] }, w;
	V p;
	real d, c;
	if (!vison) return 65536;
	w = dot30(q[0], q[1], q[2], gev) - gLim4;
	w = w <= 0 ? 0 : w >= gLimq ? 65536 : mul16(w, visk);
	if (w >= 65536) return w;
	p = v3(xfloat::mk(q[0], 0) / PRE_M, xfloat::mk(q[1], 0) / PRE_M, xfloat::mk(q[2], 0) / PRE_M);
	d = dot(p, gEv); c = (gEl - d) * gTan;
	return dot(p, p) - d * d > c * c * 1.0002f ? 65536 : w;
}
static int rlen(const int *q, int r)            /* |q| by Newton from r, a guess near it; 0: none */
{
	unsigned long long s = (long long)q[0] * q[0] + (long long)q[1] * q[1] + (long long)q[2] * q[2];
	int i;
	if (!s) return 0;
	if (r <= 0) {                               /* .6 of the sum of the sides: within -40..+4 % */
		unsigned u = (unsigned)(q[0] < 0 ? -q[0] : q[0]) + (unsigned)(q[1] < 0 ? -q[1] : q[1]) + (unsigned)(q[2] < 0 ? -q[2] : q[2]);
		r = (int)((u >> 1) + (u >> 3) - (u >> 5));
		if (r <= 0) r = 1;
	}
	for (i = 0; i < 6; i++) {
		int n = (int)(((unsigned)r + xf_divu((unsigned)(s >> 32), (unsigned)s, r)) >> 1), e = n - r;
		r = n;
		if (e >= -1 && e <= 1) break;
	}
	return r;
}
static int gRound16, gRai, gRbi;               /* arcv(): gRound, the radii of the ends in 1/16 m */
static void arcv(int t, int h, int *o)         /* arc() in view space: t in 16.16, h in 1/16 m */
{
	int k;
	h = mul16(h, mul16(t << 2, 65536 - t));
	for (k = 0; k < 3; k++) o[k] = lva[k] + mul16(ldv[k], t);
	if (gRound16 > 0) {
		int q[3] = { o[0] - gcv[0], o[1] - gcv[1], o[2] - gcv[2] }, e;
		lr = rlen(q, lr);
		e = muldiv(gRai + mul16(gRbi - gRai, t) + h - lr, gRound16 << 12, lr);   /* (k / r - 1) gRound, 4.28 */
		for (k = 0; k < 3; k++) o[k] += mulhi(q[k], e) << 4;
	} else for (k = 0; k < 3; k++) o[k] += mulhi(h, gyv[k]) << 2;
}
static void links(void)
{
	int i, j, y30[3] = { 0, 1 << 30, 0 };
	Vi gc = { 0, -RE16, 0 };
	viewi(gc, gcv); viewd30(gEi, gev); viewd30(y30, gyv); gEv = toview(gE);
	for (i = 0; i < NL; i++) {
		int na = L[i].a, nb = L[i].b, ca = circle(na), cb = circle(nb), c = ca > cb ? ca : cb, n = c == 3 ? 14 : 8;
		real cut = c == 3 ? 99 : 12.12f + .6f * hash(i + 30), g, l = 10, f;
		int ha = N[na].hue, hb = N[nb].hue, bad = c < 3 && R > 12 && R < cut, hi, g16, l8, f0, f1, h, k, m[3];
		const int *a = ntipv[na], *b = ntipv[nb];
		P2i p, q;

		if (R < L[i].on || (R > cut + .06f && R < L[i].re)) continue;
		f = lfade[na] < lfade[nb] ? lfade[na] : lfade[nb];
		if (c && c < 3) f *= 1 - gHeart;
		if (c == 3) f *= 1 - .4f * gHeart;
		if (f <= .05f) continue;
		g = ss(0, c ? .1f : .06f, R - (R >= L[i].re ? L[i].re : L[i].on));
		if (R > cut && R < L[i].re) g = 1 - (R - cut) / .06f;   /* it snaps back */
		for (k = 0; k < 3; k++) { lva[k] = a[k]; ldv[k] = b[k] - a[k]; m[k] = a[k] + (ldv[k] >> 1); }
		h = rlen(ldv, 0);
		if (rlen(m, 0) - h / 2 > fogf16) continue;
		gRound16 = c ? fixs(1 - gHeart, 16) : 0;
		if (gRound16 > 0) {
			int qa[3] = { a[0] - gcv[0], a[1] - gcv[1], a[2] - gcv[2] }, qb[3] = { b[0] - gcv[0], b[1] - gcv[1], b[2] - gcv[2] };
			gRai = rlen(qa, RE16); gRbi = rlen(qb, RE16);
		}
		/* the whole arc off screen: within h (the chord) of its middle, as the Earth bends a world link
		   by up to .2 h and it hangs .16 h; the packets on it */
		if (!seenv(m, h, 8)) continue;
		hi = mul16(h, c == 3 ? 10486 : 14418);          /* .16, .22 */
		g16 = fixs(g, 16);
		if (!bad && (n == 8 || n == 14)) {      /* level of detail (proposal 3b): n segments miss the arc by s / n^2, s its sagitta on screen */
			int z = lva[2] < b[2] ? lva[2] : b[2], sag = hi, s16;
			if (m[2] < z) z = m[2];
			if (gRound16 > 0) sag += mul16(muldiv(h, h, 8 * RE16), gRound16);      /* the Earth's bend */
			z -= sag;                           /* it may bend towards the eye */
			if (z > NEARI) {
				s16 = muldiv(sag, focal16 >> 12, z);   /* pixels x 16 */
				if (n == 14) { if (s16 <= 392 || LOD) n = 7; }          /* 24.5 px: 0.5 px off */
				else n = s16 <= 32 << LOD ? 2 : s16 <= 128 << LOD ? 4 : 8;     /* 2 px, 8 px; LOWDETAIL: twice as far off */
			}
		}
		l = (l + 5 * eKick) * f; l8 = fixs(l, 8);
		pen = 1.5f + 1.2f * eKick * f; penw = c ? 0 : .03f;     /* the beat runs through the wires */
		lr = gRai;
		f0 = visv(lva); if (f0 > 0) p = projvi(lva);
		for (j = 1; j <= n; j++, p = q, f0 = f1) {
			int w[3];
			arcv(g16 * j / n, hi, w);
			if (bad) w[1] += mul16(hi, fixs(.6f * eKick * (hash(i + j + (int)(mod_ticks / 3)) - .5f), 16));   /* along the camera's up */
			f1 = visv(w); if (f1 > 0) q = projvi(w);      /* a hidden point: no line has it */
			if (f0 <= 0 || f1 <= 0) continue;
			linepi(p, q, bad && ((mod_ticks / 4 + i) & 3) ? RED : j * 2 <= n ? ha : hb, mul16(l8, f0 < f1 ? f0 : f1));
		}
		pen = 1; penw = 0;
		if (g < 1) continue;
		/* packets: one on every beat; in the confusion they pile up and run in circles */
		pen = 3;
		for (j = 0; j < (bad && !LOD ? 3 : 1); j++) {
			real t = fr(T * (125 / 60.f) * (bad ? 1.5f : .5f) + hash(i + 60) + (real)j * .3f), d = .05f;
			int x[3], y[3], t16;
			if (i & 1) { t = 1 - t; d = -d; }
			t16 = fixs(t, 16); lr = gRai + mul16(gRbi - gRai, t16);
			arcv(t16, hi, x); arcv(fixs(cl(t + d), 16), hi, y);
			f1 = visv(x);
			if (f1 > 0) linepi(projvi(x), projvi(y), bad ? RED : TEXT, mul16(fixs(15 * f, 8), f1));
		}
		pen = 1;
	}
}
#else
static void links(void)
{
	int i, j;
	for (i = 0; i < NL; i++) {
		int na = L[i].a, nb = L[i].b, ca = circle(na), cb = circle(nb), c = ca > cb ? ca : cb, n = c == 3 ? (LOD ? 8 : 14) : LOD ? 5 : 8;
		real cut = c == 3 ? 99 : 12.12f + .6f * hash(i + 30), g, h, l = 10, zz, f, f0, f1;
		int ha = N[na].hue, hb = N[nb].hue, bad = c < 3 && R > 12 && R < cut;
		V a = ntip[na], b = ntip[nb];
		P2 p, q;

		if (R < L[i].on || (R > cut + .06f && R < L[i].re)) continue;
		f = lfade[na] < lfade[nb] ? lfade[na] : lfade[nb];
		if (c && c < 3) f *= 1 - gHeart;
		if (c == 3) f *= 1 - .4f * gHeart;
		if (f <= .05f) continue;
		g = ss(0, c ? .1f : .06f, R - (R >= L[i].re ? L[i].re : L[i].on));
		if (R > cut && R < L[i].re) g = 1 - (R - cut) / .06f;   /* it snaps back */
		h = len(sub(b, a)); zz = len(sub(mix(a, b, .5f), camE));
		if (zz - h * .5f > fogfar) continue;
		gRound = c ? 1 - gHeart : 0;
#ifdef LEAN
		if (gRound > 0) { gRa = len(sub(a, GC)); gRb = len(sub(b, GC)); }
#endif
		h *= c == 3 ? .16f : .22f;
		l = (l + 5 * eKick) * f;
		pen = 1.5f + 1.2f * eKick * f; penw = c ? 0 : .03f;     /* the beat runs through the wires */
		p = proj(a); f0 = vis(a);
		for (j = 1; j <= n; j++, p = q, f0 = f1) {
			real t = j * g / n;
			V w = arc(a, b, t, h);
			if (bad) w = add(w, mul(camU, .6f * eKick * (hash(i + j + (int)(mod_ticks / 3)) - .5f) * h));
			f1 = vis(w); q = proj(w);
			if (f0 <= 0 || f1 <= 0) continue;
			linep(p, q, bad && ((mod_ticks / 4 + i) & 3) ? RED : j * 2 <= n ? ha : hb, l * (f0 < f1 ? f0 : f1));
		}
		pen = 1; penw = 0;
		if (g < 1) continue;
		/* packets: one on every beat; in the confusion they pile up and run in circles */
		pen = 3;
		for (j = 0; j < (bad ? 3 : 1); j++) {
			real t = fr(T * (125 / 60.f) * (bad ? 1.5f : .5f) + hash(i + 60) + (real)j * .3f), d = .05f;
			V x, y;
			if (i & 1) { t = 1 - t; d = -d; }
			x = arc(a, b, t, h); y = arc(a, b, cl(t + d), h);
			f1 = vis(x);
			if (f1 > 0) linep(proj(x), proj(y), bad ? RED : TEXT, 15 * f * f1);
		}
		pen = 1;
	}
}

#endif

#ifdef SOFT
static int rngi[29][2], wavi[41][2];           /* rng[], wav[] in 2.30 */
static void ring(V c, real r, real tilt, int hue, real lvl)
{
	P2i a = { 0, 0, 0, 0 }, b;
	int j, r16 = km16(r), t16 = mul16(r16, fixs(tilt, 16)), l8 = fixs(lvl, 8);
	lo_set(c);
	for (j = 0; j <= 28; j += 1 + LOD, a = b) {
		b = lo(mulhi(r16, rngi[j][0]) << 2, (mulhi(t16, (rngi[j][1] >> 1) + (1 << 29)) << 2) + 320, mulhi(r16, rngi[j][1]) << 2);
		if (j) linepi(a, b, hue, l8);
	}
}
static void wave(int i, real r, int hue, real lvl)    /* a ring over the curve of the Earth, r km out */
{
	V u = unit(sub(home[i], GC)), x = unit(cross(v3(0, 0, 1), u)), y = cross(u, x);
	real d = r * (57.29578f / RE);
	int ui[3] = { fixs(u.x, 30), fixs(u.y, 30), fixs(u.z, 30) }, xi[3] = { fixs(x.x, 30), fixs(x.y, 30), fixs(x.z, 30) }, yi[3] = { fixs(y.x, 30), fixs(y.y, 30), fixs(y.z, 30) };
	int s = km16(RE * sind(d)), c = km16(RE * sind(d + 90)), f = 0, g, j, k, l8 = fixs(lvl, 8);
	P2i a = { 0, 0, 0, 0 }, b;
	for (j = 0; j <= 40; j += 1 + LOD, a = b, f = g) {
		int sx = mulhi(s, wavi[j][0]) << 2, sy = mulhi(s, wavi[j][1]) << 2, p[3];
		for (k = 0; k < 3; k++) p[k] = (mulhi(c, ui[k]) + mulhi(sx, xi[k]) + mulhi(sy, yi[k])) << 2;
		p[1] -= RE16;
		g = vissi(p); b = proji(vi(p));
		if (j && f > 0 && g > 0) linepi(a, b, hue, mul16(l8, f < g ? f : g));
	}
}
#else
static void ring(V c, real r, real tilt, int hue, real lvl)
{
	P2 a = { 0, 0, 0 }, b;
	int j;
	for (j = 0; j <= 28; j++, a = b) {
		b = proj(add(c, v3(r * rng[j][0], tilt * r * (rng[j][1] + 1) * .5f + .02f, r * rng[j][1])));
		if (j) linep(a, b, hue, lvl);
	}
}
static void wave(int i, real r, int hue, real lvl)    /* a ring over the curve of the Earth, r km out */
{
	V u = unit(sub(home[i], GC)), x = unit(cross(v3(0, 0, 1), u)), y = cross(u, x), p;
	real d = r * (57.29578f / RE), s = RE * sind(d), c = RE * sind(d + 90), f = 0, g;
	P2 a = { 0, 0, 0 }, b;
	int j;
	for (j = 0; j <= 40; j++, a = b, f = g) {
		p = add(GC, add(mul(u, c), add(mul(x, s * wav[j][0]), mul(y, s * wav[j][1]))));
		g = viss(p); b = proj(p);
		if (j && f > 0 && g > 0) linep(a, b, hue, lvl * (f < g ? f : g));
	}
}
#endif
static void pings(void)
{
	/* who, when, how far the wave goes */
	static const struct { u8 n; real p, r; } E[] = {
		{ 0, .25f, 7 }, { 0, .75f, 7 }, { 0, 1.125f, 7 }, { 0, 1.625f, 7 }, { 0, 2.5f, 14 }, { 1, 2.75f, 14 },
		{ 5, 14.5f, 60 }, { 0, 14.812f, 14 }, { 5, 14.88f, 60 }, { 0, 15.875f, 40 }, { 0, 24.56f, 30 }, { 0, 24.81f, 30 },
	};
	/* the big ones: when, kilometres, for how long */
	static const real F[][3] = { { 8, 260, .5f }, { 10, 2600, .6f }, { 15, 260, .4f }, { 15.375f, 2600, .5f },
		{ 16, 19900, 1.1f }, { 18.25f, 19900, .8f } };
	int i, k;
	for (i = 0; i < (int)(sizeof E / sizeof *E); i++) {
		real a = (M - E[i].p) / .32f;
		if (a < 0 || a > 1.3f) continue;
		for (k = 0; k < 3; k++) {
			real b = a - (real)k * .12f;
			pen = 2.5f * (1 - b);
			if (b > 0 && b < 1) ring(npos[E[i].n], .2f + E[i].r * b, 0, N[E[i].n].hue, 15 * (1 - b) * (1 - (real)k * .25f));
		}
	}
	for (i = 0; i < (int)(sizeof F / sizeof *F); i++)
		for (k = 0; k < 2; k++) {
			real b = (R - F[i][0]) / F[i][2] - (real)k * .07f;
			if (b <= 0 || b >= 1) continue;
			pen = 1 + 2 * (1 - b); wave(0, F[i][1] * b, AMBER, 15 * (1 - b * b) * (1 - (real)k * .4f));
		}
	/* in the growth every new friend is a shock wave */
	for (i = 1; i < NN; i++) {
		real a = nage[i] / .2f;
		if (R < 3.9f || a <= 0 || a >= 1) continue;
		pen = 1 + 2 * (1 - a);
		if (i < NW) ring(npos[i], 7 * a, .3f, N[i].hue, 13 * (1 - a));
		else wave(i, .15f * a * len(sub(npos[i], camE)), N[i].hue, 14 * (1 - a) * nfade[i]);
	}
	pen = 1;
}

/* ----------------------------------------------------------------- the words */
static void centre(const char *s, real y, real size, int hue, real l, int n)
{
	if (l > 0) text((W - textw(s, size)) * .5f, y, size, s, n, hue, l * 15);
}
/* a traced logo: it draws itself, then swings a little in depth */
static void logo(int n, real t, int hue, real l)
{
	const short *p = logos[n].p;
	real r = (real)W * .30f, k = (real)H * .115f * 1000 / logos[n].h, a = .35f * sn(T * 2.2f), c, s, x0 = 0, y0 = 0;
	int m, i;

	if (k < r) r = k;
	r *= (1 + .05f * eKick) * .001f; c = cs(a); s = sn(a);
	while ((m = *p++)) {                            /* all strokes grow together, for half a second */
		if (m < 0) { m = -m; hue = MAGENTA; pen = 1.2f; }
		for (i = 0; i < m; i++, p += 2) {
			real z = r / (1 + p[0] * s * .0004f), x = (real)W * .5f + p[0] * c * z, y = (real)H * .19f + p[1] * z;
			if (i && i < 1 + m * t * 15) line2(x0, y0, x, y, hue, l);
			x0 = x; y0 = y;
		}
	}
}

static void words(void)
{
	/* the credits, then the shout outs: a bar each */
	static const struct { real p; const char *a, *b; u8 hue; signed char logo; } C[] = {
		{ 15.25f, "IDEA",                          "RANZBAK", AMBER,   -1 },
		{ 15.50f, "CODE AND MUSIC",                "KLOOT",   TEAL,    -1 },
		{ 15.75f, "SHOUT OUT TO deFEEST",          0,         YELLOW,  L_DEFEEST },
		{ 16.00f, "SHOUT OUT TO POO-BRAIN",        0,         PINK,    L_POOBRAIN },
		{ 16.25f, "SHOUT OUT TO WGI",              0,         BLUE,    L_WGI },
		{ 16.50f, "SHOUT OUT TO DESIRE",           0,         GREEN,   L_DESIRE },
		{ 16.75f, "SHOUT OUT TO LIMP NINJA",       0,         TEXT,    L_LIMPNINJA },
		{ 17.00f, "SHOUT OUT TO BADGE.TEAM",       0,         MAGENTA, L_BADGETEAM },
		{ 17.25f, "SHOUT OUT TO SLAY RADIO",       0,         VIOLET,  L_SLAY },
		{ 17.50f, "SHOUT OUT TO MESHCORE NEDERLAND COMMUNITY", 0, TEAL, L_MESHCORENL },
	};
	real h = H;
	int i;

	{                                       /* the title drifts out of the sea */
		static const char t[] = "MESH";
		real l = win(.06f, .62f, .16f, P), z = h * .17f;
		for (i = 0; i < 4 && l > 0; i++) {
			char c[2] = { t[i], 0 };
			real x = (real)W * .5f + ((real)i - 1.9f) * z * (1.15f + P * .35f), y = h * .33f + 5 * sn(T * 1.4f + i);
			pen = 3.5f; text(x, y, z, c, 1, TEXT, 13 * l); pen = 1; text(x + 2, y + 2, z, c, 1, GREY, 6 * l);
		}
	}
	for (i = 0; i < (int)(sizeof C / sizeof *C); i++) {
		real t = P - C[i].p, l = win(0, .25f, .02f, t);
		if (l <= 0) continue;
		if (C[i].logo < 0) {
			centre(C[i].a, h * .17f, h * .030f, GREY, l * .8f, 99);
			pen = 2.5f + eKick; centre(C[i].b, h * .27f, h * .070f, C[i].hue, l, ftoi(t * 220)); pen = 1;
		} else {
			centre(C[i].a, h * .055f, h * .028f, GREY, l * .8f, 99);
			pen = 1.5f + eKick; logo(C[i].logo, t, C[i].hue, l * 15); pen = 1;
		}
	}
	pen = 2.5f; centre("YOU ARE NOT ALONE!", h * .86f, h * .055f, YELLOW, win(15.03f, 15.5f, .04f, M), ftoi((M - 15.03f) * 130));
	pen = 3 + eKick; centre("HELLO WORLD!", h * .95f, h * .075f, TEXT, win(18.25f, 18.97f, .05f, R), ftoi((R - 18.25f) * 90)); pen = 2;
	centre("NO NODE IS AN ISLAND", h * .24f, h * .055f, AMBER, win(17.76f, 17.99f, .05f, P), 99); pen = 1;
}

/* --------------------------------------------------------------- the palette */
static void palette(void)
{
	real fade = ss(-.02f, .10f, P) * (1 - ss(17.92f, 17.995f, P));
	int h, l, c;
#ifdef SOFT          /* one real per hue and channel, the 16 levels in 16.16 integers: a level may differ by one */
	static int ramp[16];
	int f16 = fixs(fade, 16);
	if (!ramp[15]) for (l = 0; l < 16; l++) ramp[l] = fixs(.4f * ((real)l / 14.f) + .6f * sqrtr((real)l / 14.f), 16);
#endif

	for (h = 0; h < 16; h++) {
		real g = 1, w, grey = (real)(huergb[h][0] * 2 + huergb[h][1] * 3 + huergb[h][2]) / 6.f, s = h == RED || h == TEAR ? 1 : sat;
		if (h == AMBER || h == YELLOW) { real b = ss(14.63f, 14.75f, M) * (P < 12); if (b > s) s = b; }        /* these two first */
		if (h == CITY || h == LAND) g = .72f + .55f * eKick;
		else if (h == SEA) g = .8f + .3f * eSnare;
		else if (h != TEXT) g = .85f + .3f * eKick;
		if (h != AMBER && h != TEXT && h != TEAR) g *= 1 - .6f * sad;   /* the world goes dark */
#ifdef SOFT
		(void)w;
		for (c = 0; c < 3; c++) {
			int b = fixs((grey + (huergb[h][c] - grey) * s) * g * fade, 16);
			for (l = 0; l < 16; l++) {
				int v = mul16(b, ramp[l]) + (l > 12 && h != RED ? (l - 12) * 18 * f16 : 0);
				pal[(h * 16 + l) * 3 + c] = v > 255 << 16 ? 255 : (v + 32768) >> 16;
			}
		}
#else
		for (l = 0; l < 16; l++) for (c = 0; c < 3; c++) {
			real ramp = .4f * ((real)l / 14.f) + .6f * sqrtr((real)l / 14.f);      /* half covered looks half lit */
			real v = (grey + (huergb[h][c] - grey) * s) * ramp * g;
			w = l > 12 && h != RED ? (l - 12) * 18 : 0;      /* the brightest lines burn white */
			v = (v + w) * fade;
			pal[(h * 16 + l) * 3 + c] = v > 255 ? 255 : ftoi(v);
		}
#endif
	}
}

void scene_init(void)
{
	V u;
	int i, j, k;

#ifdef SOFT
	for (i = 0; i <= 1025; i++) sinq[i] = fixs(sindt((real)i * (90 / 1024.f)), 30);
#endif
	H0 = v3(LON(4.21f), 0, LAT(52.065f));
#ifdef SOFT
	H0i[0] = km16(H0.x); H0i[1] = km16(H0.y); H0i[2] = km16(H0.z);
#endif
	for (i = 0; i < NN; i++) home[i] = i < NW ? v3(LON(N[i].lon), 0, LAT(N[i].lat)) : surf(N[i].lon, N[i].lat);
	for (i = 0; i < NK; i++) {
		V e = kv(i, 0), a = kv(i, 1);
		real k8[8] = { K[i].p, e.x, e.y, e.z, a.x, a.y, a.z, K[i].roll };
		for (j = 0; j < 8; j++) path[i][j] = k8[j];
	}
	for (i = 0; i < NG; i++) G[i][3] = lg2(G[i][3]);
	/* a link lights up with the later of its two nodes; the country is back first, then Europe */
	for (i = 0; i < NL; i++) if (L[i].on == 0) {
		int n = L[i].a > L[i].b ? L[i].a : L[i].b;
		L[i].on = N[n].on;
		L[i].re = circle(n) == 1 ? 15.02f + (real)(n - NW) * .035f : circle(n) == 2 ? 15.4f + (real)(n - NC) * .028f : 0;
	}
#ifndef SOFT                                    /* the copy without FPU has these from the PC (pre.h) */
	mapinit(map_nl, mapnl); mapinit(map_europe, mapeu); mapinit(map_world, mapwo);
#endif
	frame(5, 38, &HZ, &HX, &HY);
	HC = add(GC, mul(HZ, RE + 7000)); HX = mul(HX, 300); HY = mul(HY, 300); HZ = mul(HZ, 300);
#ifdef SOFT
	(void)u; (void)j; (void)k;
	for (i = 0; i < ND; i++) {
		real dl = (real)map_dots[i][0] * .01f + 8;
		if (dl > 0) dl -= 360;
		don[i] = 16.45f + dl * (-1.95f / 360) + hash(i) * .25f;
	}
#else
	for (i = 0; i < NSTAR; i++) {
		real an = hash(i) * 360, h = hash(i + 200) * 2 - 1, q = sqrtr(1 - h * h);
		star[i] = v3(q * sind(an + 90), h, q * sind(an));
	}
#endif
	for (i = 0; i <= 64; i++) { rim[i][0] = sind((real)i * 5.625f + 90); rim[i][1] = sind((real)i * 5.625f); }
	for (i = 0; i <= 40; i++) { wav[i][0] = sind((real)(i * 9 + 90)); wav[i][1] = sind((real)(i * 9)); }
	for (i = 0; i <= 28; i++) { rng[i][0] = cs((real)i * .2244f); rng[i][1] = sn((real)i * .2244f); }
#ifdef SOFT
	for (i = 0; i <= 40; i++) { wavi[i][0] = fixs(wav[i][0], 30); wavi[i][1] = fixs(wav[i][1], 30); }
	for (i = 0; i <= 28; i++) { rngi[i][0] = fixs(rng[i][0], 30); rngi[i][1] = fixs(rng[i][1], 30); }
#endif
#ifndef SOFT
	for (i = 0; i < ND; i++) dotp[i] = surf((real)map_dots[i][0] * .01f, (real)map_dots[i][1] * .01f);
	for (i = 0; i < ND; i++) for (k = 0; k < 2; k++) {
		real best = 1e9f;
		for (j = 0; j < ND; j++) {
			u = sub(dotp[i], dotp[j]);
			if (j != i && !(k && j == dotn[i][0]) && dot(u, u) < best) { best = dot(u, u); dotn[i][k] = j; }
		}
	}
#endif
}

void scene_draw(long ticks)
{
	real nearsea, high, conf, map, land, beach;
	int i;

	PART_START;
	M = (real)ticks * (1.f / PATTERN_TICKS); T = (real)ticks * .02f;
	R = M < 13.5f ? M : M < 15.5f ? 13.5f : M - 2;
	sad = ss(13.45f, 13.8f, M) * (1 - ss(14.625f, 14.67f, M)); glad = win(15.17f, 15.75f, .06f, M);
	calm = ss(13.45f, 13.8f, M) * (1 - ss(15.95f, 16, M));
	alone = ss(13.05f, 13.25f, M) * (1 - ss(14.62f, 14.7f, M));    /* no friend in sight until the ping gets through */
	P = R < 5 ? R : R < 8 ? 5 + (R - 5) * (4 / 3.f) : R < 12 ? 8.99f : R < 16 ? R - 3 : R < 19 ? 13 : R - 5;
	eKick = env(I_KICK, 16); { real k = env(I_KSOFT, 20); if (k > eKick) eKick = k; }
	eSnare = env(I_SNARE, 14); eAnvil = env(I_ANVIL, 22);

	conf = win(9.0f, 10.3f, .35f, P);
	wob = conf * (.35f + eKick);
	sat = 1 - .92f * ss(9.15f, 9.9f, P) * (1 - ss(10.62f, 11.9f, P));
	shearing = conf > .2f;
	for (i = 0; i < 32; i++)
		shear[i] = conf > .2f && hash(i + (int)(ticks / 5) * 3) > .72f ? (hash(i + (int)(ticks / 5)) - .5f) * W * .10f * conf : 0;
	gBeach = R > 19.5f;
	gHeart = ss(19, 19.5f, R) * (1 - ss(20.02f, 20.16f, R));

#ifdef SOFT
	gTicks = ticks;
	flypre(ticks);
#else
	fly();
#endif
	place();
	nearsea = len(sub(camE, H0));
	high = ss(3, 9, alt);
	land = 1 - ss(20.3f, 20.55f, R); map = ss(3.0f, 4.5f, P) * land;
	beach = 1 - ss(9, 20, nearsea);
	pen = 1; penw = 0;
#ifdef SOFT
	dl_n[dl_cur] = 0;
	layer = LY_MAP;                         /* the ground, the sea, the sky and space */
#endif

	PART(3);
	sky((1 - high) * (P < 3.6f || (P > 9.9f && P < 11) || P > 15 ? 1 : .35f));
	PART(0);
	space(ss(1500, 5000, alt));
	PART(1);
	lights(ss(5000, 8000, alt) * (R > 16.3f));
	PART(2);
#ifdef SOFT
	layer = LY_MAP;
#endif
	seaside(beach * ss(0, .2f, P));
	lighthouse(beach);
	PART(4);
	if (map > 0) {
		real l = map * (1 - ss(60, 130, alt));
#ifdef SOFT
		penw = .045f; outliner(3, 0, GREY, 11 * l);
		penw = .03f; outliner(4, 0, SEA, 11 * l); penw = 0;
#else
		penw = .045f; poly(coast, sizeof coast / sizeof *coast, GREY, 11 * l);
		penw = .03f; poly(river, sizeof river / sizeof *river, SEA, 11 * l); penw = 0;
#endif
	}
#ifdef SOFT                                     /* the windows from the table's lon, lat: as tools/precalc.c has them */
	pen = 1.8f; outliner(0, 1, GREY, 12 * ss(60, 130, alt) * (1 - ss(1400, 2600, alt)));
	pen = 1.5f; outliner(1, 1, GREY, 11 * ss(350, 800, alt) * (1 - ss(5000, 8000, alt)));
	outliner(2, 1, GREY, 12 * ss(4000, 7000, alt)); pen = 1;
	graticulei(0, pre_fdiv(gLonI + 50, 100) - 9, 19, pre_fdiv(gLatI + 50, 100) - 6, 13, 5 * ss(40, 90, alt) * (1 - ss(700, 1300, alt)));
	graticulei(1, pre_fdiv(gLonI + 250, 500) * 5 - 60, 25, pre_fdiv(gLatI + 250, 500) * 5 - 30, 13, 5 * ss(700, 1300, alt) * (1 - ss(4000, 7000, alt)));
	graticulei(2, 0, 25, -90, 13, 4 * ss(4000, 7000, alt));
#else
	pen = 1.8f; outline(map_nl, mapnl, GREY, 12 * ss(60, 130, alt) * (1 - ss(1400, 2600, alt)));
	pen = 1.5f; outline(map_europe, mapeu, GREY, 11 * ss(350, 800, alt) * (1 - ss(5000, 8000, alt)));
	outline(map_world, mapwo, GREY, 12 * ss(4000, 7000, alt)); pen = 1;
	graticule(1, ftoi(gLon) - 9, 19, ftoi(gLat) - 6, 13, 5 * ss(40, 90, alt) * (1 - ss(700, 1300, alt)));
	graticule(5, ftoi(gLon * .2f) * 5 - 60, 25, ftoi(gLat * .2f) * 5 - 30, 13, 5 * ss(700, 1300, alt) * (1 - ss(4000, 7000, alt)));
	graticule(15, 0, 25, -90, 13, 4 * ss(4000, 7000, alt));
#endif
	PART(5);
	polder((P > 2.6f ? 1 : 0) * (1 - ss(14, 30, alt)) * land);
	PART(6);
	penw = .012f;                           /* houses nearby have bold lines */
	if (P > 2.7f && alt < 16 && land > 0 && !(P > 9 && P < 11)) {
		/* Leidschendam's three, Kinderdijk, and a few on the way north */
		static const real M[][2] = { { 8.5f, 2 }, { 9.4f, 1.25f }, { 10.3f, .5f }, { 20.5f, -20 }, { 21.6f, -18.6f },
			{ 24, -2 }, { 30.5f, 29 }, { 32, 30 }, { 45, 13.5f }, { 46.6f, 12.5f }, { 30, 16 } };
		for (i = 0; i < (int)(sizeof M / sizeof *M); i++)
			mill(v3(M[i][0], 0, M[i][1]), 1.3f, (real)i * .5f, 10 * land);
	}
	if (alt < 90 && map > 0)
		for (i = 2; i < NN; i++) {
			real g = ss(-.02f, .12f, nage[i]) * (1 - .75f * conf);
			if (i == 5) rotterdam(ss(5.2f, 5.6f, P), 10 * land);
			else city(i, g, 8 * land);
		}
	penw = 0;
	PART(7);
	if (conf > 0 && env(I_STAT, 40) > .02f)         /* static on the air */
		for (i = 0; i < 18; i++) {
			real x = hash(i + ticks * 5) * W, y = hash(i * 3 + ticks * 7) * H;
			line2(x, y, x + hash(i + 77) * W * .14f, y, GREY, 12 * conf);
		}
#ifdef SOFT
	layer = LY_NODE;                        /* the figures, the nodes, the words */
#endif
	landmarks(); zoo(ss(5500, 8500, alt) * (1 - gHeart)); rocket(ss(5500, 8500, alt));
	eruption(ss(5500, 8500, alt) * (1 - gHeart));
	bigheart(ss(19.3f, 19.6f, R) * (1 - ss(20.0f, 20.08f, R)));
	PART(8);
#ifdef SOFT
	layer = LY_LINK;
#endif
	links();
	PART(9);
	pings();
	PART(10);
#ifdef SOFT
	layer = LY_NODE;
#endif
	for (i = 0; i < NN; i++) {
		real v;
		if (i && P < 2.6f) break;
		if (nfade[i] <= 0 && !(lfade[i] > 0 && nage[i] > 0)) continue;     /* nothing to draw */
		v = vis(npos[i]) * (i ? 1 - alone : 1);
		if (gHeart > .3f && (!i || circle(i) == 3)) v = 1;
#ifdef SOFT
		if (!seeni(tovi(npos[i]), km16(nsz[i] * 5), 64 + H / 8)) { PART(11); label(i, nfade[i] * v); PART(16); continue; }  /* the tip within 4.2 sizes, the "?" and the hearts within 64 + H / 8 px; the label has its own place */
#endif
		if (lfade[i] > nfade[i] && nage[i] > 0) {       /* from afar: a light */
			P2 q = proj(npos[i]);
			real z = (real)H / 480.f * (1.2f + eKick);
			if (q.z > .1f) { pen = 2; line2(q.x - z, q.y, q.x + z, q.y, N[i].hue, 14 * lfade[i] * (1 - nfade[i]) * v); pen = 1; }
		}
		node(i, nfade[i] * v);
		PART(11);
		label(i, nfade[i] * v);
		PART(16);
	}
	PART(11);
	say(0, "HELLO?", .27f, .48f);
	say(0, "ANYONE OUT THERE?", 1.13f, 1.45f);
	say(0, "...", 1.68f, 1.95f);
	say(0, "HELLO?", 2.5f, 2.7f);
	say(1, "HI! I HEAR YOU!", 3.3f, 3.62f);
	say(0, "ALONE AGAIN?", 13.28f, 13.66f);
	say(0, "...", 13.92f, 14.18f);
	say(0, "HELLO?", 14.8f, 15.0f);
	say(0, "I HEAR YOU!", 15.70f, 15.98f);
	say(0, "ANYONE ELSE?", 7.86f, 8.12f);
	say(0, "HELLO WORLD?", 18.03f, 18.42f);
	words();
	PART(12);
	palette();
	PART(13);
#ifdef SOFT
	if (!dl_keep) dl_plot(dl[dl_cur], dl_n[dl_cur]);
	PART(14);
#endif
}

#ifdef PRECALC
/* for tools/precalc.c and tools/pre_test.c: what the float scene has after scene_draw() */
void pre_state(real *o)
{
	const V *v[4] = { &camE, &camR, &camU, &camF };
	int i;
	for (i = 0; i < 4; i++) { o[i * 3] = v[i]->x; o[i * 3 + 1] = v[i]->y; o[i * 3 + 2] = v[i]->z; }
	o[12] = gLon; o[13] = gLat; o[14] = alt; o[15] = fogfar;
}
const V *pre_geo(int what, int *n)              /* 0..2 the maps, 3 the dots, 4 the stars, 5 the coast, 6 the river */
{
	static V cr[2][32];
	int i;
	switch (what) {
	case 0: *n = NL_POINTS; return mapnl;
	case 1: *n = EUROPE_POINTS; return mapeu;
	case 2: *n = WORLD_POINTS; return mapwo;
	case 3: *n = ND; return dotp;
	case 4: *n = NSTAR; return star;
	case 5: *n = sizeof coast / sizeof *coast;
		for (i = 0; i < *n; i++) cr[0][i] = v3(LON(coast[i][0]), 0, LAT(coast[i][1]));
		return cr[0];
	default: *n = sizeof river / sizeof *river;
		for (i = 0; i < *n; i++) cr[1][i] = v3(LON(river[i][0]), 0, LAT(river[i][1]));
		return cr[1];
	}
}
const u8 (*pre_dotnf(void))[2] { return dotn; }
V pre_surf(real lon, real lat) { return surf(lon, lat); }
V pre_wobble(V p) { return wobble(p); }
real pre_viss(V p) { return viss(p); }
#endif
