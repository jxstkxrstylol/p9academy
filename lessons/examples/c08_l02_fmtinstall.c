/*
 * c08.l02.fmtinstall - %r, custom %P and %R verbs, and string formatting.
 */
#include <u.h>
#include <libc.h>

typedef struct Point Point;
struct Point {
	int x;
	int y;
};

typedef struct Rect Rect;
struct Rect {
	Point min;
	Point max;
};

static int
fmtpoint(Fmt *f)
{
	Point p;

	p = va_arg(f->args, Point);
	return fmtprint(f, "(%d,%d)", p.x, p.y);
}

static int
fmtrect(Fmt *f)
{
	Rect r;

	r = va_arg(f->args, Rect);
	return fmtprint(f, "(%d,%d)-(%d,%d)",
		r.min.x, r.min.y, r.max.x, r.max.y);
}

void
main(void)
{
	Fmt f;
	Point p = { .x = 3, .y = 4 };
	Rect r = { .min = { .x = 1, .y = 2 }, .max = { .x = 9, .y = 10 } };
	char buf[128];
	char *s;
	int n, fd;

	if(fmtinstall('P', fmtpoint) < 0 || fmtinstall('R', fmtrect) < 0)
		sysfatal("fmtinstall: %r");

	if(fmtstrinit(&f) < 0)
		sysfatal("fmtstrinit: %r");
	if(fmtprint(&f, "point=%P rect=%R", p, r) < 0)
		sysfatal("fmtprint: %r");
	s = fmtstrflush(&f);
	if(s == nil)
		sysfatal("fmtstrflush: %r");
	print("formatted: %s (%d bytes)\n", s, (int)strlen(s));
	free(s);

	n = snprint(buf, sizeof buf, "snprintf-style %P / %R", p, r);
	print("snprint returned %d: %s\n", n, buf);

	fd = open("/no/such/file", OREAD);
	if(fd >= 0){
		close(fd);
		sysfatal("unexpected open succeeded");
	}
	print("open failure: %r\n");
	werrstr("custom failure %d", 7);
	print("werrstr: %r\n");

	if(fmtstrinit(&f) < 0)
		sysfatal("fmtstrinit 2: %r");
	if(fmtprint(&f, "error captured as text: %r") < 0)
		sysfatal("fmtprint 2: %r");
	s = fmtstrflush(&f);
	if(s == nil)
		sysfatal("fmtstrflush 2: %r");
	print("string %r: %s\n", s);
	free(s);
	exits(nil);
}
