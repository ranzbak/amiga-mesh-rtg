/* The layers of the AGA copy without FPU: plane values, the palette, the blitter's line set-up and a
   model of its line mode (the Hardware Reference Manual's algorithm, as UAE runs it). */
#include "layers.h"

enum { GREY, AMBER, TEAL, BLUE, GREEN, MAGENTA, VIOLET, ORANGE, YELLOW, PINK, RED, SEA, TEXT, LAND, CITY, TEAR };  /* scene.c's hues */
static const unsigned char node_v[16] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 1, 12, 1, 1, 13 };   /* SEA, LAND, CITY as GREY */
static const unsigned char node_hue[14] = { 0, GREY, AMBER, TEAL, BLUE, GREEN, MAGENTA, VIOLET, ORANGE, YELLOW, PINK, RED, TEXT, TEAR };

int layer_value(const DLine *l)
{
	int v = l->lvl;
	switch (l->layer) {
	case LY_MAP:  return v < 2 ? 0 : v >= 11 ? 3 : v >= 6 ? 2 : 1;
	case LY_LINK: return v < 2 ? 0 : (l->hue == RED ? 3 : v >= 9 ? 2 : 1) << 2;
	default:      return v < 4 ? 0 : node_v[l->hue & 15] << 4;
	}
}

void layer_palette(const unsigned char *pal, unsigned char *out)
{
	static const unsigned char grey[3] = { 5, 9, 13 };
	int i, c;
	for (i = 0; i < 256; i++) {
		int n = i >> 4, k = i >> 2 & 3, m = i & 3, e = -1;
		if (n) e = n < 14 ? node_hue[n] * 16 + 13 : -1;
		else if (k) e = k == 3 ? RED * 16 + 14 : TEAL * 16 + (k == 2 ? 12 : 7);
		else if (m) e = GREY * 16 + grey[m - 1];
		for (c = 0; c < 3; c++) out[i * 3 + c] = e < 0 ? 0 : pal[e * 3 + c];
	}
}

/* BLTCON1 bits 4..2 (SUD, SUL, AUL): x major: sometimes up/down, y up: SUL, x left: AUL;
   y major: sometimes left/right, x left: SUL, y up: AUL */
int blit_setup(int x0, int y0, int x1, int y1, int bpr, BlitLine *b)
{
	int dx = x1 - x0, dy = y1 - y0, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, dmax, dmin, oct, e;
	if (ax >= ay) { dmax = ax; dmin = ay; oct = 4 | (dy < 0) << 1 | (dx < 0); }
	else { dmax = ay; dmin = ax; oct = (dx < 0) << 1 | (dy < 0); }
	if (dmax >= 1024) return 0;
	e = 4 * dmin - 2 * dmax;
	b->con0 = (x0 & 15) << 12 | 0x0B00 | 0xEA;        /* A, C, D; D = A B + C: OR */
	b->con1 = oct << 2 | (e < 0) << 6 | 1;            /* LINE, SIGN */
	b->size = (dmax + 1) << 6 | 2;
	b->apt = (unsigned short)e; b->amod = (unsigned short)(4 * (dmin - dmax)); b->bmod = (unsigned short)(4 * dmin);
	b->cpt_off = (long)y0 * bpr + (x0 >> 3 & ~1);
	return 1;
}

void model_line(const BlitLine *b, unsigned char *plane, int bpr)
{
	int x = (int)(b->cpt_off % bpr) * 8 + (b->con0 >> 12), y = (int)(b->cpt_off / bpr), n = b->size >> 6;
	int sud = b->con1 >> 4 & 1, sul = b->con1 >> 3 & 1, aul = b->con1 >> 2 & 1, sign = b->con1 >> 6 & 1;
	short apt = (short)b->apt;
	while (n--) {
		plane[(long)y * bpr + (x >> 3)] |= 0x80 >> (x & 7);
		apt += sign ? (short)b->bmod : (short)b->amod;
		if (!sign) { if (sud) y += sul ? -1 : 1; else x += sul ? -1 : 1; }
		if (sud) x += aul ? -1 : 1; else y += aul ? -1 : 1;
		sign = apt < 0;
	}
}

/* the PC model of blit.c: the list into 8 planes as the blitter draws it (a wide line: a second one across) */
void layer_draw(const DLine *l, int n, unsigned char *const *planes, int bpr)
{
	BlitLine b;
	for (; n--; l++) {
		int v = layer_value(l), k, p;
		int flat = (l->x1 > l->x0 ? l->x1 - l->x0 : l->x0 - l->x1) >= (l->y1 > l->y0 ? l->y1 - l->y0 : l->y0 - l->y1);
		if (!v) continue;
		for (k = 0; k < (l->w > 1 ? 2 : 1); k++)
			if (blit_setup(l->x0 + (k && !flat), l->y0 + (k && flat), l->x1 + (k && !flat), l->y1 + (k && flat), bpr, &b))
				for (p = 0; p < 8; p++) if (v >> p & 1) model_line(&b, planes[p], bpr);
	}
}
