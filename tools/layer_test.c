/* layer_test: the blitter line set-up (blit_setup) through the PC model (model_line) against a plain
   Bresenham with the blitter's rule (first pixel drawn, error 4 dmin - 2 dmax, a minor step at error
   >= 0), every octant, lengths 0 to 300, the edges of 320 x 200 and 320 x 256; the plane values and the
   palette of the layers against the plan's tables. Exit 1 on a difference. */
#include <stdio.h>
#include <string.h>
#include "../src/layers.h"

#define BPR 40
static unsigned char a[BPR * 256], b[BPR * 256];
static int bad;

static void ref(int x0, int y0, int x1, int y1)
{
	int dx = x1 - x0, dy = y1 - y0, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, xm = ax >= ay;
	int dmax = xm ? ax : ay, dmin = xm ? ay : ax, e = 4 * dmin - 2 * dmax, sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1, i, x = x0, y = y0;
	for (i = 0; i <= dmax; i++) {
		b[y * BPR + (x >> 3)] |= 0x80 >> (x & 7);
		if (i == dmax && (x != x1 || y != y1)) { printf("reference misses the end %d,%d %d,%d\n", x0, y0, x1, y1); bad = 1; }
		if (e >= 0) { if (xm) y += sy; else x += sx; e += 4 * (dmin - dmax); } else e += 4 * dmin;
		if (xm) x += sx; else y += sy;
	}
}
static void line(int x0, int y0, int x1, int y1)
{
	BlitLine l;
	memset(a, 0, sizeof a); memset(b, 0, sizeof b);
	if (!blit_setup(x0, y0, x1, y1, BPR, &l)) { printf("no set-up for %d,%d %d,%d\n", x0, y0, x1, y1); bad = 1; return; }
	model_line(&l, a, BPR);
	ref(x0, y0, x1, y1);
	if (memcmp(a, b, sizeof a)) { printf("pixels differ: %d,%d %d,%d\n", x0, y0, x1, y1); bad = 1; }
}

int main(void)
{
	static const int len[] = { 0, 1, 2, 3, 7, 16, 31, 100, 300 };
	int i, j, n = 0;
	for (i = 0; i < 9; i++) for (j = 0; j < 64; j++) {          /* from the middle, every direction */
		static const int d[16][2] = { { 16, 0 }, { 16, 3 }, { 16, 8 }, { 16, 13 }, { 16, 16 }, { 13, 16 }, { 8, 16 }, { 3, 16 },
			{ 0, 16 }, { -3, 16 }, { -8, 16 }, { -13, 16 }, { -16, 16 }, { -16, 13 }, { -16, 8 }, { -16, 3 } };
		int k = j & 15, s = j >> 4 & 1 ? -1 : 1, x1 = 160 + d[k][0] * s * len[i] / 16, y1 = 128 + d[k][1] * s * len[i] / 16;
		if (j >> 5) { x1 = 160 + d[k][1] * s * len[i] / 16; y1 = 128 - d[k][0] * s * len[i] / 16; }
		x1 = x1 < 0 ? 0 : x1 > 319 ? 319 : x1; y1 = y1 < 0 ? 0 : y1 > 255 ? 255 : y1;
		line(160, 128, x1, y1); line(x1, y1, 160, 128); n += 2;
	}
	for (i = 0; i < 320; i += 7) {                              /* the edges */
		line(i, 0, 319 - i, 199); line(i, 0, 319 - i, 255); line(0, i * 199 / 319, 319, 199 - i * 199 / 319);
		line(i, 0, i, 255); line(0, i % 256, 319, i % 256); line(319, 255, i, 0); line(i, 199, 319 - i, 0); n += 7;
	}
	line(0, 0, 0, 0); line(319, 255, 319, 255); line(319, 0, 0, 255); line(0, 255, 319, 0); n += 4;
	printf("%d lines: blitter model %s\n", n, bad ? "DIFFERS" : "ok");
	{	/* plane values: map 3 steps from level 2, links 3 values, nodes 13 hues from level 4 */
		static const struct { unsigned char layer, hue, lvl, v; } t[] = {
			{ LY_MAP, 0, 1, 0 }, { LY_MAP, 0, 2, 1 }, { LY_MAP, 13, 5, 1 }, { LY_MAP, 0, 6, 2 }, { LY_MAP, 0, 10, 2 }, { LY_MAP, 11, 11, 3 }, { LY_MAP, 0, 15, 3 },
			{ LY_LINK, 3, 1, 0 }, { LY_LINK, 3, 2, 4 }, { LY_LINK, 3, 8, 4 }, { LY_LINK, 3, 9, 8 }, { LY_LINK, 10, 2, 12 }, { LY_LINK, 10, 15, 12 },
			{ LY_NODE, 0, 3, 0 }, { LY_NODE, 0, 4, 16 }, { LY_NODE, 1, 15, 32 }, { LY_NODE, 10, 9, 11 << 4 }, { LY_NODE, 11, 9, 16 },
			{ LY_NODE, 12, 9, 12 << 4 }, { LY_NODE, 13, 9, 16 }, { LY_NODE, 14, 9, 16 }, { LY_NODE, 15, 9, 13 << 4 },
		};
		int vb = 0;
		for (i = 0; i < (int)(sizeof t / sizeof *t); i++) {
			DLine l = { 0, 0, 0, 0, t[i].hue, t[i].lvl, t[i].layer, 1 };
			if (layer_value(&l) != t[i].v) { printf("layer_value(layer %d, hue %d, level %d) = %d, not %d\n", t[i].layer, t[i].hue, t[i].lvl, layer_value(&l), t[i].v); vb = bad = 1; }
		}
		printf("plane values: %s\n", vb ? "DIFFER" : "ok");
	}
	{	/* the palette: each entry is the pal[] colour of the plan's table */
		static unsigned char pal[768], out[768];
		int vb = 0;
		for (i = 0; i < 768; i++) pal[i] = i * 7 + i / 3;
		layer_palette(pal, out);
		for (i = 0; i < 256; i++) {
			int nn = i >> 4, k = i >> 2 & 3, m = i & 3, h = -1, l = 0, c;
			static const int nh[14] = { 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 15 };
			if (nn) { if (nn < 14) { h = nh[nn]; l = 13; } }
			else if (k) { h = k == 3 ? 10 : 2; l = k == 3 ? 14 : k == 2 ? 12 : 7; }
			else if (m) { h = 0; l = m == 1 ? 5 : m == 2 ? 9 : 13; }
			for (c = 0; c < 3; c++) if (out[i * 3 + c] != (h < 0 ? 0 : pal[(h * 16 + l) * 3 + c])) vb = 1;
		}
		if (vb) bad = 1;
		printf("palette: %s\n", vb ? "DIFFERS" : "ok");
	}
	return bad;
}
