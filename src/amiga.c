/* Mesh on the Amiga: a Picasso96 screen with three buffers, the palette, the
   music from a CIA timer, and the way out. The OS stays alive. */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <workbench/startup.h>
#include <intuition/intuition.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <hardware/custom.h>
#include <hardware/cia.h>
#include <hardware/dmabits.h>
#include <hardware/intbits.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cia.h>
#include <devices/timer.h>
#include <proto/timer.h>
#include "gfx.h"
#include "player.h"
#include "scene.h"
#include "c2p.h"
#include "layers.h"
#include "blit.h"
void soft_gfx_init(void), soft_scene_init(void), soft_scene_draw(long);   /* built without FPU */
void f881_gfx_init(void), f881_scene_init(void), f881_scene_draw(long);   /* built for a 68881/68882 */
extern unsigned long (*sc_clock)(void), sc_t[20];                         /* STATS: the soft copy's parts */
extern int sc_lod;                                                          /* LOWDETAIL: the soft copy draws about half the lines */

#define custom ((volatile struct Custom *)0xdff000)
#define ciaa   ((volatile struct CIA *)0xbfe001)
#define ciab   ((volatile struct CIA *)0xbfd000)

SHARED struct ExecBase *SysBase;               /* SHARED: blit.c too */
struct DosLibrary *DOSBase;
struct IntuitionBase *IntuitionBase;
SHARED struct GfxBase *GfxBase;
static struct Library *P96Base;
SHARED struct Device *TimerBase;                      /* STATS only: the E clock for the phase times */
static struct timerequest treq;

__attribute__((used)) static const char ver[] = "$VER: Mesh 1.0 (21.12.2026)";

__asm__(".section .rodata\n.balign 4\nmodule: .incbin \"music/mesh.mod\"\nmodule_end: .balign 4\n.text");
extern const u8 module[], module_end[];

void *memset(void *d, int v, unsigned long n) { u8 *p = d; while (n--) { *p++ = v; __asm__ volatile(""); } return d; }
void *memcpy(void *d, const void *s, unsigned long n) { u8 *p = d; const u8 *q = s; while (n--) { *p++ = *q++; __asm__ volatile(""); } return d; }

