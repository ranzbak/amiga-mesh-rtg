/* The layers of the AGA copy without FPU: plane values, the palette, the blitter's line set-up and a
   model of its line mode (the Hardware Reference Manual's algorithm, as UAE runs it). */
#include "layers.h"

enum { GREY, AMBER, TEAL, BLUE, GREEN, MAGENTA, VIOLET, ORANGE, YELLOW, PINK, RED, SEA, TEXT, LAND, CITY, TEAR };  /* scene.c's hues */
unsigned char layer_node[16];

void layer_palette(const unsigned char *pal, const DLine *l, int n, unsigned char *out)
{
	static const unsigned short white = 1 << GREY | 1 << TEXT | 1 << SEA | 1 << LAND | 1 << CITY | 1 << TEAR;   /* the node layer's white and grey */
	long votes[16] = { 0 }, red = 0, links = 0, lsum = 0, msum = 0, maps = 0;
	int e[16], i, c, h1 = -1, h2 = -1;
	for (; n--; l++)
		if (l->layer == LY_MAP) { if (l->lvl >= 2) { msum += l->lvl; maps++; } }
		else if (l->layer == LY_LINK) { if (l->lvl >= 2) { red += l->hue == RED; lsum += l->lvl; links++; } }
		else if (l->lvl >= 4) votes[l->hue & 15]++;
	for (i = 0; i < 16; i++)                                /* the two coloured hues with most lines */
		if (!(white >> i & 1) && votes[i]) {
			if (h1 < 0 || votes[i] > votes[h1]) { h2 = h1; h1 = i; }
			else if (h2 < 0 || votes[i] > votes[h2]) h2 = i;
		}
	for (i = 0; i < 16; i++) layer_node[i] = i == h1 ? 4 : i == h2 ? 12 : white >> i & 1 || h1 < 0 ? 8 : 4;   /* further hues: the main one */
	if (h1 < 0) h1 = TEXT;
	if (h2 < 0) h2 = h1;
	e[0] = -1;
	e[1] = GREY * 16 + (maps ? msum / maps : 9);
	e[2] = e[3] = 2 * red > links ? RED * 16 + 14 : TEAL * 16 + (links && lsum / links >= 9 ? 12 : 7);
	for (i = 4; i < 16; i++) e[i] = (i < 8 ? h1 : i < 12 ? TEXT : h2) * 16 + 13;
	for (i = 0; i < 256; i++)
		for (c = 0; c < 3; c++) out[i * 3 + c] = e[i & 15] < 0 ? 0 : pal[e[i & 15] * 3 + c];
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
