/* The demo in a browser: the 68040 copy's engine as WebAssembly (make web), called by html/index.html.
   web_audio() plays the module into a buffer, web_frame() draws one tick as RGBA. */
#include "gfx.h"
#include "player.h"
#include "scene.h"
#define EXPORT(name) __attribute__((export_name(#name))) name
#define WW 1280
#define WH 720
#define RATE 48000
#define TICK (RATE / 50)

static const unsigned char module[] = {
#embed "../music/mesh.mod"
};
static u8 pixels[WW * WH], cells[WW / 16 * WH];
static unsigned rgba[WW * WH];
static float snd[2][TICK];
static struct { const signed char *p; double pos, len; } v[4];

long lrintf(float f) { return (long)__builtin_nearbyintf(f); }     /* gfx.h's ftoi(); there is no libm */

int EXPORT(web_ticks)(void) { return DEMO_TICKS; }
int EXPORT(web_width)(void) { return WW; }
int EXPORT(web_height)(void) { return WH; }

/* back to the start */
int EXPORT(web_init)(void)
{
	__builtin_memset(v, 0, sizeof v);
	if (!fb) {                              /* once: scene_init() changes its tables in place */
		W = WW; H = WH; fb = pixels; cell = cells;
		gfx_init(); scene_init();
	}
	return mod_init(module, sizeof module);
}

/* the next tick of the music: 960 samples left, then 960 right. As audio() in host.c */
float *EXPORT(web_audio)(void)
{
	int i, s;
	mod_tick();
	for (i = 0; i < 4; i++) if (mod_ch[i].trig) {
		v[i].p = mod_ch[i].ptr; v[i].pos = 0; v[i].len = mod_ch[i].len * 2;
	}
	for (s = 0; s < TICK; s++) {
		int m[2] = { 0, 0 };
		for (i = 0; i < 4; i++) if (v[i].p && mod_ch[i].per) {
			m[(i + 1) >> 1 & 1] += v[i].p[(long)v[i].pos] * mod_ch[i].vol;
			v[i].pos += 3546895. / mod_ch[i].per / RATE;
			while (v[i].pos >= v[i].len) {
				v[i].pos -= v[i].len; v[i].p = mod_ch[i].lptr;
				v[i].len = (mod_ch[i].llen ? mod_ch[i].llen : 1) * 2;
			}
		}
		snd[0][s] = m[0] / 16384.f; snd[1][s] = m[1] / 16384.f;
	}
	return snd[0];
}

/* the picture at tick t; t only goes up until the next web_init() */
unsigned *EXPORT(web_frame)(int t)
{
	unsigned c[256];
	int i;
	while (mod_ticks < t) mod_tick();
	__builtin_memset(pixels, 0, sizeof pixels);
	scene_draw(t);
	for (i = 0; i < 256; i++) c[i] = 255u << 24 | pal[i * 3 + 2] << 16 | pal[i * 3 + 1] << 8 | pal[i * 3];
	for (i = 0; i < WW * WH; i++) rgba[i] = c[pixels[i]];
	return rgba;
}