/* ----------------------------------------------- the four Picasso96 calls */
struct RenderInfo { UBYTE *Memory; WORD BytesPerRow, pad; ULONG RGBFormat; };
#define TAG_P96(n) (TAG_USER + 96 + (n))
static ULONG p96BestModeIDTagList(struct TagItem *t)
{
	register ULONG d0 __asm("d0"); register void *a0 __asm("a0") = t; register struct Library *a6 __asm("a6") = P96Base;
	__asm__ volatile("jsr -0x3c(%%a6)" : "=r"(d0), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory");
	return d0;
}
static LONG p96LockBitMap(struct BitMap *b, struct RenderInfo *r)
{
	register LONG d0 __asm("d0") = sizeof *r; register void *a0 __asm("a0") = b; register void *a1 __asm("a1") = r;
	register struct Library *a6 __asm("a6") = P96Base;
	__asm__ volatile("jsr -0x30(%%a6)" : "+r"(d0), "+r"(a0), "+r"(a1) : "r"(a6) : "d1", "cc", "memory");
	return d0;
}
static void p96UnlockBitMap(struct BitMap *b, LONG lock)
{
	register LONG d0 __asm("d0") = lock; register void *a0 __asm("a0") = b; register struct Library *a6 __asm("a6") = P96Base;
	__asm__ volatile("jsr -0x36(%%a6)" : "+r"(d0), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory");
}

/* ----------------------------------------------------------------- the music */
/* One CIA-B timer runs a cycle of three periods, 50 times a second: tick and
   DMA off, DMA on, then the loop pointers. The CIA takes a new latch value at
   the next underflow, so each interrupt sets the period after the next. */
#define ECLOCKS (709379 / 50)
#define SHORTP  500                             /* 0.7 ms: a word at the lowest note */
static struct Library *ciares;
static struct Interrupt ciaint;
static int timer = -1;                          /* 0 A, 1 B */
static struct Task *me;
static ULONG tickmask;
static u8 *chipmod;
static int own;                                 /* 1: the OS is off (AGA), see sys_off() */

static void latch(unsigned v)
{
	if (timer) { ciab->ciatblo = v; ciab->ciatbhi = v >> 8; }
	else       { ciab->ciatalo = v; ciab->ciatahi = v >> 8; }
}

static void irq(void)
{
	static int phase;
	static UWORD on;
	int i;

	switch (phase) {
	case 0:
		mod_tick();
		for (on = i = 0; i < 4; i++) if (mod_ch[i].trig) on |= 1 << i;
		custom->dmacon = on;
		for (i = 0; i < 4; i++) {
			Chan *c = mod_ch + i;
			if (c->trig) { custom->aud[i].ac_ptr = (UWORD *)c->ptr; custom->aud[i].ac_len = c->len; }
			if (c->per) custom->aud[i].ac_per = c->per;
			custom->aud[i].ac_vol = c->vol;
		}
		latch(SHORTP);
		if (!own) Signal(me, tickmask);
		break;
	case 1:
		custom->dmacon = DMAF_SETCLR | on;
		latch(ECLOCKS - 2 * SHORTP);
		break;
	case 2:
		for (i = 0; i < 4; i++) if (on >> i & 1) {
			custom->aud[i].ac_ptr = (UWORD *)mod_ch[i].lptr;
			custom->aud[i].ac_len = mod_ch[i].llen ? mod_ch[i].llen : 1;
		}
		latch(SHORTP);
	}
	if (++phase == 3) phase = 0;
}

static int music_start(void)
{
	int t;
	ciaint.is_Node.ln_Type = NT_INTERRUPT;
	ciaint.is_Node.ln_Name = "Mesh music";
	ciaint.is_Code = (void (*)())irq;
	if (!(ciares = OpenResource((STRPTR)"ciab.resource"))) return 0;
	Disable();
	for (t = 0; t < 2 && timer < 0; t++)
		if (!AddICRVector(ciares, t ? CIAICRB_TB : CIAICRB_TA, &ciaint)) timer = t;
	if (timer >= 0) {
		custom->dmacon = DMAF_AUDIO;
		custom->adkcon = 0xff;                  /* no modulation between channels */
		if (timer) ciab->ciacrb = ciab->ciacrb & 0x80;
		else ciab->ciacra = ciab->ciacra & 0xc0;
		latch(SHORTP);
		if (timer) ciab->ciacrb |= CIACRBF_LOAD | CIACRBF_START;
		else ciab->ciacra |= CIACRAF_LOAD | CIACRAF_START;
	}
	Enable();
	return timer >= 0;
}

#ifdef PROF
/* -DPROF: the bench's PC, 4000 times a second from the free CIA-B timer, to SYS:prof.bin (a long: the
   address of prof_irq; then the PCs; 0: not in user code). The PC is in the level 6 frame on the
   supervisor stack: SR, PC, then the format word 0x0078 */
#define PROF_N (1L << 18)
static ULONG *prof_pc, prof_n;
static struct Interrupt profint;
static void prof_irq(void)
{
	volatile UWORD here = 0;
	UWORD *s = (UWORD *)&here;
	int i;
	for (i = 0; i < 160; i++, s++)
		if (s[3] == 0x0078 && !(s[0] & 0xc000) && (s[0] & 0x0700) < 0x0600 && !(s[2] & 1)) {
			if (prof_n < PROF_N) prof_pc[prof_n++] = s[0] & 0x2000 ? 1 : *(ULONG *)(s + 1);   /* 1: supervisor */
			return;
		}
	if (prof_n < PROF_N) prof_pc[prof_n++] = 0;
}
static void prof_start(void)
{
	if (!(prof_pc = AllocVec(PROF_N * 4, MEMF_ANY)) || !(ciares = OpenResource((STRPTR)"ciab.resource"))) return;
	profint.is_Node.ln_Type = NT_INTERRUPT; profint.is_Node.ln_Name = "Mesh prof"; profint.is_Code = (void (*)())prof_irq;
	Disable();
	if (!AddICRVector(ciares, CIAICRB_TB, &profint)) {
		ciab->ciacrb = ciab->ciacrb & 0x80;     /* continuous, E clock */
		ciab->ciatblo = 177; ciab->ciatbhi = 0;
		ciab->ciacrb |= CIACRBF_LOAD | CIACRBF_START;
	} else { FreeVec(prof_pc); prof_pc = 0; }
	Enable();
}
static void prof_stop(void)
{
	BPTR f;
	ULONG a = (ULONG)prof_irq;
	if (!prof_pc) return;
	Disable();
	ciab->ciacrb &= ~CIACRBF_START;
	RemICRVector(ciares, CIAICRB_TB, &profint);
	Enable();
	if ((f = Open((STRPTR)"SYS:prof.bin", MODE_NEWFILE))) { Write(f, &a, 4); Write(f, prof_pc, prof_n * 4); Close(f); }
	FreeVec(prof_pc); prof_pc = 0;
}
#endif

static void music_stop(void)
{
	int i;
	if (timer < 0) return;
	Disable();
	if (timer) ciab->ciacrb &= ~CIACRBF_START; else ciab->ciacra &= ~CIACRAF_START;
	RemICRVector(ciares, timer ? CIAICRB_TB : CIAICRB_TA, &ciaint);
	custom->dmacon = DMAF_AUDIO;
	for (i = 0; i < 4; i++) custom->aud[i].ac_vol = 0;
	timer = -1;
	Enable();
}

/* ---------------------------------------------------------------- the screen */
static struct Screen *scr;
static struct Window *win;
static struct ScreenBuffer *sb[3];
static ULONG lut[1 + 768 + 1];
static UWORD *blank;
static void *fbmem;
static int aga;                                 /* no Picasso96: 8 bitplanes (4 on the blitter path) */
static int depth = 8;
static u8 *was[3];                              /* AGA: a 32 pixel block of this buffer is not black */

static void palette_of(const u8 *p)
{
	static u8 last[768];                    /* what the screen has */
	int i, n = 3 << depth;
	for (i = 0; i < n && p[i] == last[i]; i++) ;
	if (i == n) return;
	lut[0] = (ULONG)n / 3 << 16;
	for (i = 0; i < n; i++) lut[1 + i] = (last[i] = p[i]) * 0x01010101UL;
	lut[1 + n] = 0;
	LoadRGB32(&scr->ViewPort, lut);
}

static int bl;                                  /* AGA without FPU: the blitter draws the list into the planes */
static u8 lpal[2][768];                         /* the layers' palette of each list */
static void palette(void) { if (!bl && !own) palette_of(pal); }     /* own: show() */

static void show(int b, const u8 *p);
/* the blitter path: show the buffer of the last list (its palette with it), queue this list into buffer b */
static int bshow = -1, blist, by0[3], by1[3], bmask[3];
static void blitter(int b)
{
	int u[3];
	bq_wait();
	if (bshow >= 0) {
		if (own) show(bshow, lpal[blist]);
		else { while (!ChangeScreenBuffer(scr, sb[bshow])) WaitTOF(); palette_of(lpal[blist]); }
	}
	layer_palette(pal, dl[dl_cur], dl_n[dl_cur], lpal[dl_cur]);      /* first: it gives the node lines their planes */
	bq_start(sb[b]->sb_BitMap, dl[dl_cur], dl_n[dl_cur], by0[b], by1[b], bmask[b], u);     /* u: what it will need cleared, three frames on */
	by0[b] = u[0]; by1[b] = u[1]; bmask[b] = u[2];
	bshow = b; blist = dl_cur; dl_cur ^= 1;
}

/* Copy the cells that were drawn to the card, and make them black again here. */
static void blit(struct BitMap *bm)
{
	struct RenderInfo ri;
	LONG lock = p96LockBitMap(bm, &ri);
	int x, y;
	ULONG *f = (ULONG *)cell;

	for (y = 0; y < H; y++) {
		ULONG *s = (ULONG *)(fb + (long)y * W), *d = (ULONG *)(ri.Memory + (long)y * ri.BytesPerRow);
		for (x = W >> 6; x; x--, f++, s += 16, d += 16) {
			ULONG m = *f;
			int k;
			if (!m) continue;
			*f = 0;
			for (k = 0; k < 16; k += 4, m <<= 8)
				if (m >> 24) {
					if (lock) { d[k] = s[k]; d[k + 1] = s[k + 1]; d[k + 2] = s[k + 2]; d[k + 3] = s[k + 3]; }
					s[k] = s[k + 1] = s[k + 2] = s[k + 3] = 0;
				}
		}
	}
	if (lock) p96UnlockBitMap(bm, lock);
}

/* AGA: the drawn 32 pixel blocks to the bitplanes, and blocks drawn here three frames ago back to black */
static void planar(struct BitMap *bm, u8 *w)
{
	UWORD *f = (UWORD *)cell;
	unsigned int *s = (unsigned int *)fb, d[8];
	int x, y, i;

	for (y = 0; y < H; y++) {
		long o = (long)y * bm->BytesPerRow;
		for (x = W >> 5; x; x--, f++, s += 8, w++, o += 4) {
			if (*f) {
				for (i = 0; i < 8; i++) { d[i] = s[i]; s[i] = 0; }
				*f = 0; *w = 1;
				c2p32(d);
			} else if (*w) {
				*w = 0;
				for (i = 0; i < 8; i++) d[i] = 0;
			} else continue;
			for (i = 0; i < 8; i++) *(unsigned int *)(bm->Planes[c2p_plane[i]] + o) = d[i];
		}
	}
}

/* ------------------------------------------------- AGA: the system taken over
   The usual OS-friendly takeover (amiga-bootcamp 08_graphics/views.md, copper_programming.md): the
   screen opened as before, then LoadView(NULL), OwnBlitter, Forbid, all interrupts off and our own
   level 2 (keyboard) and 6 (CIA-B: music, clock) handlers; a copper list for each buffer, copied from
   the screen's own list (so the same display window, fetch and FMODE, PAL or NTSC) with that buffer's
   planes, and the palette rewritten in it. A frame shows from the next vertical blank by COP1LC.
   sys_on() puts all of it back. OSAGA: the OS-friendly path. */
static ULONG ph[5];                             /* STATS: E clock ticks spent in scene, copy, palette and show; [4]: a second */
static UWORD *cl[3];                            /* chip: the copper lists */
static ULONG clsize, *vec, old2, old6;
static UWORD s_intena, s_dmacon, s_adkcon, s_intreq;
static struct View *oldview;
static struct Library *ciaares;
static struct Interrupt clkint;
static int ctimer = -1;                         /* the clock's CIA-B timer */
static volatile ULONG chi;                      /* its underflows */
static volatile UBYTE quitkey, ctrl, lostA, lostB;   /* lost: CIA flags the OS gets back */

static void key(void)                           /* a key from CIA-A's serial port, then the handshake */
{
	UBYTE k = ~ciaa->ciasdr, l;
	int n;
	ciaa->ciacra |= CIACRAF_SPMODE;
	k = k >> 1 | k << 7;                    /* the code, bit 7: up */
	for (l = custom->vhposr >> 8, n = 0; n < 3; )   /* 3 lines, 190 us: over the 85 the keyboard needs */
		if ((UBYTE)(custom->vhposr >> 8) != l) { l = custom->vhposr >> 8; n++; }
	ciaa->ciacra &= ~CIACRAF_SPMODE;
	if ((k & 0x7f) == 0x63) ctrl = !(k & 0x80);     /* CTRL */
	else if (k == 0x59 || k == 0x45 || (k == 0x33 && ctrl)) quitkey = 1;     /* F10, ESC, CTRL-C */
}
static void mouse(void)                         /* a mouse button pressed (not one held from the start): quit */
{
	static int held = -1;
	int m = !(ciaa->ciapra & CIAF_GAMEPORT0) || !(custom->potinp & 0x400);
	if (m && !held) quitkey = 1;
	held = m;
}
static __attribute__((used)) int lev2(void)     /* 1: not the CIA, the OS's servers take it (an expansion on INT2) */
{
	UBYTE icr = ciaa->ciaicr;
	if (!(icr & 0x1f)) return 1;
	if (icr & CIAICRF_SP) key();
	lostA |= icr & 0x17;
	custom->intreq = INTF_PORTS; custom->intreq = INTF_PORTS;
	return 0;
}
static __attribute__((used)) int lev6(void)
{
	UBYTE icr = ciab->ciaicr, m = timer >= 0 ? 1 << timer : 0, c = ctimer >= 0 ? 1 << ctimer : 0;
	if (!(icr & 0x1f)) return 1;
	if (icr & m) irq();
	if (icr & c) chi++;
	mouse();                                /* 150 times a second with the music: a click is shorter than a frame */
	lostB |= icr & 0x1f & ~(m | c);
	custom->intreq = INTF_EXTER; custom->intreq = INTF_EXTER;
	return 0;
}
static void clk_irq(void) { }
/* the handlers' entries: C for the work, the OS's vector when it is not ours; VBR by Supervisor() */
extern UBYTE l2stub[], l6stub[], getvbr[];
static __attribute__((used, noinline)) void stubs(void)
{
	__asm__ volatile(
		"bra.w 9f\n"
		".globl l2stub\nl2stub: movem.l %%d0-%%d1/%%a0-%%a1,-(%%sp)\n jsr %c0\n tst.l %%d0\n movem.l (%%sp)+,%%d0-%%d1/%%a0-%%a1\n"
		" bne.s 1f\n rte\n1: move.l %2,-(%%sp)\n rts\n"
		".globl l6stub\nl6stub: movem.l %%d0-%%d1/%%a0-%%a1,-(%%sp)\n jsr %c1\n tst.l %%d0\n movem.l (%%sp)+,%%d0-%%d1/%%a0-%%a1\n"
		" bne.s 2f\n rte\n2: move.l %3,-(%%sp)\n rts\n"
		".globl getvbr\ngetvbr: movec %%vbr,%%d0\n rte\n"
		"9:\n" : : "i"(lev2), "i"(lev6), "m"(old2), "m"(old6));
}

static ULONG cclock(void)                       /* the E clock from the CIA-B timer and its underflows */
{
	volatile UBYTE *hi = ctimer ? &ciab->ciatbhi : &ciab->ciatahi, *lo = ctimer ? &ciab->ciatblo : &ciab->ciatalo;
	UWORD t1, t2;
	ULONG h;
	UBYTE a, b;
	do {                                    /* t1 just after an underflow: its interrupt may still come */
		do { a = *hi; t1 = a << 8 | *lo; b = *hi; } while (a != b);
		h = chi;
		do { a = *hi; t2 = a << 8 | *lo; b = *hi; } while (a != b);
	} while (t2 > t1 || t1 > 0xfff0);
	return h << 16 | (UWORD)~t1;
}

static void cop_palette(UWORD *l, const u8 *p)  /* 256 colours into a list's colour moves, by its BPLCON3 banks */
{
	int bank = 0, lo = 0;
	for (; *l != 0xffff; l += 2) {
		UWORD r = *l;
		if (r == 0x106) { bank = l[1] >> 13; lo = l[1] >> 9 & 1; }
		else if (r >= 0x180 && r < 0x1c0) {
			const u8 *c = p + 3 * (bank * 32 + (r - 0x180) / 2);
			l[1] = lo ? (c[0] & 15) << 8 | (c[1] & 15) << 4 | (c[2] & 15) : (c[0] >> 4) << 8 | (c[1] >> 4) << 4 | c[2] >> 4;
		}
	}
}
static void show(int b, const u8 *p) { cop_palette(cl[b], p); custom->cop1lc = (ULONG)cl[b]; }

/* 0: not taken over, the OS path stays (an interlaced view, other buffer layouts, no chip RAM, no CIA-B timer for the clock) */
static int sys_off(int clock)
{
	struct cprlist *c;
	UWORD *s;
	int i, n, b, k;
	oldview = GfxBase->ActiView;
	if (!oldview || !(c = oldview->LOFCprList) || oldview->SHFCprList) return 0;
	for (b = 0; b < 3; b++) if (sb[b]->sb_BitMap->BytesPerRow != sb[0]->sb_BitMap->BytesPerRow) return 0;
	s = c->start; n = c->MaxCount;
	if (*s & 1 && !(s[1] & 1)) { s += 2; n--; }     /* the wait for the screen's top: ours start at line 0 */
	for (i = 0; i < n && !(s[2 * i] == 0xffff && s[2 * i + 1] == 0xfffe); i++) ;
	if (i == n) return 0;
	clsize = (8 + i + 1) * 4;
	for (b = 0; b < 3; b++) {
		UWORD *d = cl[b] = AllocMem(clsize, MEMF_CHIP);
		if (!d) return 0;
		for (k = 0; k < 8; k++) { *d++ = 0x142 + 8 * k; *d++ = 0; }   /* SPRxCTL: no sprite armed, sprite DMA is off */
		for (k = 0; k < i; k++) {
			UWORD r = s[2 * k], v = s[2 * k + 1];
			if (!(r & 1) && r >= 0xe0 && r < 0x100) {       /* BPLxPTH/L: this buffer's planes */
				ULONG a = (ULONG)sb[b]->sb_BitMap->Planes[(r - 0xe0) >> 2];
				v = r & 2 ? a : a >> 16;
			}
			*d++ = r; *d++ = v;
		}
		*d++ = 0xffff; *d++ = 0xfffe;
	}
	if (!(ciaares = OpenResource((STRPTR)"ciaa.resource"))) return 0;
	if (clock) {                            /* the clock: the CIA-B timer the music does not have */
		if (!ciares && !(ciares = OpenResource((STRPTR)"ciab.resource"))) return 0;
		clkint.is_Node.ln_Type = NT_INTERRUPT; clkint.is_Node.ln_Name = "Mesh clock"; clkint.is_Code = (void (*)())clk_irq;
		for (b = 0; b < 2 && ctimer < 0; b++) if (b != timer && !AddICRVector(ciares, b ? CIAICRB_TB : CIAICRB_TA, &clkint)) ctimer = b;
		if (ctimer < 0) return 0;
	}
	CacheClearU();
	quitkey = ctrl = lostA = lostB = 0; chi = 0;
	ph[4] = SysBase->ex_EClockFrequency;
	LoadView(NULL); WaitTOF(); WaitTOF();
	OwnBlitter(); WaitBlit();
	Forbid();
	s_intena = custom->intenar; s_dmacon = custom->dmaconr; s_adkcon = custom->adkconr; s_intreq = custom->intreqr;
	vec = SysBase->AttnFlags & AFF_68010 ? (ULONG *)Supervisor((ULONG (*)())getvbr) : 0;
	custom->intena = 0x7fff;
	custom->intreq = 0x7fff; custom->intreq = 0x7fff;
	custom->dmacon = DMAF_ALL & ~DMAF_AUDIO;        /* the music keeps its channels */
	old2 = vec[0x68 / 4]; old6 = vec[0x78 / 4];
	vec[0x68 / 4] = (ULONG)l2stub; vec[0x78 / 4] = (ULONG)l6stub;
	custom->cop1lc = (ULONG)cl[0]; custom->copjmp1 = 0;
	custom->dmacon = DMAF_SETCLR | DMAF_MASTER | DMAF_RASTER | DMAF_COPPER | DMAF_BLITTER;
	if (ctimer >= 0) {                      /* continuous, E clock, 0xffff */
		if (ctimer) { ciab->ciacrb &= 0x80; ciab->ciatblo = 0xff; ciab->ciatbhi = 0xff; ciab->ciacrb |= CIACRBF_LOAD | CIACRBF_START; }
		else { ciab->ciacra &= 0xc0; ciab->ciatalo = 0xff; ciab->ciatahi = 0xff; ciab->ciacra |= CIACRAF_LOAD | CIACRAF_START; }
	}
	own = bq_own = 1;
	custom->intena = INTF_SETCLR | INTF_INTEN | INTF_PORTS | INTF_EXTER;
	return 1;
}

static void sys_on(void)
{
	if (!own) return;
	custom->intena = 0x7fff;
	(void)custom->dmaconr; while (custom->dmaconr & DMAF_BLTDONE) ;
	if (ctimer > 0) ciab->ciacrb &= ~CIACRBF_START; else if (!ctimer) ciab->ciacra &= ~CIACRAF_START;
	own = bq_own = 0;
	vec[0x68 / 4] = old2; vec[0x78 / 4] = old6;
	custom->cop1lc = (ULONG)GfxBase->copinit;
	custom->dmacon = DMAF_ALL & ~DMAF_AUDIO;
	custom->dmacon = DMAF_SETCLR | (s_dmacon & DMAF_ALL & ~DMAF_AUDIO);
	custom->adkcon = 0x7fff; custom->adkcon = INTF_SETCLR | s_adkcon;
	custom->intreq = 0x7fff; custom->intreq = INTF_SETCLR | s_intreq;
	custom->intena = INTF_SETCLR | s_intena;
	Permit();
	if (lostA) SetICR(ciaares, CIAICRF_SETCLR | lostA);     /* timers and the rest the OS's handlers missed */
	if (lostB) SetICR(ciares, CIAICRF_SETCLR | lostB);
	LoadView(oldview); WaitTOF(); WaitTOF();
	RethinkDisplay();
	DisownBlitter();
	if (ctimer >= 0) RemICRVector(ciares, ctimer ? CIAICRB_TB : CIAICRB_TA, &clkint);
	ctimer = -1;
}

static ULONG eclock(void)
{
	struct EClockVal v;
	if (own) return ctimer >= 0 ? cclock() : 0;
	if (!TimerBase) return 0;
	ph[4] = ReadEClock(&v);                 /* ticks a second */
	return v.ev_lo;
}
static void parts(long frames)                  /* STATS without FPU: ms a frame in each part of the scene */
{
	static const char *const name[17] = { "sky", "space", "lights", "camera+place", "seaside+maps", "outlines+grid", "polder",
		"mills+cities", "figures", "links", "pings", "nodes", "words", "palette", "plot", "bench total", "labels" };
	LONG a[3];
	int i;
	if (!TimerBase || !frames) return;
	for (i = 0; i < 17; i++) {
		a[0] = (LONG)name[i]; a[1] = sc_t[i] / frames * 100 / (ph[4] / 100); a[2] = a[1] % 10; a[1] /= 10;
		VPrintf((STRPTR)"  %-14s %3ld.%ld ms\n", a);
	}
}

static const char *run(int hires, int stats, int from, int nofpu, int useaga, int loop, int bench, int show4, int osaga)
{
	static struct RastPort rp;
	static UWORD frames[DEMO_TICKS / PATTERN_TICKS];
	static ULONG cpu[DEMO_TICKS / PATTERN_TICKS], bt[DEMO_TICKS / PATTERN_TICKS];      /* the blitter path: E clock ticks */
	static ULONG pp[DEMO_TICKS / PATTERN_TICKS][17], s0[17];       /* STATS without FPU: the parts per pattern */
	ULONG c0 = 0;
	struct TagItem mt[] = {
		{ TAG_P96(3), 0 }, { TAG_P96(4), 0 }, { TAG_P96(5), 8 },        /* width, height, depth */
		{ TAG_P96(1), 1UL << 1 }, { TAG_DONE, 0 } };                    /* RGBFB_CLUT only */
	ULONG id = INVALID_ID, smp, t0, t1;
	long last = -1, now = 0, drawn = 0, i;
	int b = 0;

	/* the FPU copy is 68040 code: a 68881 or 68882 lacks fsadd and friends. Their own copy has fintrz,
	   which a 68040 or 68060 must not run. 1: 68040 copy, 2: 68881 copy, 0: without FPU */
	UWORD af = SysBase->AttnFlags;
	int fpu = nofpu ? 0 : (af & (AFF_68040 | AFF_FPU40)) == (AFF_68040 | AFF_FPU40) ? 1 :
		  af & AFF_68881 && !(af & (AFF_68040 | 1 << 7)) ? 2 : 0;      /* bit 7: AFF_68060 */

	if (!(SysBase->AttnFlags & AFF_68020)) return "Mesh needs a 68020 or better.";
	W = hires ? 1280 : 640; H = hires ? 720 : 480;
	mt[0].ti_Data = W; mt[1].ti_Data = H;
	if (!useaga && (P96Base = OpenLibrary((STRPTR)"Picasso96API.library", 2))) id = p96BestModeIDTagList(mt);
	if (id == (ULONG)INVALID_ID) {          /* the chipset: lores, flicker free on any monitor */
		if (!(GfxBase->ChipRevBits0 & GFXF_AA_ALICE) && GfxBase->LibNode.lib_Version >= 39)
			SetChipRev(SETCHIPREV_BEST);    /* booted from the floppy, without SetPatch: the chips as ECS */
		if (!(GfxBase->ChipRevBits0 & GFXF_AA_ALICE)) return "Mesh needs Picasso96 or AGA.";
		aga = 1; id = LORES_KEY;
		W = 320; H = GfxBase->DisplayFlags & PAL ? 256 : 200;
		bl = !fpu;
		if (!bl) for (i = 0; i < 3; i++) if (!(was[i] = AllocVec(W * H / 32, MEMF_ANY | MEMF_CLEAR))) return "Not enough memory.";
	}

	smp = module_end - module;
	if (!(chipmod = AllocMem(smp, MEMF_CHIP))) return "Not enough chip RAM for the music.";
	CopyMem((APTR)module, chipmod, smp);
	if (!mod_init(chipmod, smp)) return "Bad module.";
	for (i = 0; i < (bench && !show4 ? DEMO_TICKS : bench ? 0 : from * PATTERN_TICKS) && i < DEMO_TICKS; i++) mod_tick();   /* BENCH: as after the end */
	if (!bl) {                              /* the chunky buffer: not on the blitter path */
		if (!(fbmem = AllocVec((long)W * H + 16, MEMF_ANY | MEMF_CLEAR)) ||
		    !(cell = AllocVec((long)W * H / 16, MEMF_ANY | MEMF_CLEAR))) return "Not enough memory.";
		fb = (u8 *)(((ULONG)fbmem + 15) & ~15UL);
	}
	blank = AllocVec(12, MEMF_CHIP | MEMF_CLEAR);
	if (fpu == 1) { gfx_init(); scene_init(); }
	else if (fpu) { f881_gfx_init(); f881_scene_init(); }
	else { soft_gfx_init(); soft_scene_init(); }

	if (bl) depth = LAYER_PLANES;
	lut[0] = 1UL << depth << 16;
	scr = OpenScreenTags(NULL, SA_DisplayID, id, SA_Width, W, SA_Height, H, SA_Depth, depth, SA_Type, CUSTOMSCREEN,
			     SA_Quiet, TRUE, SA_ShowTitle, FALSE, SA_Draggable, FALSE, SA_Colors32, (ULONG)lut,
			     SA_Title, (ULONG)"Mesh", TAG_DONE);
	if (!scr) return "Cannot open the screen.";
	palette();
	win = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)scr, WA_Left, 0, WA_Top, 0, WA_Width, W, WA_Height, H,
			     WA_Borderless, TRUE, WA_Backdrop, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_NoCareRefresh, TRUE,
			     WA_SimpleRefresh, TRUE, WA_IDCMP, IDCMP_VANILLAKEY | IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS, TAG_DONE);
	if (!win) return "Cannot open the window.";
	if (blank) SetPointer(win, blank, 1, 16, 0, 0);
	sb[0] = AllocScreenBuffer(scr, NULL, SB_SCREEN_BITMAP);
	sb[1] = AllocScreenBuffer(scr, NULL, 0);
	sb[2] = AllocScreenBuffer(scr, NULL, 0);
	if (!sb[0] || !sb[1] || !sb[2]) return "Not enough memory on the graphics card.";
	if (bl) {                               /* every buffer cleared once, all its planes */
		if (!bq_init()) return "No signal.";
		dl_keep = 1;
		for (i = 0; i < 3; i++) { by0[i] = 0; by1[i] = H - 1; bmask[i] = (1 << depth) - 1; }
	}
	InitRastPort(&rp);
	SetAPen(&rp, 0);
	for (i = 0; i < 3; i++) { rp.BitMap = sb[i]->sb_BitMap; RectFill(&rp, 0, 0, W - 1, H - 1); }

	me = FindTask(NULL);
	i = AllocSignal(-1);
	if (i < 0) return "No signal.";
	tickmask = 1UL << i;
	SetTaskPri(me, 5);
	if (stats && !OpenDevice((STRPTR)TIMERNAME, UNIT_ECLOCK, &treq.tr_node, 0)) TimerBase = treq.tr_node.io_Device;
	if (TimerBase && !fpu) { sc_clock = eclock; eclock(); }
#ifdef PROF
	osaga = 1;                              /* the sampler takes CIA-B timer B through the OS */
#endif
	if (!bench && !music_start()) return "Both CIA-B timers are in use.";
	if (aga && !osaga) sys_off(stats || bench);      /* 0: the OS-friendly path */
	if (bench) {                            /* 12 fixed frames, the music stopped: the time in 20 ms ticks */
		struct DateStamp d0, d1;
		LONG r[2], mt = 0, took;
		DateStamp(&d0);
#ifdef PROF
		prof_start();
#endif
		t0 = eclock();
		for (i = 0; i < 12; i++) {
			long t = 300 + i * 790;
			if (show4) while (mt <= t) { mod_tick(); mt++; }    /* SHOW: the music as the PC has it at that tick */
			if (fpu == 1) scene_draw(t); else if (fpu) f881_scene_draw(t); else soft_scene_draw(t);
			if (bl) {
#ifdef BENCHWAIT
				ULONG w0 = eclock();
#endif
				b = b == 2 ? 0 : b + 1; blitter(b);
#ifdef BENCHWAIT
				bq_wait();      /* the list drawn before the next scene: no blitter interrupts in its parts */
				sc_t[17] += eclock() - w0;
#endif
			}
			else if (aga) { planar(sb[0]->sb_BitMap, was[0]); if (own) show(0, pal); }
			else blit(sb[0]->sb_BitMap);
			palette();
			if (show4) {                    /* each frame 4 s on the screen, for screenshots */
				if (bl) { bq_wait(); if (own) show(b, lpal[blist]); else { while (!ChangeScreenBuffer(scr, sb[b])) WaitTOF(); palette_of(lpal[blist]); } }
				if (own) { ULONG s = eclock(); while (eclock() - s < 4 * ph[4]) ; }
				else Delay(200);
			}
		}
		if (bl) { bq_wait(); if (own) show(b, lpal[blist]); else { while (!ChangeScreenBuffer(scr, sb[b])) WaitTOF(); palette_of(lpal[blist]); } }
		sc_t[15] = eclock() - t0;
		took = own;
		sys_on();
#ifdef PROF
		prof_stop();
#endif
		DateStamp(&d1);
		r[0] = took ? (LONG)(sc_t[15] * 50 / ph[4]) : ((d1.ds_Days - d0.ds_Days) * 1440 + d1.ds_Minute - d0.ds_Minute) * 3000 + d1.ds_Tick - d0.ds_Tick; r[1] = fpu;
		VPrintf((STRPTR)"bench: 12 frames in %ld/50 s (fpu %ld)\n", r);
		parts(12);
#ifdef BENCHWAIT
		if (TimerBase) {                        /* blitter() with the wait, and the lists in it: ms a frame */
			LONG a[4];
			a[0] = sc_t[17] / 12 * 100 / (ph[4] / 100); a[2] = bq_sum / 12 * 100 / (ph[4] / 100);
			a[1] = a[0] % 10; a[0] /= 10; a[3] = a[2] % 10; a[2] /= 10;
			VPrintf((STRPTR)"  blitter()+wait %ld.%ld ms, lists %ld.%ld ms\n", a);
		}
#endif
		return 0;
	}

	for (;;) {
		struct IntuiMessage *m;
		int quit = 0;
		if (own) {                              /* no signals: the keys and the mouse from our handler and the ports */
			while ((now = mod_ticks) == last && !(quit = quitkey)) ;
			quit |= quitkey;
		} else {
		while ((now = mod_ticks) == last)
			if (Wait(tickmask | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) quit = 1;
		if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) quit = 1;     /* a slow frame never waits above */
		}
		while ((m = (struct IntuiMessage *)GetMsg(win->UserPort))) {
			if ((m->Class == IDCMP_VANILLAKEY && m->Code == 27) || (m->Class == IDCMP_RAWKEY && m->Code == 0x59) ||  /* ESC, F10 */
			    (m->Class == IDCMP_MOUSEBUTTONS && !(m->Code & IECODE_UP_PREFIX))) quit = 1;
			ReplyMsg((struct Message *)m);
		}
		if (quit) break;
		if (now >= DEMO_TICKS) {
			if (!loop) break;
			if (bl) bq_wait();
			Disable(); mod_init(chipmod, smp); Enable();    /* the music from the top; the scene follows its ticks */
			last = -1;
			continue;
		}
		last = now;
		b = b == 2 ? 0 : b + 1;                 /* the card cleared this one a frame ago */
		t0 = eclock();
		if (fpu == 1) scene_draw(now); else if (fpu) f881_scene_draw(now); else soft_scene_draw(now);
		if (!fpu && stats) for (i = 0; i < 17; i++) { pp[now / PATTERN_TICKS][i] += sc_t[i] - s0[i]; s0[i] = sc_t[i]; }
		t1 = eclock(); ph[0] += t1 - t0; t0 = t1;
		if (bl) {
			blitter(b);
			t1 = eclock(); ph[1] += t1 - t0;
			cpu[now / PATTERN_TICKS] += ph[0] - c0 + (t1 - t0); c0 = ph[0];     /* the scene and blitter(): its passes over the list, the palettes, any wait */
			t0 = t1;
			bt[now / PATTERN_TICKS] += bq_time();       /* the list before: near enough per pattern */
		} else {
			if (aga) planar(sb[b]->sb_BitMap, was[b]); else blit(sb[b]->sb_BitMap);
			t1 = eclock(); ph[1] += t1 - t0; t0 = t1;
			palette();
			t1 = eclock(); ph[2] += t1 - t0; t0 = t1;
			if (own) show(b, pal);
			else while (!ChangeScreenBuffer(scr, sb[b])) WaitTOF();
		}
		if (!aga) {
			rp.BitMap = sb[b == 2 ? 0 : b + 1]->sb_BitMap;
			RectFill(&rp, 0, 0, W - 1, H - 1);
		}
		ph[3] += eclock() - t0;
		frames[now / PATTERN_TICKS]++; drawn++;
	}
	sys_on();
	music_stop();
	if (stats && drawn) {
		LONG a[4];
		for (i = from; i <= last / PATTERN_TICKS; i++) {
			long t = (i + 1) * PATTERN_TICKS > last ? last + 1 - i * PATTERN_TICKS : PATTERN_TICKS;
			a[0] = i; a[1] = frames[i] * 50L / t; a[2] = frames[i] * 500L / t % 10;
			VPrintf((STRPTR)"pattern %2ld: %2ld.%ld frames a second\n", a);
			if (bl && TimerBase && frames[i]) {  /* CPU and blitter ms a frame, and the estimate at 50 MHz: the CPU's part x 28/50, the blitter's as is */
				ULONG k = ph[4] / 1000 * frames[i], c = cpu[i] / k, d = bt[i] / k, e = c * 28 / 50 > d ? c * 28 / 50 : d;
				a[0] = c; a[1] = d; a[2] = e ? 10000 / e : 0; a[3] = a[2] % 10; a[2] /= 10;
				VPrintf((STRPTR)"            cpu %ld ms, blitter %ld ms: at 50 MHz %ld.%ld frames a second\n", a);
				if (!fpu) {                     /* ms a frame in each part, in parts()'s order */
					PutStr((STRPTR)"            parts");
					for (c = 0; c < 17; c++) { a[0] = pp[i][c] / k; VPrintf((STRPTR)" %ld", a); }
					PutStr((STRPTR)"\n");
				}
			}
		}
		a[0] = drawn; a[1] = last + 1 - from * PATTERN_TICKS;
		VPrintf((STRPTR)"%ld frames in %ld ticks of 20 ms\n", a);
		PutStr((STRPTR)(fpu == 1 ? "68040 FPU\n" : fpu ? "68881/68882 FPU\n" : "without FPU\n"));
		if (TimerBase) {                        /* ms a frame */
			ULONG k = ph[4] / 1000 * drawn;
			for (i = 0; i < 4; i++) a[i] = ph[i] / k;
			VPrintf((STRPTR)"ms a frame: scene %ld, to the screen %ld, palette %ld, show and clear %ld\n", a);
			parts(drawn);
		}
	}
	return 0;
}

