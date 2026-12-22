/* The demo on the PC.  host MOD W H FROM TO STEP: PPM frames on stdout (with MESH_RAW set in the
   environment: the 8 bit chunky frames, hue x 16 + level, as PGM), "tick lines steps verts cells" on stderr.
   host MOD audio: what Paula would play, 48 kHz signed 16 bit stereo. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "player.h"
#include "scene.h"

static void audio(void)
{
	static struct { const signed char *p; double pos, len; } v[4];
	long n; int s, i;
	for (n = 0; n < DEMO_TICKS; n++) {
		mod_tick();
		for (i = 0; i < 4; i++) if (mod_ch[i].trig) {
			v[i].p = mod_ch[i].ptr; v[i].pos = 0; v[i].len = mod_ch[i].len * 2;
		}
		for (s = 0; s < 960; s++) {
			short o[2]; int m[2] = { 0, 0 };
			for (i = 0; i < 4; i++) if (v[i].p && mod_ch[i].per) {
				m[(i + 1) >> 1 & 1] += v[i].p[(long)v[i].pos] * mod_ch[i].vol;
				v[i].pos += 3546895. / mod_ch[i].per / 48000;
				while (v[i].pos >= v[i].len) {
					v[i].pos -= v[i].len; v[i].p = mod_ch[i].lptr;
					v[i].len = (mod_ch[i].llen ? mod_ch[i].llen : 1) * 2;
				}
			}
			o[0] = m[0] * 2; o[1] = m[1] * 2; fwrite(o, 2, 2, stdout);
		}
	}
}

int main(int argc, char **argv)
{
	static u8 mod[1 << 20], out[3 << 21];
	FILE *f = fopen(argv[1], "rb");
	long n, i, from, to, step, raw = getenv("MESH_RAW") != 0;

	if (argc < 3 || !f || !mod_init(mod, fread(mod, 1, sizeof mod, f))) return 1;
	if (!strcmp(argv[2], "audio")) { audio(); return 0; }
	if (argc < 7) return 1;
	W = atoi(argv[2]); H = atoi(argv[3]);
	from = atol(argv[4]); to = atol(argv[5]); step = atol(argv[6]);
	fb = calloc(W, H); cell = calloc(W / 16, H);
	gfx_init(); scene_init();
	for (n = 0; n < to && n < DEMO_TICKS; n++) {
		long cells = 0;
		mod_tick();
		if (n < from || (n - from) % step) continue;
		st_lines = st_steps = st_verts = 0;
		scene_draw(n);
		for (i = 0; i < W / 16 * H; i++) cells += cell[i];
		for (i = 0; i < W * H; i++) {           /* every drawn pixel must sit in a flagged cell */
			if (fb[i] && !cell[i >> 4]) { fprintf(stderr, "unflagged pixel %ld\n", i); return 2; }
			memcpy(out + i * 3, pal + fb[i] * 3, 3);
		}
		if (raw) { printf("P5 %d %d 255\n", W, H); fwrite(fb, 1, W * H, stdout); }
		else { printf("P6 %d %d 255\n", W, H); fwrite(out, 3, W * H, stdout); }
		fprintf(stderr, "%ld %ld %ld %ld %ld\n", n, st_lines, st_steps, st_verts, cells);
		memset(fb, 0, W * H); memset(cell, 0, W / 16 * H);
	}
	return 0;
}
