/*
 * c07.l03.idioms - getfields, gettokens, tokenize, and rc-style quote helpers.
 */
#include <u.h>
#include <libc.h>

static void
showargs(char *label, char **args, int n)
{
	int i;

	print("%s (%d):", label, n);
	for(i = 0; i < n; i++)
		print(" [%s]", args[i] != nil ? args[i] : "(nil)");
	print("\n");
}

void
main(void)
{
	char *args[8];
	char many[] = "#alice#bob##charles###";
	char raw[] = "#a##b";
	char gettok[] = "one 'two three' 'Don''t'";
	char toks[] = "  one 'two three' 'Don''t' '' tail";
	char limited[] = "alpha beta gamma";
	char original[] = "Don't worry!";
	char *q, *u;
	int n;

	n = getfields(many, args, nelem(args), 1, "#");
	showargs("getfields merge=1", args, n);
	n = getfields(raw, args, nelem(args), 0, "#");
	showargs("getfields merge=0", args, n);

	n = gettokens(gettok, args, nelem(args), " \t");
	showargs("gettokens keeps quotes", args, n);

	n = tokenize(toks, args, nelem(args));
	showargs("tokenize unquotes", args, n);
	n = tokenize(limited, args, 2);
	showargs("tokenize maxargs=2", args, n);

	q = quotestrdup(original);
	if(q == nil)
		sysfatal("quotestrdup: %r");
	u = unquotestrdup(q);
	if(u == nil)
		sysfatal("unquotestrdup: %r");
	print("quote: %s -> %s -> %s (roundtrip=%d)\n",
		original, q, u, strcmp(original, u) == 0);
	free(q);
	free(u);

	q = quotestrdup("");
	if(q == nil)
		sysfatal("quotestrdup empty: %r");
	u = unquotestrdup(q);
	if(u == nil)
		sysfatal("unquotestrdup empty: %r");
	print("empty quote=%s unquoted-length=%d\n", q, (int)strlen(u));
	free(q);
	free(u);
	exits(nil);
}
