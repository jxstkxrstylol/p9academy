/*
 * c08.l01.outforms - compare bounded formatting APIs and their return values.
 */
#include <u.h>
#include <libc.h>

void
main(void)
{
	char buf[32];
	char *end;
	char *owned;
	int n;
	long wn;

	n = snprint(buf, sizeof buf, "%s:%d", "count", 42);
	print("snprint -> %d, buf=\"%s\"\n", n, buf);

	end = seprint(buf, buf + sizeof buf, "first ");
	end = seprint(end, buf + sizeof buf, "second");
	print("seprint end offset %d, buf=\"%s\"\n", (int)(end - buf), buf);

	owned = smprint("%s/%s/%d", "usr", "glenda", 7);
	if(owned == nil)
		sysfatal("smprint: %r");
	print("smprint -> \"%s\"\n", owned);
	free(owned);

	/* Truncation is reported by the return value, not by a negative count. */
	n = snprint(buf, 6, "abcdefghij");
	print("truncated snprint -> %d, buf=\"%s\"\n", n, buf);

	wn = print("write through print -> %ld\n", 1L);
	print("print returned %ld\n", wn);
	exits(nil);
}
