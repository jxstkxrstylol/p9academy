/*
 * c03.l03.linecount - count lines, words, and bytes from stdin or one file.
 */
#include <u.h>
#include <libc.h>

static int
isws(int c)
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
		c == '\v' || c == '\f';
}

static int
emit(char *what, uvlong v)
{
	if(fprint(1, "%llud\n", v) < 0){
		fprint(2, "%s: write %s: %r\n", argv0, what);
		return -1;
	}
	return 0;
}

static void
usage(void)
{
	fprint(2, "usage: %s [-lwc] [file]\n", argv0);
	exits("usage");
}

void
main(int argc, char **argv)
{
	char buf[8192];
	uchar *p, *end;
	uvlong lines, words, bytes;
	long n;
	int fd, inword, optl, optw, optc;

	optl = optw = optc = 0;
	ARGBEGIN{
	case 'l':
		optl = 1;
		break;
	case 'w':
		optw = 1;
		break;
	case 'c':
		optc = 1;
		break;
	default:
		usage();
	}ARGEND;

	if(argc > 1)
		usage();
	if(!optl && !optw && !optc)
		optl = 1;
	fd = 0;
	if(argc == 1){
		fd = open(argv[0], OREAD);
		if(fd < 0){
			fprint(2, "%s: open %s: %r\n", argv0, argv[0]);
			exits("open");
		}
	}

	lines = words = bytes = 0;
	inword = 0;
	for(;;){
		n = read(fd, buf, sizeof buf);
		if(n < 0){
			fprint(2, "%s: read: %r\n", argv0);
			if(fd != 0)
				close(fd);
			exits("read");
		}
		if(n == 0)
			break;
		bytes += (uvlong)n;
		for(p = (uchar*)buf, end = p + n; p < end; p++){
			if(*p == '\n')
				lines++;
			if(isws(*p))
				inword = 0;
			else if(!inword){
				inword = 1;
				words++;
			}
		}
	}
	if(fd != 0 && close(fd) < 0){
		fprint(2, "%s: close: %r\n", argv0);
		exits("close");
	}
	if(optl && emit("lines", lines) < 0)
		exits("write");
	if(optw && emit("words", words) < 0)
		exits("write");
	if(optc && emit("bytes", bytes) < 0)
		exits("write");
	exits(nil);
}
