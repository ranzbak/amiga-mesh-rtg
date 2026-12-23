/* the blitter queue of the AGA copy without FPU (blit.c) */
#ifndef BLIT_H
#define BLIT_H
#include <graphics/gfx.h>
#include "dlist.h"
int  bq_init(void);                             /* 0: no signal */
void bq_free(void);                             /* its signal back */
void bq_start(struct BitMap *bm, const DLine *l, int n, int clear_y0, int clear_y1, int clear_mask, int *used);   /* used: y0, y1, planes the list draws */
int  bq_busy(void);
void bq_wait(void);                             /* the queue and the blitter idle */
unsigned long bq_time(void);                    /* E clock ticks of the last list, start to end */
extern unsigned long bq_sum;                    /* and of all lists */
extern int bq_own;                              /* 1: amiga.c owns the blitter and the system (no OwnBlitter) */
#endif
