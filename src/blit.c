/* AGA without FPU: the draw list into the bitplanes by the blitter, fed by the CPU with the blitter
   owned (or through the OS queue, QBlit, one blit a call of the node's function: -DBLITQ): first the
   clear of the rows the buffer had (its planes only), then one OR line blit a line and plane. The CPU never writes the bitplanes. Only the planes are in
   chip RAM; the node, the list and this state are where the program is. */
#include <exec/exec.h>
#include <hardware/custom.h>
#include <hardware/blit.h>
#include <hardware/dmabits.h>
#include <graphics/gfx.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include "layers.h"
#include "blit.h"

#define CU ((volatile struct Custom *)0xdff000)

static struct {
	struct bltnode n;
	struct BitMap *bm;
	int bpr, words;
	const DLine *l, *cur; int left;             /* the lines not looked at yet; the one being drawn */
	int v, pass;                                /* its planes still to draw; 1: its second line is still to come */
	BlitLine bl;
	int cmask, cy0, crows;                      /* the clear: planes still to clear, the rows */
	long blits;                                 /* blits still to start */
	struct Task *task; ULONG sig;
	volatile int busy;
	ULONG t0, t1, last;                         /* E clock at the start and the end, the last list's time (STATS) */
} q;
unsigned long bq_sum;
int bq_own;
extern unsigned long (*sc_clock)(void);
static unsigned long bq_eclock(void) { return sc_clock ? sc_clock() : 0; }     /* amiga.c's E clock, also with the OS off */

#ifdef BLITQ
/* the next line with a plane to draw: its set-up in q.bl, its planes in q.v */
static void nextline(void)
{
	while (q.left > 0) {
		const DLine *l = q.l++;
		int v = layer_value(l);
		q.left--;
		if (!v || !blit_setup(l->x0, l->y0, l->x1, l->y1, q.bpr, &q.bl)) continue;
		q.v = v; q.cur = l; q.pass = l->w > 1;     /* 1: then the line beside it */
		return;
	}
}
static int bq_next(void)
{
	volatile struct Custom *c = CU;
	if (q.cmask) {                              /* clear one plane's rows */
		int p = __builtin_ctz(q.cmask);
		q.cmask &= q.cmask - 1;
		c->bltcon0 = 0x0100; c->bltcon1 = 0;
		c->bltdpt = q.bm->Planes[p] + (long)q.cy0 * q.bpr;
		c->bltdmod = q.bpr - q.words * 2;
		c->bltsize = q.crows << 6 | q.words;
	} else {
		int p = __builtin_ctz(q.v);
		q.v &= q.v - 1;
		c->bltcon0 = q.bl.con0; c->bltcon1 = q.bl.con1;
		c->bltafwm = 0xffff; c->bltalwm = 0xffff;
		c->bltadat = 0x8000; c->bltbdat = 0xffff;
		c->bltapt = (APTR)(LONG)(WORD)q.bl.apt;
		c->bltamod = q.bl.amod; c->bltbmod = q.bl.bmod;
		c->bltcmod = q.bpr; c->bltdmod = q.bpr;
		c->bltcpt = q.bm->Planes[p] + q.bl.cpt_off;
		c->bltdpt = q.bm->Planes[p] + q.bl.cpt_off;
		c->bltsize = q.bl.size;
		if (!q.v) {
			const DLine *l = q.cur;
			int flat = (l->x1 > l->x0 ? l->x1 - l->x0 : l->x0 - l->x1) >= (l->y1 > l->y0 ? l->y1 - l->y0 : l->y0 - l->y1);
			if (q.pass && blit_setup(l->x0 + !flat, l->y0 + flat, l->x1 + !flat, l->y1 + flat, q.bpr, &q.bl)) {
				q.pass = 0; q.v = layer_value(l);      /* the second line, one pixel across */
			} else nextline();
		}
	}
	return --q.blits > 0;
}
static int bq_cleanup(void)
{
	q.t1 = bq_eclock(); bq_sum += q.t1 - q.t0;
	q.busy = 0;
	Signal(q.task, q.sig);
	return 0;
}

/* blits a list makes: for the count, without starting any */
static long count(const DLine *l, int n)
{
	long k = 0;
	for (; n--; l++) {
		int v = layer_value(l), b = 0;
		for (; v; v &= v - 1) b++;
		k += l->w > 1 ? 2 * b : b;
	}
	return k;
}

#endif

void bq_free(void) { if (q.sig) FreeSignal(__builtin_ctz(q.sig)); q.sig = 0; }
int bq_init(void)
{
	int s = AllocSignal(-1);
	if (s < 0) return 0;
	q.task = FindTask(NULL); q.sig = 1UL << s;
#ifdef BLITQ
	q.n.function = bq_next; q.n.cleanup = bq_cleanup; q.n.stat = CLEANUP;
#endif
	return 1;
}
#ifndef BLITQ
/* the list fed at once by the CPU, the blitter owned for all of it (-DBLITQ: through QBlit, one blit
   an interrupt, as in Task 6; logged in fast-nofpu-log.md): the constant registers once, a line's
   modulos once, a further plane its BLTCON0/1, pointers and size */
