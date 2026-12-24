/*
 * c06.l02.init - designated and zero initializers with validated record invariants.
 */
#include <u.h>
#include <libc.h>

typedef struct Span Span;
struct Span {
	long lo;
	long hi;
};

typedef struct Window Window;
struct Window {
	char *name;
	Span span;
	ulong flags;
	long limit;
};

static int
spanvalid(Span *s)
{
	return s != nil && s->lo <= s->hi;
}

static int
spanset(Span *s, long lo, long hi)
{
	if(s == nil || lo > hi){
		werrstr("span [%ld,%ld] violates lo <= hi", lo, hi);
		return -1;
	}
	s->lo = lo;
	s->hi = hi;
	return 0;
}

static int
spanholds(Span *s, long x)
{
	return spanvalid(s) && x >= s->lo && x <= s->hi;
}

static int
windowvalid(Window *w)
{
	return w != nil && w->name != nil && *w->name != '\0' &&
		w->limit >= 0 && spanvalid(&w->span);
}

void
main(void)
{
	Span all = { .hi = 100 };
	Span empty = {0};
	Span bad = { .lo = 9 };
	Span old;
	Window w = {
		.name = "editor",
		.span = { .lo = 10, .hi = 20 },
		.limit = 5
	};
	Window partial = { .name = "partial", .span = { .lo = 2, .hi = 6 } };
	Window badw = {
		.name = "broken",
		.span = { .lo = 8, .hi = 2 },
		.flags = 1,
		.limit = 3
	};
	Window zero = {0};
	int ok;

	print("all=[%ld,%ld] valid=%d\n", all.lo, all.hi, spanvalid(&all));
	print("empty=[%ld,%ld] valid=%d\n", empty.lo, empty.hi, spanvalid(&empty));
	print("bad=[%ld,%ld] valid=%d\n", bad.lo, bad.hi, spanvalid(&bad));
	print("window %s span=[%ld,%ld] flags=%lux limit=%ld valid=%d\n",
		w.name, w.span.lo, w.span.hi, w.flags, w.limit, windowvalid(&w));
	ok = windowvalid(&partial);
	print("partial: flags=%lux limit=%ld valid=%d\n",
		partial.flags, partial.limit, ok);
	print("zero window: valid=%d\n", windowvalid(&zero));
	print("bad window: valid=%d\n", windowvalid(&badw));

	old = all;
	if(spanset(&all, 50, 10) < 0)
		print("invalid span rejected: %r\n");
	print("old span unchanged=%d [%ld,%ld]\n",
		all.lo == old.lo && all.hi == old.hi, all.lo, all.hi);
	if(spanset(&all, 20, 40) < 0)
		sysfatal("spanset: %r");
	print("updated span=[%ld,%ld] holds(30)=%d holds(50)=%d\n",
		all.lo, all.hi, spanholds(&all, 30), spanholds(&all, 50));
	exits(nil);
}
