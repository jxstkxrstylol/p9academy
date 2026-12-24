/*
 * c05.l03.grow - growable vector with temporary realloc results and allocation tags.
 */
#include <u.h>
#include <libc.h>

typedef struct IntVec IntVec;
struct IntVec {
	int *data;
	long len;
	long cap;
	long max;
};

static void
vecinit(IntVec *v, long max)
{
	v->data = nil;
	v->len = 0;
	v->cap = 0;
	v->max = max;
}

static void
vecfree(IntVec *v)
{
	if(v == nil)
		return;
	free(v->data);
	v->data = nil;
	v->len = 0;
	v->cap = 0;
}

static int
vecreserve(IntVec *v, long need)
{
	long ncap;
	int *nv;

	if(v == nil || need < 0 || need > v->max){
		werrstr("vector limit %ld exceeded (need %ld)",
			v != nil ? v->max : -1L, need);
		return -1;
	}
	if(need <= v->cap)
		return 0;
	ncap = v->cap > 0 ? v->cap : 4;
	while(ncap < need){
		if(ncap > v->max / 2){
			ncap = v->max;
			break;
		}
		ncap *= 2;
	}
	if(ncap < need)
		ncap = need;
	if((ulong)ncap > ((ulong)-1) / sizeof *nv){
		werrstr("vector byte size overflow");
		return -1;
	}
	if(v->data == nil)
		nv = malloc((ulong)ncap * sizeof *nv);
	else
		nv = realloc(v->data, (ulong)ncap * sizeof *nv);
	if(nv == nil){
		werrstr("grow to %ld elements failed; old storage kept", ncap);
		return -1;
	}
	/*
	 * Tag only after the allocation succeeds.  On realloc failure,
	 * v->data still points at the old allocation and v->cap is unchanged.
	 */
	if(v->data == nil)
		setmalloctag(nv, getcallerpc(&nv));
	else
		setrealloctag(nv, getcallerpc(&nv));
	v->data = nv;
	v->cap = ncap;
	return 0;
}

static int
vecpush(IntVec *v, int x)
{
	if(v == nil){
		werrstr("vecpush: nil vector");
		return -1;
	}
	if(v->len >= v->max){
		werrstr("vecpush: vector limit %ld reached", v->max);
		return -1;
	}
	if(vecreserve(v, v->len + 1) < 0)
		return -1;
	v->data[v->len++] = x;
	return 0;
}

static int
vecpop(IntVec *v, int *out)
{
	if(v == nil || out == nil || v->len <= 0){
		werrstr("vecpop: empty vector");
		return -1;
	}
	*out = v->data[--v->len];
	return 0;
}

static int
vecget(IntVec *v, long i, int *out)
{
	if(v == nil || out == nil || i < 0 || i >= v->len){
		werrstr("vecget: index out of range");
		return -1;
	}
	*out = v->data[i];
	return 0;
}

void
main(void)
{
	IntVec v;
	int i, x, *olddata;
	long oldcap, oldlen;
	int intact;

	vecinit(&v, 20);
	for(i = 0; i < 10; i++)
		if(vecpush(&v, i * i) < 0)
			sysfatal("push %d: %r", i);
	print("after 10 pushes: len=%ld cap=%ld\n", v.len, v.cap);
	for(i = 10; i < 20; i++)
		if(vecpush(&v, i * i) < 0)
			sysfatal("push %d: %r", i);
	print("after 20 pushes: len=%ld cap=%ld\n", v.len, v.cap);

	olddata = v.data;
	oldlen = v.len;
	oldcap = v.cap;
	if(vecpush(&v, 999) < 0)
		print("limit push rejected: %r\n");
	intact = v.data == olddata && v.len == oldlen && v.cap == oldcap;
	if(vecget(&v, 19, &x) < 0)
		sysfatal("vecget: %r");
	print("storage intact=%d len=%ld cap=%ld last=%d\n",
		intact, v.len, v.cap, x);

	if(vecpop(&v, &x) < 0)
		sysfatal("vecpop: %r");
	print("popped=%d len=%ld\n", x, v.len);
	vecfree(&v);
	print("after free: data-nil=%d len=%ld cap=%ld\n",
		v.data == nil, v.len, v.cap);
	exits(nil);
}
