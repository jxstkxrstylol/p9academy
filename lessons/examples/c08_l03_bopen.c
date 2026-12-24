/*
 * c08.l03.bopen - buffered line filter with Brdline, Brdstr, Bprint, and Bterm.
 *
 * usage: bopen [-o outfile] [infile]
 */
#include <u.h>
#include <libc.h>
#include <bio.h>

static void
usage(void)
{
	fprint(2, "usage: %s [-o outfile] [infile]\n", argv0);
	exits("usage");
}

/*
 * Copy lines from in to out.  Brdline handles normal lines; when it
 * returns nil with bytes still buffered (an oversized or final
 * unterminated line), Brdstr retrieves the complete line.
 */
static long
copylines(Biobuf *in, Biobuf *out, long *nlines)
{
	char *p, *s;
	long n, bytes;

	bytes = 0;
	*nlines = 0;
	for(;;){
		p = Brdline(in, '\n');
		if(p != nil){
			n = Blinelen(in);
			if(Bwrite(out, p, n) != n)
				return -1;
			bytes += n;
			(*nlines)++;
			continue;
		}
		if(Blinelen(in) == 0)
			break;
		s = Brdstr(in, '\n', 0);
		if(s == nil)
			return -1;
		n = Blinelen(in);
		if(Bwrite(out, s, n) != n){
			free(s);
			return -1;
		}
		free(s);
		bytes += n;
		(*nlines)++;
	}
	return bytes;
}

void
main(int argc, char **argv)
{
	char *outpath;
	Biobuf inbuf, outbuf;
	Biobuf *in, *out;
	long lines, bytes;
	int ownin, ownout, rc;

	outpath = nil;
	ARGBEGIN{
	case 'o':
		outpath = EARGF(usage());
		break;
	default:
		usage();
	}ARGEND;
	if(argc > 1)
		usage();

	ownin = ownout = 0;
	in = out = nil;
	if(argc == 1){
		in = Bopen(argv[0], OREAD);
		if(in == nil)
			sysfatal("Bopen %s: %r", argv[0]);
		ownin = 1;
	}else{
		if(Binit(&inbuf, 0, OREAD) < 0)
			sysfatal("Binit stdin: %r");
		in = &inbuf;
	}
	if(outpath != nil){
		out = Bopen(outpath, OWRITE);
		if(out == nil)
			sysfatal("Bopen %s: %r", outpath);
		ownout = 1;
	}else{
		if(Binit(&outbuf, 1, OWRITE) < 0)
			sysfatal("Binit stdout: %r");
		out = &outbuf;
	}

	rc = 0;
	if(Bprint(out, "# bopen filter input=%s\n",
	    argc == 1 ? argv[0] : "stdin") < 0){
		fprint(2, "%s: Bprint: %r\n", argv0);
		rc = -1;
	}
	bytes = -1;
	lines = 0;
	if(rc == 0){
		bytes = copylines(in, out, &lines);
		if(bytes < 0){
			fprint(2, "%s: copy: %r\n", argv0);
			rc = -1;
		}
	}
	if(rc == 0 && Bprint(out, "# lines=%ld bytes=%ld\n", lines, bytes) < 0){
		fprint(2, "%s: Bprint footer: %r\n", argv0);
		rc = -1;
	}
	if(Bterm(out) < 0){
		fprint(2, "%s: Bterm output: %r\n", argv0);
		rc = -1;
	}
	if(ownout)
		out = nil;
	if(ownin && Bterm(in) < 0){
		fprint(2, "%s: Bterm input: %r\n", argv0);
		rc = -1;
	}
	if(rc < 0)
		exits("bopen");
	exits(nil);
}
