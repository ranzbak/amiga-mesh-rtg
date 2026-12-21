#define PATTERN_TICKS 384               /* 64 rows x 6 ticks: 7.68 s */
#define DEMO_TICKS (25 * PATTERN_TICKS)
extern unsigned char pal[768];          /* RGB, filled by scene_draw */
void scene_init(void);                  /* after gfx_init */
void scene_draw(long ticks);            /* draws into fb, which must be black */
