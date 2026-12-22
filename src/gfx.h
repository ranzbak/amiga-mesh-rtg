/* 3D wireframe into an 8 bit chunky buffer: 16 hues x 16 levels a pixel */
typedef unsigned char u8;

/* Mesh holds the scene twice: for the 68040 FPU, and built as C++ with -DSOFT for a CPU without one,
 * where real is an xfloat. amiga.c picks a copy. ENTRY keeps the calls there out of line, so no FPU code
 * runs before it has looked. On the PC (HOST) a soft build keeps the plain names. */
#if defined(SOFT) && !defined(HOST)
#define gfx_init soft_gfx_init
#define scene_init soft_scene_init
#define scene_draw soft_scene_draw
#endif
#if defined(SOFT) && defined(__cplusplus)
#define ENTRY extern "C" __attribute__((noinline, externally_visible))
#include "xfloat.h"
typedef xfloat real;
#else
#define ENTRY __attribute__((noinline))
typedef float real;
#define sqrtr __builtin_sqrtf
#define fabsr __builtin_fabsf
#if defined(__m68k__) && defined(__HAVE_68881__)
static inline int ftoi(float f) { int i; __asm__("fmove.l %1,%0" : "=d"(i) : "f"(f)); return i; }
#else
static inline int ftoi(float f) { return __builtin_lrintf(f); }
#endif
#endif
#ifndef SHARED                          /* used by the copy without FPU too: the LTO must keep it global */
#define SHARED __attribute__((externally_visible))
#endif
typedef struct { real x, y, z; } V;
typedef struct { real x, y, z; } P2;       /* on screen; z = depth, <= NEAR: behind */

extern SHARED int W, H;                       /* W: a multiple of 16 */
extern SHARED u8 *fb;                        /* W x H, black at the start of a frame */
extern SHARED u8 *cell;                      /* a flag for every 16 bytes of fb: drawn */
extern real fogfar;                    /* lines fade to black at this depth */
extern real shear[32];                 /* sideways glitch, a value for each band */
extern real pen, penw;                 /* line width: pixels at 640x480; kilometres, so it grows nearby */
extern V camR, camU, camF, camE;
#ifdef HOST
extern long st_steps, st_lines, st_verts;
#endif

ENTRY void gfx_init(void);
real sn(real a), cs(real a);
void  camera(V eye, V at, V up, real roll, real zoom);
P2    proj(V p);
void  line2(real x0, real y0, real x1, real y1, int hue, real lvl);   /* lvl 0..15 */
void  linep(P2 a, P2 b, int hue, real lvl);        /* projected points, with fog */
void  line3(V a, V b, int hue, real lvl);
real text(real x, real y, real size, const char *s, int n, int hue, real lvl); /* n: chars shown */
real textw(const char *s, real size);

static inline V v3(real x, real y, real z) { V v = { x, y, z }; return v; }
static inline V add(V a, V b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V sub(V a, V b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V mul(V a, real k) { return v3(a.x * k, a.y * k, a.z * k); }
static inline V mix(V a, V b, real k) { return add(a, mul(sub(b, a), k)); }
static inline real dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline real len(V a) { return sqrtr(dot(a, a)); }
static inline V unit(V a) { return mul(a, 1 / (len(a) + 1e-9f)); }
static inline V cross(V a, V b)
{
	return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
