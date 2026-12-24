/*
 * c04.l01.samples - bounded aggregation over a fixed array using nelem.
 */
#include <u.h>
#include <libc.h>

static int
sum(const int *a, int n)
{
	int i, total;

	total = 0;
	for(i = 0; i < n; i++)
		total += a[i];
	return total;
}

void
main(void)
{
	int readings[] = { 4, 8, 15, 16, 23, 42 };
	int partial[8] = { [2] 7, [5] 11 };
	int i, n;

	n = nelem(readings);
	print("full array: %d values, sum %d, bytes %d\n",
		n, sum(readings, n), (int)sizeof readings);
	print("partial array: %d slots, %d bytes\n", nelem(partial), (int)sizeof partial);
	for(i = 0; i < nelem(partial); i++)
		print("  partial[%d] = %d\n", i, partial[i]);
	exits(nil);
}
