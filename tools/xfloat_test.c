/* src/xfloat.h against double: random operands over a wide range, the error of each operator within
 * its bound. Built as C++ with src/gfx.c (for xf_init), see tools/test.sh. */
#include <stdio.h>
#include <math.h>
#include "../src/gfx.h"

static unsigned rnd(void) { static unsigned x = 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }
static float val(void)                          /* sign, 24 bits and an exponent from 2^-24 to 2^24 */
{
	float f = ldexpf((float)((rnd() & 0xffffff) | 0x800000), (int)(rnd() % 49) - 48);
	return rnd() & 1 ? -f : f;
}
static double d(xfloat x) { return ldexp(x.m, x.e); }

static int bad;
static void check(const char *op, double got, double want, double bound)
{
	if (!(fabs(got - want) <= bound) && bad++ < 10) printf("%s: %.9g, want %.9g (bound %.3g)\n", op, got, want, bound);
}

int main(void)
{
	const double k = ldexp(1, -27);             /* 26 to 30 bits of mantissa: 2^-27 of the larger operand */
	const double ks = ldexp(1, -20);            /* the square root: a table of 768 and one Newton step */
	int n;
	xf_init();
	for (n = 0; n < 1000000; n++) {
		float fa = n % 97 ? val() : 0, fb = n % 89 ? val() : 0;
		xfloat a = fa, b = fb;
		double da = fa, db = fb, big = fmax(fabs(da), fabs(db));
		check("float to xfloat", d(a), da, 0);
		check("+", d(a + b), da + db, k * big);
		check("-", d(a - b), da - db, k * big);
		check("*", d(a * b), da * db, 2 * k * fabs(da * db));      /* the high long: 27 bits or more */
		if (fb != 0) check("/", d(a / b), da / db, k * fabs(da / db));
		check("sqrt", d(sqrtr(fabsr(a))), sqrt(fabs(da)), ks * sqrt(fabs(da)));
		if (da != db) check("<", a < b, da < db, 0);
		check("==", a == b, da == db, 0);
		if (fabs(da) < 1e9) {
			check("(int)", (int)a, trunc(da), 0);
			check("ftoi", ftoi(a), floor(da + .5), 0);
		}
		{
			int i = (int)(rnd() >> (rnd() & 31)) * (rnd() & 1 ? 1 : -1);
			check("int to xfloat", d(xfloat(i)), i, k * fabs((double)i));
		}
	}
	printf(bad ? "xfloat: %d FAILED\n" : "xfloat: ok\n", bad);
	return !!bad;
}
