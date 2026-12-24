/*
 * c03.l02.argbegin - parse flags and operands with ARGBEGIN and ARGEND.
 */
#include <u.h>
#include <libc.h>

static int verbose;
static int limit = 10;
static char *outfile = "out.txt";

static void
usage(void)
{
	fprint(2, "usage: %s [-v] [-n limit] [-o file] [operand ...]\n", argv0);
	exits("usage");
}

void
main(int argc, char **argv)
{
	char *arg, *end;
	long v;
	int i;

	ARGBEGIN{
	case 'v':
		verbose++;
		break;
	case 'n':
		arg = EARGF(usage());
		end = nil;
		v = strtol(arg, &end, 10);
		if(end == arg || end == nil || *end != '\0' || v <= 0 || v > 1000)
			sysfatal("invalid limit %s", arg);
		limit = (int)v;
		break;
	case 'o':
		arg = EARGF(usage());
		if(*arg == '\0')
			sysfatal("output file name is empty");
		outfile = arg;
		break;
	default:
		usage();
	}ARGEND;

	if(verbose)
		print("verbose=%d limit=%d outfile=%s\n", verbose, limit, outfile);
	print("operands=%d\n", argc);
	for(i = 0; i < argc; i++)
		print("  argv[%d]=%s\n", i, argv[i]);
	exits(nil);
}
