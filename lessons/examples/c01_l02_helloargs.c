/*
 * c01.l02.helloargs - print the argument count and every argument.
 * Option parsing with ARGBEGIN belongs to a later lesson.
 */
#include <u.h>
#include <libc.h>

void
main(int argc, char *argv[])
{
	int i;

	print("argc = %d\n", argc);
	for(i = 0; i < argc; i++)
		print("argv[%d] = %s\n", i, argv[i]);
	exits(nil);
}
