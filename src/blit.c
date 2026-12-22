/* AGA without FPU: the draw list into the bitplanes by the blitter, through the OS queue (QBlit), one
   blit a call of the node's function: first the clear of the rows the buffer had (its planes only),
   then one OR line blit a line and plane. The CPU never writes the bitplanes. Only the planes are in
   chip RAM; the node, the list and this state are where the program is. */
#include <exec/exec.h>
#include <hardware/custom.h>
#include <hardware/blit.h>
#include <graphics/gfx.h>
#include <devices/timer.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/timer.h>
#include "layers.h"
#include "blit.h"

#define CU ((volatile struct Custom *)0xdff000)
extern struct Device *TimerBase;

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
unsigned long bq_eclock(void)
{
	struct EClockVal e;
	if (!TimerBase) return 0;
	ReadEClock(&e);
	return e.ev_lo;
}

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
	q.t1 = bq_eclock();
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

int bq_init(void)
{
	int s = AllocSignal(-1);
	if (s < 0) return 0;
	q.task = FindTask(NULL); q.sig = 1UL << s;
	q.n.function = bq_next; q.n.cleanup = bq_cleanup; q.n.stat = CLEANUP;
	return 1;
}
void bq_start(struct BitMap *bm, const DLine *l, int n, int clear_y0, int clear_y1, int clear_mask)
{
	int m;
	bq_wait();
	q.bm = bm; q.bpr = bm->BytesPerRow; q.words = (GetBitMapAttr(bm, BMA_WIDTH) + 15) >> 4;
	q.l = l; q.left = n; q.v = 0;
	q.cmask = clear_y1 >= clear_y0 ? clear_mask & 255 : 0; q.cy0 = clear_y0; q.crows = clear_y1 - clear_y0 + 1;
	nextline();
	q.blits = count(l, n);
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
unsigned long bq_time(void) { return q.last; }
