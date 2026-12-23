/* The integer world of the copy without FPU (SOFT only): points in 1/16 m in 32 bits, origin The Hague,
   y up, as the km world of scene.c. A point is projected with the camera of camera_pre(). */
#ifndef FIX_H
#define FIX_H
#include "dlist.h"
typedef struct { int x, y, z; } Vi;             /* world, 1/16 m */
/* x, y: screen in 16.16; z: view depth in 1/16 m. z <= NEARI: behind, and far: in front but too far off
   to the side for 16.16; both keep x, y in view space (1/16 m), for the clip */
typedef struct { int x, y, z, far; } P2i;
#define NEARI 1280                              /* NEAR, 0.08 km */

static inline int mulhi(int a, int b)           /* a * b >> 32 */
{
#ifdef __m68k__
	int hi;
	__asm__("muls.l %2,%0:%1" : "=&d"(hi), "+d"(a) : "d"(b) : "cc");
	return hi;
#else
	return (int)((long long)a * b >> 32);
#endif
}
static inline int dot30(int x, int y, int z, const int *c)    /* c in 2.30: the sum times 2^-30, over 4 */
{
	return mulhi(x, c[0]) + mulhi(y, c[1]) + mulhi(z, c[2]);
}
static inline int dotv(int x, int y, int z, const int *c)     /* c in 2.30: the sum times 2^-30, rounded */
{
#ifdef __m68k__
	int h, l = x, h2, l2 = y, l3 = z;
	__asm__("muls.l (%5),%0:%1\n\tmuls.l 4(%5),%2:%3\n\tadd.l %3,%1\n\taddx.l %2,%0\n\t"
		"muls.l 8(%5),%2:%4\n\tadd.l %4,%1\n\taddx.l %2,%0\n\tmoveq #0,%2\n\tadd.l #0x20000000,%1\n\taddx.l %2,%0\n\t"
		"lsl.l #2,%0\n\tmoveq #30,%2\n\tlsr.l %2,%1\n\tor.l %1,%0"
		: "=&d"(h), "+d"(l), "=&d"(h2), "+d"(l2), "+d"(l3) : "a"(c), "m"(*(const int (*)[3])c) : "cc");
	return h;
#else
	return (int)(((long long)x * c[0] + (long long)y * c[1] + (long long)z * c[2] + (1 << 29)) >> 30);
#endif
}
static inline int mul14(int a, int s) { return mulhi(a, s << 16) << 2; }   /* a * s >> 14, |s| <= 2^14 */
static inline int fx16(real v, int *far)        /* a screen coordinate to 16.16; far: |v| >= 8192 */
{
	if (!v.m) return 0;
	if (v.e > -17) { *far = 1; return 0; }
	v.e += 16;
	return ftoi(v);
}
static inline int km16(real v) { return fixs(v * 1000, 4); }   /* km to 1/16 m */
static inline Vi tovi(V p) { Vi o = { km16(p.x), km16(p.y), km16(p.z) }; return o; }
static inline Vi vi(const int *p) { Vi o = { p[0], p[1], p[2] }; return o; }

extern int fogf16;                              /* fogfar in 1/16 m, from frame_pre() */
extern int focal16;                             /* H * zoom in 16.16, from camera_pre() */
extern short sini[1024];                        /* sn() in 2.14, for the integer pieces */
void frame_pre(void);                           /* after the camera, fogfar and shear[] are set */
P2i  proji(Vi p);
P2i  projvi(const int *v);                     /* from view space (1/16 m) */
void viewi(Vi p, int *o);                       /* a point to view space */
void viewdi(V d, int *o);                       /* a direction in km to view space, 1/16 m */
void lo_set(V at);                              /* a local origin for lo() */
P2i  lo(int dx, int dy, int dz);                /* the origin + an offset in 1/16 m, projected */
int  seeni(Vi p, int r, int s);                 /* 0: nothing within r (1/16 m) of p, nor s pixels beside it, is on screen */
int  seenv(const int *v, int r, int s);         /* seeni() of a view point */
void unviewi(const int *v, int *o);             /* a view point (1/16 m) back to the world */
int  lo_seen(int r, int s);                     /* the same for lo()'s origin */
int  outi(const int *v);                        /* a view point's outcode: 1 left, 2 right, 4 below, 8 above, 8 px out; 0 on screen, behind or far */
void viewd30(const int *d, int *o);             /* a world direction in 2.30 to view space, 2.30 */
P2   top2(P2i p);                               /* to the xfloat P2 of proj() */
void linepi(P2i a, P2i b, int hue, int lvl8);   /* lvl8: level x 256; near cut, fog and penw as linep() */
void line2i(int x0, int y0, int x1, int y1, int hue, int l, int pen16);   /* 16.16 ends, level 1..15, pen 16.16 */
#ifdef HOST
extern int st_lvl8;                             /* fix_test: linepi()'s level after the fog */
extern real st_lvlx;                            /* and linep()'s */
#endif
#endif
