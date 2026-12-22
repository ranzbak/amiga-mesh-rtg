/* AGA without FPU: the draw list (dlist.h) as blitter lines in 8 bitplanes, three layers of planes:
   the map (planes 0-1), the links (2-3), the nodes (4-7). A line sets its value's bits with one OR line
   blit a plane; the palette lets the top layer win. Shared by the Amiga (blit.c) and the PC (host,
   tools/layer_test.c): the PC model draws the same pixels as the blitter. */
#ifndef LAYERS_H
#define LAYERS_H
#include "dlist.h"
extern const unsigned char node_v[16];   /* a node hue's value, layers.c */
static inline int layer_value(const DLine *l)       /* the 8-bit plane value of a line, 0: not drawn */
{
	int v = l->lvl;
	switch (l->layer) {
	case LY_MAP:  return v < 2 ? 0 : v >= 11 ? 3 : v >= 6 ? 2 : 1;
	case LY_LINK: return v < 2 ? 0 : (l->hue == 10 /* RED */ ? 3 : v >= 9 ? 2 : 1) << 2;
	default:      return v < 4 ? 0 : node_v[l->hue & 15] << 4;
	}
}

void layer_palette(const unsigned char *pal, unsigned char *out768);   /* 256 colours from the 16x16 pal[] */
typedef struct { unsigned short con0, con1, size, apt, amod, bmod; long cpt_off; } BlitLine;  /* one plane's register set */
/* BLTCON1 bits 4..2 (SUD, SUL, AUL): x major: sometimes up/down, y up: SUL, x left: AUL;
   y major: sometimes left/right, x left: SUL, y up: AUL */
static inline int blit_setup(int x0, int y0, int x1, int y1, int bpr, BlitLine *b)   /* 0: nothing to draw */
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
	b->cpt_off = (long)((unsigned)(unsigned short)y0 * (unsigned short)bpr) + (x0 >> 3 & ~1);   /* y0 >= 0: mulu.w */
	return 1;
}

void model_line(const BlitLine *b, unsigned char *plane, int bpr);      /* the PC model: the blitter's pixels */
void layer_draw(const DLine *l, int n, unsigned char *const *planes, int bpr);   /* the PC model of blit.c */
#endif
