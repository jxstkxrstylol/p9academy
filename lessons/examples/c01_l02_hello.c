/*
 * c01.l02.hello - the smallest complete native Plan 9 greeting.
 */
#include <u.h>
#include <libc.h>

void
main(void)
{
	print("hello, Plan 9\n");
	exits(nil);
}
