/* the ProTracker effects mesh.mod uses: 1 2 A C E9 EC F(speed) */
typedef struct {
	const signed char *ptr, *lptr;  /* the note, then its loop */
	unsigned short len, llen;       /* in words, as Paula wants them */
	unsigned short per;
	unsigned char vol, trig;        /* trig: start ptr/len in this tick */
	unsigned char ins, eff, par;
} Chan;
extern Chan mod_ch[4];
#ifndef SHARED                          /* used by the copy without FPU too: the LTO must keep it global */
#define SHARED __attribute__((externally_visible))
#endif
extern SHARED volatile long mod_ticks;         /* 50 a second, runs on after the end */
extern SHARED volatile long mod_hit[32];       /* the tick of the last start of a sample */
extern SHARED volatile unsigned char mod_hitvol[32];
int  mod_init(const unsigned char *mod, unsigned long size); /* 0: not a module we can play */
void mod_tick(void);
