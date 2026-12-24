/*
 * c07.l01.embed - anonymous substructures and promoted members in native C.
 */
#include <u.h>
#include <libc.h>

typedef struct Point Point;
struct Point {
	int x;
	int y;
};

typedef struct Box Box;
struct Box {
	Point;		/* anonymous: x and y are promoted into Box */
	int w;
	int h;
};

static void
shift(Box *b, int dx, int dy)
{
	b->x += dx;
	b->y += dy;
}

void
main(void)
{
	Box b;
	Point *p;

	b = (Box){ .x = 2, .y = 3, .w = 40, .h = 20 };
	p = &b;		/* the anonymous leading field is layout-compatible */
	shift(&b, 5, -1);
	print("x=%d y=%d w=%d h=%d\n", b.x, b.y, b.w, b.h);
	print("through Point*: x=%d y=%d\n", p->x, p->y);
	exits(nil);
}
