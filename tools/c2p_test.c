/* src/c2p.h against the plain bit-by-bit conversion */
#include <stdio.h>
#include <stdint.h>
#include "../src/c2p.h"

int main(void)
{
	uint32_t x = 2463534242u;
	int n, i, p, bad = 0;
	for (n = 0; n < 100000; n++) {
		unsigned char c[32];
		unsigned int d[8];
		for (i = 0; i < 32; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; c[i] = n < 256 ? (i ? 0 : n) : x; }
		for (i = 0; i < 8; i++)                 /* big endian, as the 68k reads it */
			d[i] = (unsigned)c[4 * i] << 24 | c[4 * i + 1] << 16 | c[4 * i + 2] << 8 | c[4 * i + 3];
		c2p32(d);
		for (i = 0; i < 8; i++) {
			uint32_t want = 0;
			for (p = 0; p < 32; p++) want |= (uint32_t)(c[p] >> c2p_plane[i] & 1) << (31 - p);
			if ((uint32_t)d[i] != want && bad++ < 5) printf("long %d: %08x, want %08x\n", i, (unsigned)d[i], want);
		}
	}
	printf(bad ? "c2p: %d FAILED\n" : "c2p: ok\n", bad);
	return !!bad;
}
