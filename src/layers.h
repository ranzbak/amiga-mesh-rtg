/* AGA without FPU: the draw list (dlist.h) as blitter lines in 4 bitplanes (16 colours): the map in
   plane 0, the links in plane 1, the nodes, words and logos in planes 2-3 with three colours a frame:
   the main hue (4), white and grey (8), a second hue (12, two blits). A line is one OR line blit a plane
   of its value; the palette lets the top layer win (layer_palette). Shared by the Amiga (blit.c) and the
   PC (host, tools/layer_test.c): the PC model draws the same pixels as the blitter. */
#ifndef LAYERS_H
#define LAYERS_H
#include "dlist.h"
#define LAYER_PLANES 4
extern unsigned char layer_node[16];    /* a node hue's value this frame: layer_palette() sets it */
static inline int layer_value(const DLine *l)       /* the plane bits of a line, 0: not drawn */
{
	int v = l->lvl;
	switch (l->layer) {
	case LY_MAP:  return v < 2 ? 0 : 1;
	case LY_LINK: return v < 2 ? 0 : 2;
	default:      return v < 4 ? 0 : layer_node[l->hue & 15];
	}
}

/* the 16 colours (repeated to 256) from the 16x16 pal[] and the list, and layer_node[]: call it before
   the list is drawn. The map grey at its lines' mean level; links red when most are red (else teal); the
   node layer's two coloured hues with most lines, white and grey for words, faces and grey figures */
void layer_palette(const unsigned char *pal, const DLine *l, int n, unsigned char *out768);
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
