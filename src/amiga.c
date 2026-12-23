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
		Signal(me, tickmask);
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
static int aga;                                 /* no Picasso96: 8 bitplanes */
static u8 *was[3];                              /* AGA: a 32 pixel block of this buffer is not black */

static void palette_of(const u8 *p)
{
	static u8 last[768];                    /* what the screen has */
	int i;
	for (i = 0; i < 768 && p[i] == last[i]; i++) ;
	if (i == 768) return;
	lut[0] = 256L << 16;
	for (i = 0; i < 768; i++) lut[1 + i] = (last[i] = p[i]) * 0x01010101UL;
	LoadRGB32(&scr->ViewPort, lut);
}

static int bl;                                  /* AGA without FPU: the blitter draws the list into the planes */
static u8 lpal[2][768];                         /* the layers' palette of each list */
static void palette(void) { if (!bl) palette_of(pal); }

/* the blitter path: show the buffer of the last list (its palette with it), queue this list into buffer b */
static int bshow = -1, blist, by0[3], by1[3], bmask[3];
static void blitter(int b)
{
	int u[3];
	bq_wait();
	if (bshow >= 0) {
		while (!ChangeScreenBuffer(scr, sb[bshow])) WaitTOF();
		palette_of(lpal[blist]);
	}
	layer_palette(pal, lpal[dl_cur]);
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

/* STATS: E clock ticks spent in scene, copy, palette and show; 0 without timer.device */
static ULONG ph[5];
static ULONG eclock(void)
{
	struct EClockVal v;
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

static const char *run(int hires, int stats, int from, int nofpu, int useaga, int loop, int bench, int show)
{
	static struct RastPort rp;
	static UWORD frames[DEMO_TICKS / PATTERN_TICKS];
	static ULONG cpu[DEMO_TICKS / PATTERN_TICKS], bt[DEMO_TICKS / PATTERN_TICKS];      /* the blitter path: E clock ticks */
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
	for (i = 0; i < (bench && !show ? DEMO_TICKS : bench ? 0 : from * PATTERN_TICKS) && i < DEMO_TICKS; i++) mod_tick();   /* BENCH: as after the end */
	if (!bl) {                              /* the chunky buffer: not on the blitter path */
		if (!(fbmem = AllocVec((long)W * H + 16, MEMF_ANY | MEMF_CLEAR)) ||
		    !(cell = AllocVec((long)W * H / 16, MEMF_ANY | MEMF_CLEAR))) return "Not enough memory.";
		fb = (u8 *)(((ULONG)fbmem + 15) & ~15UL);
	}
	blank = AllocVec(12, MEMF_CHIP | MEMF_CLEAR);
	if (fpu == 1) { gfx_init(); scene_init(); }
	else if (fpu) { f881_gfx_init(); f881_scene_init(); }
	else { soft_gfx_init(); soft_scene_init(); }

	lut[0] = 256L << 16;
	scr = OpenScreenTags(NULL, SA_DisplayID, id, SA_Width, W, SA_Height, H, SA_Depth, 8, SA_Type, CUSTOMSCREEN,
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
		for (i = 0; i < 3; i++) { by0[i] = 0; by1[i] = H - 1; bmask[i] = 255; }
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
	if (bench) {                            /* 12 fixed frames, the music stopped: the time in 20 ms ticks */
		struct DateStamp d0, d1;
		LONG r[2], mt = 0;
		DateStamp(&d0);
#ifdef PROF
		prof_start();
#endif
		t0 = eclock();
		for (i = 0; i < 12; i++) {
			long t = 300 + i * 790;
			if (show) while (mt <= t) { mod_tick(); mt++; }    /* SHOW: the music as the PC has it at that tick */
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
			else if (aga) planar(sb[0]->sb_BitMap, was[0]); else blit(sb[0]->sb_BitMap);
			palette();
			if (show) {                     /* each frame 4 s on the screen, for screenshots */
				if (bl) { bq_wait(); while (!ChangeScreenBuffer(scr, sb[b])) WaitTOF(); palette_of(lpal[blist]); }
				Delay(200);
			}
		}
		if (bl) { bq_wait(); while (!ChangeScreenBuffer(scr, sb[b])) WaitTOF(); palette_of(lpal[blist]); }
		sc_t[15] = eclock() - t0;
#ifdef PROF
		prof_stop();
#endif
		DateStamp(&d1);
		r[0] = ((d1.ds_Days - d0.ds_Days) * 1440 + d1.ds_Minute - d0.ds_Minute) * 3000 + d1.ds_Tick - d0.ds_Tick; r[1] = fpu;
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
	if (!music_start()) return "Both CIA-B timers are in use.";

	for (;;) {
		struct IntuiMessage *m;
		int quit = 0;
		while ((now = mod_ticks) == last)
			if (Wait(tickmask | SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) quit = 1;
		if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) quit = 1;     /* a slow frame never waits above */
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
			while (!ChangeScreenBuffer(scr, sb[b])) WaitTOF();
		}
		if (!aga) {
			rp.BitMap = sb[b == 2 ? 0 : b + 1]->sb_BitMap;
			RectFill(&rp, 0, 0, W - 1, H - 1);
		}
		ph[3] += eclock() - t0;
		frames[now / PATTERN_TICKS]++; drawn++;
	}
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
	music_stop();                                   /* a no-op unless it runs */
	if (bl) bq_wait();                              /* the blitter is done with the planes before they go */
	if (scr && sb[0]) while (!ChangeScreenBuffer(scr, sb[0])) WaitTOF();
	for (i = 2; i >= 0; i--) if (sb[i]) FreeScreenBuffer(scr, sb[i]);
	if (win) CloseWindow(win);
	if (scr) CloseScreen(scr);
	if (chipmod) FreeMem(chipmod, module_end - module);
	if (blank) FreeVec(blank);
	for (i = 0; i < 3; i++) if (was[i]) FreeVec(was[i]);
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
	LONG arg[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
	const char *err = 0;
	int rc = 20;

	SysBase = *(struct ExecBase *volatile *)4;
	pr = (struct Process *)FindTask(NULL);
	if (!pr->pr_CLI) { WaitPort(&pr->pr_MsgPort); wb = GetMsg(&pr->pr_MsgPort); }
	DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 39);
	IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR)"intuition.library", 39);
	GfxBase = (struct GfxBase *)OpenLibrary((STRPTR)"graphics.library", 39);
	if (DOSBase && IntuitionBase && GfxBase) {
		if (!wb && !(ra = ReadArgs((STRPTR)"HIRES/S,STATS/S,FROM/N,NOFPU/S,AGA/S,LOOP/S,BENCH/S,SHOW/S", arg, NULL))) PrintFault(IoErr(), (STRPTR)"Mesh");
		else {
			BYTE pri = pr->pr_Task.tc_Node.ln_Pri;
			err = run(arg[0], arg[1] && !wb, arg[2] ? *(LONG *)arg[2] : 0, arg[3], arg[4], arg[5], arg[6] && !wb, arg[7] && !wb);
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
