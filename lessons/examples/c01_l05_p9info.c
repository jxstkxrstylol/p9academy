/*
 * c01.l05.p9info - print an inspectable report of the process environment.
 *
 * Missing environment entries are reported explicitly instead of being
 * confused with an empty value.  Arguments are printed one per line.
 */
#include <u.h>
#include <libc.h>

static void
field(char *name)
{
	char *value;

	value = getenv(name);
	if(value == nil)
		print("%-8s (not set)\n", name);
	else
		print("%-8s %s\n", name, value);
}

void
main(int argc, char **argv)
{
	int i;

	print("p9info\n");
	field("user");
	field("home");
	field("objtype");
	field("cputype");
	field("path");
	print("args     %d\n", argc - 1);
	for(i = 1; i < argc; i++)
		print("  [%d] %s\n", i, argv[i]);
	exits(nil);
}
