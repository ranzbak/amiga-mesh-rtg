/* 3D wireframe into an 8 bit chunky buffer: 16 hues x 16 levels a pixel */
typedef unsigned char u8;
typedef struct { float x, y, z; } V;
typedef struct { float x, y, z; } P2;   /* on screen; z = depth, <= NEAR: behind */

#ifdef __m68k__
static inline int ftoi(float f) { int i; __asm__("fmove.l %1,%0" : "=d"(i) : "f"(f)); return i; }
#else
static inline int ftoi(float f) { return __builtin_lrintf(f); }
#endif

extern int W, H;                        /* W: a multiple of 16 */
extern u8 *fb;                          /* W x H, black at the start of a frame */
extern u8 *cell;                        /* a flag for every 16 bytes of fb: drawn */
extern float fogfar;                    /* lines fade to black at this depth */
extern float shear[32];                 /* sideways glitch, a value for each band */
extern float pen, penw;                 /* line width: pixels at 640x480; kilometres, so it grows nearby */
extern V camR, camU, camF, camE;
#ifdef HOST
extern long st_steps, st_lines, st_verts;
#endif

void  gfx_init(void);
float sn(float a), cs(float a);
void  camera(V eye, V at, V up, float roll, float zoom);
P2    proj(V p);
void  line2(float x0, float y0, float x1, float y1, int hue, float lvl);   /* lvl 0..15 */
void  linep(P2 a, P2 b, int hue, float lvl);        /* projected points, with fog */
void  line3(V a, V b, int hue, float lvl);
float text(float x, float y, float size, const char *s, int n, int hue, float lvl); /* n: chars shown */
float textw(const char *s, float size);

static inline V v3(float x, float y, float z) { V v = { x, y, z }; return v; }
static inline V add(V a, V b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V sub(V a, V b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V mul(V a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
static inline V mix(V a, V b, float k) { return add(a, mul(sub(b, a), k)); }
static inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float len(V a) { return __builtin_sqrtf(dot(a, a)); }
static inline V unit(V a) { return mul(a, 1 / (len(a) + 1e-9f)); }
static inline V cross(V a, V b)
{
	return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