static inline void bwait(volatile struct Custom *c) { (void)c->dmaconr; while (c->dmaconr & DMAF_BLTDONE) ; }
void bq_start(struct BitMap *bm, const DLine *l, int n, int clear_y0, int clear_y1, int clear_mask, int *used)
{
	volatile struct Custom *c = CU;
	int bpr = bm->BytesPerRow, words = (GetBitMapAttr(bm, BMA_WIDTH) + 15) >> 4, m, pass, y0 = 32767, y1 = -1;
	BlitLine b;
	q.last = q.t1 - q.t0; q.t0 = bq_eclock();
	if (!bq_own) { OwnBlitter(); WaitBlit(); }
	if (clear_y1 >= clear_y0)
		for (m = clear_mask & 255; m; m &= m - 1) {
			bwait(c);
			c->bltcon0 = 0x0100; c->bltcon1 = 0; c->bltdmod = bpr - words * 2;
			c->bltdpt = bm->Planes[__builtin_ctz(m)] + (long)clear_y0 * bpr;
			c->bltsize = (clear_y1 - clear_y0 + 1) << 6 | words;
		}
	m = 0;
	bwait(c);
	c->bltafwm = 0xffff; c->bltalwm = 0xffff; c->bltadat = 0x8000; c->bltbdat = 0xffff; c->bltcmod = bpr; c->bltdmod = bpr;
	for (; n--; l++) {
		int v0 = layer_value(l), flat, a = l->y0 < l->y1 ? l->y0 : l->y1, z = (l->y0 < l->y1 ? l->y1 : l->y0) + (l->w > 1);
		if (!v0) continue;
		m |= v0; if (a < y0) y0 = a; if (z > y1) y1 = z;        /* what this list will need cleared, three frames on */
		flat = (l->x1 > l->x0 ? l->x1 - l->x0 : l->x0 - l->x1) >= (l->y1 > l->y0 ? l->y1 - l->y0 : l->y0 - l->y1);
		for (pass = 0; pass < (l->w > 1 ? 2 : 1); pass++) {
			int v = v0, first = 1;
			if (!blit_setup(l->x0 + (pass && !flat), l->y0 + (pass && flat), l->x1 + (pass && !flat), l->y1 + (pass && flat), bpr, &b)) continue;
			for (; v; v &= v - 1) {
				UBYTE *d = bm->Planes[__builtin_ctz(v)] + b.cpt_off;
				bwait(c);
				c->bltcon0 = b.con0; c->bltcon1 = b.con1;      /* a line blit leaves its ASH and SIGN in them */
				if (first) { c->bltamod = b.amod; c->bltbmod = b.bmod; first = 0; }
				c->bltapt = (APTR)(LONG)(WORD)b.apt;
				c->bltcpt = d; c->bltdpt = d;
				c->bltsize = b.size;
			}
		}
	}
	bwait(c);
	if (!bq_own) DisownBlitter();
	used[0] = y0; used[1] = y1; used[2] = m;
	q.t1 = bq_eclock(); bq_sum += q.t1 - q.t0;
}
int bq_busy(void) { return 0; }
void bq_wait(void) { }
#else
void bq_start(struct BitMap *bm, const DLine *l, int n, int clear_y0, int clear_y1, int clear_mask, int *used)
{
	int m;
	bq_wait();
	q.bm = bm; q.bpr = bm->BytesPerRow; q.words = (GetBitMapAttr(bm, BMA_WIDTH) + 15) >> 4;
	q.l = l; q.left = n; q.v = 0;
	q.cmask = clear_y1 >= clear_y0 ? clear_mask & 255 : 0; q.cy0 = clear_y0; q.crows = clear_y1 - clear_y0 + 1;
	nextline();
	q.blits = count(l, n);
	{
		int y0 = 32767, y1 = -1, m = 0, i;
		for (i = 0; i < n; i++) {
			int v = layer_value(&l[i]), a = l[i].y0 < l[i].y1 ? l[i].y0 : l[i].y1, z = (l[i].y0 < l[i].y1 ? l[i].y1 : l[i].y0) + (l[i].w > 1);
			if (!v) continue;
			m |= v; if (a < y0) y0 = a; if (z > y1) y1 = z;
		}
		used[0] = y0; used[1] = y1; used[2] = m;
	}
	for (m = q.cmask; m; m &= m - 1) q.blits++;
	q.last = q.t1 - q.t0;                       /* bq_wait above: the previous list is done */
	q.t0 = q.t1 = bq_eclock();
	if (!q.blits) return;
	q.busy = 1;
	SetSignal(0, q.sig);
	QBlit(&q.n);
}
int bq_busy(void) { return q.busy; }
void bq_wait(void)
{
	while (q.busy) Wait(q.sig);
	WaitBlit();
}
#endif
unsigned long bq_time(void) { return q.last; }