static void cleanup(void)
{
	int i;
	sys_on();                                       /* a no-op unless the OS is off */
	music_stop();                                   /* a no-op unless it runs */
	if (tickmask) { FreeSignal(__builtin_ctz(tickmask)); tickmask = 0; }   /* a Shell runs Mesh in its own process: give them back */
	bq_free();
	if (bl) bq_wait();                              /* the blitter is done with the planes before they go */
	if (scr && sb[0]) while (!ChangeScreenBuffer(scr, sb[0])) WaitTOF();
	for (i = 2; i >= 0; i--) if (sb[i]) FreeScreenBuffer(scr, sb[i]);
	if (win) CloseWindow(win);
	if (scr) CloseScreen(scr);
	if (chipmod) FreeMem(chipmod, module_end - module);
	if (blank) FreeVec(blank);
	for (i = 0; i < 3; i++) if (was[i]) FreeVec(was[i]);
	for (i = 0; i < 3; i++) if (cl[i]) { FreeMem(cl[i], clsize); cl[i] = 0; }
	if (cell) FreeVec(cell);
	if (fbmem) FreeVec(fbmem);
	if (P96Base) CloseLibrary(P96Base);
	if (TimerBase) CloseDevice(&treq.tr_node);
}

int go(void)
{
	struct Process *pr;
	struct Message *wb = 0;
	struct RDArgs *ra = 0;
	LONG arg[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	const char *err = 0;
	int rc = 20;

	SysBase = *(struct ExecBase *volatile *)4;
	pr = (struct Process *)FindTask(NULL);
	if (!pr->pr_CLI) { WaitPort(&pr->pr_MsgPort); wb = GetMsg(&pr->pr_MsgPort); }
	DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 39);
	IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR)"intuition.library", 39);
	GfxBase = (struct GfxBase *)OpenLibrary((STRPTR)"graphics.library", 39);
	if (DOSBase && IntuitionBase && GfxBase) {
		if (!wb && !(ra = ReadArgs((STRPTR)"HIRES/S,STATS/S,FROM/N,NOFPU/S,AGA/S,LOOP/S,BENCH/S,SHOW/S,OSAGA/S,LOWDETAIL/S", arg, NULL))) PrintFault(IoErr(), (STRPTR)"Mesh");
		else {
			BYTE pri = pr->pr_Task.tc_Node.ln_Pri;
			sc_lod = arg[9] != 0;
			err = run(arg[0], arg[1] && !wb, arg[2] ? *(LONG *)arg[2] : 0, arg[3], arg[4], arg[5], arg[6] && !wb, arg[7] && !wb, arg[8]);
			cleanup();
			SetTaskPri((struct Task *)pr, pri);
			rc = err ? 10 : 0;
			if (err && !wb) { PutStr((STRPTR)err); PutStr((STRPTR)"\n"); }
			if (err && wb) {
				struct EasyStruct es = { sizeof es, 0, (STRPTR)"Mesh", (STRPTR)err, (STRPTR)"OK" };
				EasyRequestArgs(NULL, &es, NULL, NULL);
			}
		}
		if (ra) FreeArgs(ra);
	}
	if (GfxBase) CloseLibrary((struct Library *)GfxBase);
	if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
	if (DOSBase) CloseLibrary((struct Library *)DOSBase);
	if (wb) { Forbid(); ReplyMsg(wb); }
	return rc;
}

__attribute__((used, section(".text.unlikely"))) int _start(void) { return go(); }
