/*
 * c07.l02.hygiene - parenthesized macros, enum constants, nelem, and functions.
 */
#include <u.h>
#include <libc.h>

#define BAD_SQUARE(x) x * x
#define GOOD_SQUARE(x) ((x) * (x))
#define BAD_LIMIT 2 + 3

enum {
	NItems = 5,
	Limit = 2 + 3
};

static long
square(long x)
{
	return x * x;
}

static int
imin(int a, int b)
{
	return a < b ? a : b;
}

static int
imax(int a, int b)
{
	return a > b ? a : b;
}

static int
clamp(int x, int lo, int hi)
{
	if(lo > hi)
		return x;
	if(x < lo)
		return lo;
	if(x > hi)
		return hi;
	return x;
}

void
main(void)
{
	int a[NItems];
	int i, lo, hi;

	print("BAD_SQUARE(2+1)=%d GOOD_SQUARE(2+1)=%d square(2+1)=%ld\n",
		BAD_SQUARE(2 + 1), GOOD_SQUARE(2 + 1), square(2 + 1));
	print("BAD_LIMIT*2=%d enum Limit*2=%d\n", BAD_LIMIT * 2, Limit * 2);
	print("nelem(a)=%d sizeof-ratio=%d\n",
		(int)nelem(a), (int)(sizeof a / sizeof a[0]));

	for(i = 0; i < nelem(a); i++)
		a[i] = (i + 1) * 3;
	print("imin(9,4)=%d imax(9,4)=%d clamp(12,0,10)=%d clamp(-2,0,10)=%d\n",
		imin(9, 4), imax(9, 4), clamp(12, 0, 10), clamp(-2, 0, 10));

	lo = imin(a[0], a[NItems - 1]);
	hi = imax(a[0], a[NItems - 1]);
	print("range [%d,%d] from array of %d elements\n", lo, hi, (int)nelem(a));
	exits(nil);
}
