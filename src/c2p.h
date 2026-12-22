/* Chunky to planar: 32 pixels, four in each long as the 68k loads them, become
 * one long in each of 8 bitplanes. Five passes swap a bit of the long's index
 * with a bit inside the longs; afterwards long i belongs to plane c2p_plane[i]. */
static const unsigned char c2p_plane[8] = { 7, 3, 6, 2, 5, 1, 4, 0 };

#define C2P_MERGE(a, b, s, m) { unsigned int t_ = (((a) >> (s)) ^ (b)) & (m); (b) ^= t_; (a) ^= t_ << (s); }

static inline void c2p32(unsigned int *d)  /* unsigned int: 32 bits on the 68k and the PC */
{
	int i;
	for (i = 0; i < 4; i++) C2P_MERGE(d[i | 4], d[i], 16, 0x0000ffffU)
	for (i = 0; i < 4; i++) C2P_MERGE(d[i | 4], d[i], 2, 0x33333333U)
	for (i = 0; i < 8; i += i & 1 ? 3 : 1) C2P_MERGE(d[i | 2], d[i], 8, 0x00ff00ffU)    /* 0 1 4 5 */
	for (i = 0; i < 8; i += i & 1 ? 3 : 1) C2P_MERGE(d[i | 2], d[i], 1, 0x55555555U)
	for (i = 0; i < 8; i += 2) C2P_MERGE(d[i | 1], d[i], 4, 0x0f0f0f0fU)
}
