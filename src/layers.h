/* AGA without FPU: the draw list (dlist.h) as blitter lines in 8 bitplanes, three layers of planes:
   the map (planes 0-1), the links (2-3), the nodes (4-7). A line sets its value's bits with one OR line
   blit a plane; the palette lets the top layer win. Shared by the Amiga (blit.c) and the PC (host,
   tools/layer_test.c): the PC model draws the same pixels as the blitter. */
#ifndef LAYERS_H
#define LAYERS_H
#include "dlist.h"
int  layer_value(const DLine *l);        /* the 8-bit plane value of a line, 0: not drawn */
void layer_palette(const unsigned char *pal, unsigned char *out768);   /* 256 colours from the 16x16 pal[] */
typedef struct { unsigned short con0, con1, size, apt, amod, bmod; long cpt_off; } BlitLine;  /* one plane's register set */
int  blit_setup(int x0, int y0, int x1, int y1, int bpr, BlitLine *b);  /* 0: nothing to draw */
void model_line(const BlitLine *b, unsigned char *plane, int bpr);      /* the PC model: the blitter's pixels */
void layer_draw(const DLine *l, int n, unsigned char *const *planes, int bpr);   /* the PC model of blit.c */
#endif
