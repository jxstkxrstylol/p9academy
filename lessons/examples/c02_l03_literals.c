/*
 * c02.l03.literals - compound literals, anonymous members, and active union fields.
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
	Point;		/* anonymous: x and y are promoted into Rect */
	int w;
	int h;
};

typedef struct Stroke Stroke;
struct Stroke {
	int width;
	union {
		Point end;
		vlong packed;
	} u;
};

static int
area(Rect r)
{
	return r.w * r.h;
}

void
main(void)
{
	Rect r;
	Point *mid;
	Stroke s;

	r = (Rect){ .x = 2, .y = 3, .w = 10, .h = 4 };
	print("rect x=%d y=%d w=%d h=%d area=%d\n",
		r.x, r.y, r.w, r.h, area(r));
	print("compound literal area=%d\n",
		area((Rect){ .x = 0, .y = 0, .w = 7, .h = 5 }));

	/* The unnamed temporary stays alive until the end of this block. */
	mid = &(Point){ .x = r.x + r.w / 2, .y = r.y + r.h / 2 };
	print("midpoint=%d,%d\n", mid->x, mid->y);

	s.width = 2;
	s.u.end = (Point){ .x = 6, .y = 4 };
	print("stroke width=%d end=%d,%d\n", s.width, s.u.end.x, s.u.end.y);
	s.u.packed = 0x123456789ABCDEFLL;
	/* Read the union member that was written last. */
	print("stroke width=%d packed=%#llx\n", s.width, s.u.packed);
	exits(nil);
}
