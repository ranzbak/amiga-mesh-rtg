/* shared by tools/precalc.c and tools/pre_test.c: which outline tables a frame draws, and where */
#include "../src/map.h"
static const short *const pv_map[3] = { map_nl, map_europe, map_world };
static int pv_drawn(int t, float alt)          /* scene_draw()'s outline levels over 0 (coast, river: map, alt < 130) */
{
	return t == 0 ? alt > 60 && alt < 2600 : t == 1 ? alt > 350 && alt < 8000 : t == 2 ? alt > 4000 : alt < 130;
}
static inline int pv_band(float alt) { int b = 0; while (b < PRE_NB - 1 && alt >= 2 << b) b++; return b; }
/* the polylines of table t over the full point list: start and length of each */
static int pv_lines(int t, int *start, int *len)
{
	int k = 0, n, i = 0;
	const short *m;
	if (t >= 3) { int c; pre_geo(t + 2, &c); start[0] = 0; len[0] = c; return 1; }
	for (m = pv_map[t]; (n = *m); m += 1 + 2 * n) { start[k] = i; len[k++] = n; i += n; }
	return k;
}
