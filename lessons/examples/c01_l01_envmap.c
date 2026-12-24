/*
 * c01.l01.envmap - print selected native environment values.
 *
 * The environment is a set of files in the process namespace.  Each
 * value below is bytes read from an environment entry, usually /env/name.
 */
#include <u.h>
#include <libc.h>

static void
show(char *name)
{
	char *value;

	value = getenv(name);
	if(value == nil || value[0] == '\0')
		print("%-8s (not set)\n", name);
	else
		print("%-8s %s\n", name, value);
}

void
main(void)
{
	print("P9 environment map (values are bytes, not Unix variables)\n");
	show("user");
	show("home");
	show("objtype");
	show("cputype");
	show("path");
	exits(nil);
}
