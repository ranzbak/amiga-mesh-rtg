/* layer_test: the blitter line set-up (blit_setup) through the PC model (model_line) against a plain
   Bresenham with the blitter's rule (first pixel drawn, error 4 dmin - 2 dmax, a minor step at error
   >= 0), every octant, lengths 0 to 300, the edges of 320 x 200 and 320 x 256; the plane values and the
   palette of the layers (4 planes) against small cases. Exit 1 on a difference. */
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
	{	/* plane values and palette: map plane 0, links plane 1, nodes in planes 2-3 by the frame's votes;
		   each case: the list, the values its lines get, and the pal[] entry (hue * 16 + level) of colours 1, 2, 4, 8, 12 */
		static unsigned char pal[768], out[768];
		static const struct { DLine l[6]; int n, v[6], e[5]; } t[] = {
			{ { { 0, 0, 0, 0, 0, 5, LY_MAP, 1 }, { 0, 0, 0, 0, 0, 9, LY_MAP, 1 }, { 0, 0, 0, 0, 10, 8, LY_LINK, 1 }, { 0, 0, 0, 0, 3, 1, LY_LINK, 1 },
			    { 0, 0, 0, 0, 0, 9, LY_NODE, 1 }, { 0, 0, 0, 0, 1, 9, LY_NODE, 1 } }, 6, { 1, 1, 2, 0, 8, 4 },
			  { 0 * 16 + 7, 10 * 16 + 14, 1 * 16 + 13, 12 * 16 + 13, 1 * 16 + 13 } },
			{ { { 0, 0, 0, 0, 10, 9, LY_LINK, 1 }, { 0, 0, 0, 0, 3, 9, LY_LINK, 1 }, { 0, 0, 0, 0, 3, 9, LY_LINK, 1 },
			    { 0, 0, 0, 0, 5, 9, LY_NODE, 1 }, { 0, 0, 0, 0, 7, 9, LY_NODE, 1 }, { 0, 0, 0, 0, 7, 3, LY_NODE, 1 } }, 6, { 2, 2, 2, 4, 12, 0 },     /* a tie: the lower hue first */
			  { 0 * 16 + 9, 2 * 16 + 12, 5 * 16 + 13, 12 * 16 + 13, 7 * 16 + 13 } },
			{ { { 0, 0, 0, 0, 3, 12, LY_LINK, 1 }, { 0, 0, 0, 0, 12, 9, LY_NODE, 1 }, { 0, 0, 0, 0, 13, 9, LY_NODE, 1 } }, 3, { 2, 8, 8 },
			  { 0 * 16 + 9, 2 * 16 + 12, 12 * 16 + 13, 12 * 16 + 13, 12 * 16 + 13 } },
		};
		int vb = 0, k, j;
		for (i = 0; i < 768; i++) pal[i] = i * 7 + i / 3;
		for (k = 0; k < 3; k++) {
			layer_palette(pal, t[k].l, t[k].n, out);
			for (j = 0; j < t[k].n; j++)
				if (layer_value(&t[k].l[j]) != t[k].v[j]) { printf("case %d line %d: value %d, not %d\n", k, j, layer_value(&t[k].l[j]), t[k].v[j]); vb = 1; }
			for (i = 0; i < 256; i++) {
				int v = i & 15, e = !v ? -1 : v == 1 ? t[k].e[0] : v < 4 ? t[k].e[1] : t[k].e[2 + (v >> 2) - 1], c;
				for (c = 0; c < 3; c++) if (out[i * 3 + c] != (e < 0 ? 0 : pal[e * 3 + c])) { if (!vb) printf("case %d colour %d differs\n", k, i); vb = 1; }
			}
		}
		if (vb) bad = 1;
		printf("plane values and palette: %s\n", vb ? "DIFFER" : "ok");
	}
	return bad;
}
