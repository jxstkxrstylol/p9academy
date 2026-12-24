/*
 * c05.l01.lifetimes - pointer value, pointed-to storage, and lifetime.
 *
 * Every pointer printed here refers to storage that is still alive at the
 * moment of use: an automatic local, a static object, or a heap allocation.
 */
#include <u.h>
#include <libc.h>

static int counter = 10;

static void
bump(int *p)
{
	(*p)++;
}

void
main(void)
{
	int local;
	int *stackp, *heapp;

	local = 5;
	stackp = &local;
	heapp = malloc(sizeof *heapp);
	if(heapp == nil)
		sysfatal("malloc: %r");
	*heapp = 20;

	print("local address %p value %d\n", stackp, *stackp);
	print("static address %p value %d\n", &counter, counter);
	print("heap address %p value %d\n", heapp, *heapp);

	bump(stackp);
	bump(heapp);
	print("after bump: local=%d heap=%d\n", local, *heapp);
	free(heapp);
	heapp = nil;
	exits(nil);
}
