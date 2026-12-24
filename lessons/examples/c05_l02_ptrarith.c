/*
 * c05.l02.ptrarith - nil checks, in-array pointer arithmetic, and tagged mallocz.
 */
#include <u.h>
#include <libc.h>

static int
sum_span(int *a, long n, long *sum)
{
	int *p, *end;
	long total;

	if(a == nil || sum == nil || n <= 0){
		werrstr("sum_span: nil array or nonpositive length");
		return -1;
	}
	if(n > 1000000){
		werrstr("sum_span: length %ld is out of range", n);
		return -1;
	}
	end = a + n;		/* one past the last element is valid to form */
	total = 0;
	for(p = a; p < end; p++)
		total += *p;
	*sum = total;
	return 0;
}

void
main(void)
{
	int *v, *mid;
	long i, n, sum;

	n = 6;
	if((ulong)n > ((ulong)-1) / sizeof *v)
		sysfatal("element count overflows");
	v = mallocz(n * sizeof *v, 1);
	if(v == nil)
		sysfatal("mallocz: %r");
	setmalloctag(v, getcallerpc(&v));

	for(i = 0; i < n; i++)
		v[i] = (int)(i + 1) * 10;
	if(sum_span(v, n, &sum) < 0)
		sysfatal("sum_span: %r");
	print("sum=%ld zeroed-before-fill=uncertain-now-filled\n", sum);

	if(sum_span(nil, n, &sum) < 0)
		print("nil array rejected: %r\n");
	if(sum_span(v, 0, &sum) < 0)
		print("zero length rejected: %r\n");

	mid = v + 3;		/* still inside the same allocation */
	print("mid[0]=%d mid[-1]=%d index=%d\n", mid[0], mid[-1], (int)(mid - v));

	free(v);
	v = nil;
	print("after free: pointer-is-nil=%d\n", v == nil);
	exits(nil);
}
