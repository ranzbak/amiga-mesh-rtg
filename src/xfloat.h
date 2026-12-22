/* The number of the copy without FPU (C++, -DSOFT): a float kept apart in two ints, value = m * 2^e
 * with 2^29 <= |m| < 2^30 (zero: m == 0). Nothing to pack or unpack, no rounding modes and no
 * call: an add is a shift and a bfffo, a multiply one muls.l. The world runs from metres to
 * 67000 km of fog, too wide for one fixed point format; this keeps float's range with 26 to 30 bits. */
#ifndef XFLOAT_H
#define XFLOAT_H

#define XI __attribute__((always_inline))      /* small enough to inline everywhere; operator+ is not */
struct xfloat {
	int m, e;
	constexpr xfloat() : m(0), e(0) {}
	constexpr xfloat(int i) : xfloat(mk(i, 0)) {}
	constexpr xfloat(unsigned u) : xfloat(u >> 30 ? mk((int)(u >> 2), 2) : mk((int)u, 0)) {}
	constexpr xfloat(long l) : xfloat(l == (int)l ? mk((int)l, 0) : mk((int)(l >> 16), 16)) {}      /* long is 64 bit on the PC */
	constexpr xfloat(unsigned long l) : xfloat((long)l) {}
	XI constexpr xfloat(float f) : xfloat(bits(__builtin_bit_cast(unsigned, f))) {}
	constexpr xfloat(double d) : xfloat((float)d) {}                    /* constants only: at run time a call */

	XI static constexpr xfloat raw(int m, int e) { xfloat x = 0; x.m = m; x.e = e; return x; }
	XI static constexpr xfloat mk(int v, int e)       /* any v: normalised */
	{
		if (!v) { xfloat z{}; z.m = z.e = 0; return z; }
		unsigned u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
		int n = __builtin_clz(u) - 2;
		u = n >= 0 ? u << n : u >> -n;
		xfloat x{}; x.m = v < 0 ? -(int)u : (int)u; x.e = e - n; return x;
	}
	XI static constexpr xfloat bits(unsigned b)
	{
		int x = b >> 23 & 255, m = (int)((b & 0x7fffff) | 0x800000) << 6;
		return x ? mk(b >> 31 ? -m : m, x - 156) : mk(0, 0);
	}

	explicit constexpr operator bool() const { return m; }
	XI explicit constexpr operator int() const      /* toward zero, as C */
	{
		if (e >= 0) return e > 1 ? (m < 0 ? (int)0x80000000 : 0x7fffffff) : m << e;
		if (e < -31) return 0;
		return m < 0 ? -(-m >> -e) : m >> -e;
	}

	XI friend constexpr xfloat operator-(xfloat a) { a.m = -a.m; return a; }
	friend constexpr xfloat operator+(xfloat a) { return a; }
	XI friend constexpr xfloat operator+(xfloat a, xfloat b)
	{
		if (!b.m) return a;
		if (!a.m) return b;
		int d = a.e - b.e;
		if (d < 0) { xfloat t = a; a = b; b = t; d = -d; }
		return d > 30 ? a : mk(a.m + (b.m >> d), a.e);
	}
	friend constexpr xfloat operator-(xfloat a, xfloat b) { return a + -b; }
	/* 2^58 <= |a.m * b.m| < 2^60: the high long needs a shift of 2 or 3, no bfffo. A negative
	   result may come out as m = -2^30; nothing minds. */
	XI friend constexpr xfloat operator*(xfloat a, xfloat b)
	{
		long long p = (long long)a.m * b.m;    /* muls.l, 64 bit: the high long is enough */
		int h = (int)(p >> 32), n;
		if (!h) return 0;
		n = (h ^ (h >> 31)) & 0x08000000 ? 2 : 3;
		return raw(h << n, a.e + b.e + 32 - n);
	}
	friend constexpr xfloat operator/(xfloat a, xfloat b)
	{
		if (__builtin_constant_p(b.m) && __builtin_constant_p(b.e) && b.m)    /* by a constant: times its inverse */
			return a * mk((int)((1LL << 59) / b.m), -59 - b.e);
		if (!b.m) return raw(a.m < 0 ? -(1 << 29) : 1 << 29, 1000);       /* "infinity", not a trap */
		return mk(div29(a.m, b.m), a.e - b.e - 29);
	}
	/* (a << 29) / b: |a|, |b| < 2^30, so the quotient fits */
	static constexpr int div29(int a, int b)
	{
#ifdef __m68k__
		if (!__builtin_is_constant_evaluated()) {
			int hi = a >> 3, lo = (int)((unsigned)a << 29);
			__asm__("divs.l %2,%0:%1" : "+d"(hi), "+d"(lo) : "d"(b) : "cc");
			return lo;
		}
#endif
		return (int)(((long long)a << 29) / b);
	}

	XI friend constexpr bool operator<(xfloat a, xfloat b)
	{
		if (!a.m || !b.m || (a.m ^ b.m) < 0) return a.m < b.m;    /* a zero or the signs decide */
		if (a.e != b.e) return (a.e < b.e) != (a.m < 0);
		return a.m < b.m;
	}
	friend constexpr bool operator>(xfloat a, xfloat b) { return b < a; }
	friend constexpr bool operator<=(xfloat a, xfloat b) { return !(b < a); }
	friend constexpr bool operator>=(xfloat a, xfloat b) { return !(a < b); }
	friend constexpr bool operator==(xfloat a, xfloat b) { return a.m == b.m && (a.e == b.e || !a.m); }
	friend constexpr bool operator!=(xfloat a, xfloat b) { return !(a == b); }

	xfloat &operator+=(xfloat b) { return *this = *this + b; }
	xfloat &operator-=(xfloat b) { return *this = *this - b; }
	xfloat &operator*=(xfloat b) { return *this = *this * b; }
	xfloat &operator/=(xfloat b) { return *this = *this / b; }
	xfloat &operator++() { return *this = *this + 1; }
	xfloat operator++(int) { xfloat o = *this; *this = *this + 1; return o; }
};

/* to the nearest int, halves up */
XI static inline int ftoi(xfloat x)
{
	if (x.e >= 0) return (int)x;
	if (x.e < -31) return 0;
	return ((x.m >> (-x.e - 1)) + 1) >> 1;
}
static inline xfloat fabsr(xfloat x) { if (x.m < 0) x.m = -x.m; return x; }

/* The square root: a guess from a table by the top bits, then one Newton step. */
extern unsigned xf_sqrt0[768];                  /* sqrt(u << 30) for u = (i + 256.5) << 21, from xf_init() */
void xf_init(void);
static inline unsigned xf_divu(unsigned hi, unsigned lo, unsigned d)       /* (hi:lo) / d, < 2^32 */
{
#ifdef __m68k__
	__asm__("divu.l %2,%0:%1" : "+d"(hi), "+d"(lo) : "d"(d) : "cc");
	return lo;
#else
	return (unsigned)((((unsigned long long)hi << 32) | lo) / d);
#endif
}
static inline xfloat sqrtr(xfloat x)
{
	if (x.m <= 0) return 0;
	unsigned u = x.m;
	int e = x.e;
	if (e & 1) { u <<= 1; e--; }                /* u in [2^29, 2^31) */
	unsigned y = xf_sqrt0[(u >> 21) - 256];
	y = (y + xf_divu(u >> 2, u << 30, y)) >> 1;
	return xfloat::mk((int)y, (e >> 1) - 15);
}

static inline int fixs(xfloat v, int s) { if (!v.m) return 0; v.e += s; return ftoi(v); }    /* v * 2^s, rounded; it must fit */
#endif
