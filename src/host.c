/* The demo on the PC.  host MOD W H FROM TO STEP: PPM frames on stdout (with MESH_RAW set in the
   environment: the 8 bit chunky frames, hue x 16 + level, as PGM), "tick lines steps verts cells" on stderr.
   host_xf with MESH_LAYERS set: the AGA copy's picture, the draw list through the PC model of the blitter
   (src/layers.c), as PPM (or with MESH_RAW the 8 bit plane values as PGM); stderr: also the list's lines and blits.
   host MOD audio: what Paula would play, 48 kHz signed 16 bit stereo. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "player.h"
#include "scene.h"
#ifdef XF                                       /* host_xf: the copy without FPU; MESH_LAYERS: through the AGA layers */
#include "layers.h"
extern int sc_lod;                              /* MESH_LOD set: the scene's LOWDETAIL */
#endif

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
#ifdef XF
	int layers = getenv("MESH_LAYERS") != 0;
	sc_lod = getenv("MESH_LOD") != 0;
#endif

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
#ifdef XF
		if (layers) {
			static u8 pl[8][320 * 256 / 8], lp[768];
			u8 *pp[8];
			int p, bpr = W / 8;
			dl_keep = 1;
			scene_draw(n);
			for (p = 0; p < 8; p++) { pp[p] = pl[p]; memset(pl[p], 0, sizeof pl[p]); }
			for (i = 0; i < dl_n[dl_cur]; i++) {       /* every line and the one beside it inside the planes */
				const DLine *l = &dl[dl_cur][i];
				int e = l->w > 1;
				if (l->x0 < 0 || l->y0 < 0 || l->x1 < 0 || l->y1 < 0 || l->x0 + e >= W || l->x1 + e >= W || l->y0 + e >= H || l->y1 + e >= H) {
					fprintf(stderr, "line outside the screen: %d,%d %d,%d w %d\n", l->x0, l->y0, l->x1, l->y1, l->w); return 2;
				}
			}
			layer_palette(pal, dl[dl_cur], dl_n[dl_cur], lp);      /* first: it gives the node lines their planes */
			layer_draw(dl[dl_cur], dl_n[dl_cur], pp, bpr);
			for (i = 0; i < W * H; i++) {
				int v = 0;
				for (p = 0; p < 8; p++) v |= (pl[p][i >> 3] >> (7 - (i & 7)) & 1) << p;
				fb[i] = v; memcpy(out + i * 3, lp + v * 3, 3);
			}
			if (raw) { printf("P5 %d %d 255\n", W, H); fwrite(fb, 1, W * H, stdout); }
			else { printf("P6 %d %d 255\n", W, H); fwrite(out, 3, W * H, stdout); }
			{
				long bl = 0, px = 0;            /* the blits: one a plane, two for a wide line; their pixels */
				for (i = 0; i < dl_n[dl_cur]; i++) {
					const DLine *l = &dl[dl_cur][i];
					int k = __builtin_popcount(layer_value(l)) * (l->w > 1 ? 2 : 1), dx = abs(l->x1 - l->x0), dy = abs(l->y1 - l->y0);
					bl += k; px += (long)k * ((dx > dy ? dx : dy) + 1);
				}
				fprintf(stderr, "%ld %ld %ld %ld %d %ld %ld\n", n, st_lines, st_steps, st_verts, dl_n[dl_cur], bl, px);
			}
			memset(fb, 0, W * H);
			continue;
		}
#endif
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
