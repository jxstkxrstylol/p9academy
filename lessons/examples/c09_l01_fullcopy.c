/*
 * c09.l01.fullcopy - copy a file descriptor with explicit short-I/O loops.
 */
#include <u.h>
#include <libc.h>

static long
writeall(int fd, uchar *buf, long n)
{
	long done, w;

	done = 0;
	while(done < n){
		w = write(fd, buf + done, n - done);
		if(w <= 0){
			werrstr("write failed after %ld of %ld bytes: %r", done, n);
			return -1;
		}
		done += w;
	}
	return done;
}

static int
copyfd(int in, int out)
{
	uchar buf[8192];
	long n;

	for(;;){
		n = read(in, buf, sizeof buf);
		if(n < 0){
			werrstr("read: %r");
			return -1;
		}
		if(n == 0)
			return 0;
		if(writeall(out, buf, n) < 0)
			return -1;
	}
}

void
main(int argc, char **argv)
{
	int in, out, rc;

	if(argc != 3){
		fprint(2, "usage: %s source dest\n", argv0);
		exits("usage");
	}
	in = open(argv[1], OREAD);
	if(in < 0){
		fprint(2, "%s: open %s: %r\n", argv0, argv[1]);
		exits("open");
	}
	out = create(argv[2], OWRITE, 0666);
	if(out < 0){
		fprint(2, "%s: create %s: %r\n", argv0, argv[2]);
		close(in);
		exits("create");
	}
	rc = copyfd(in, out);
	if(rc < 0)
		fprint(2, "%s: copy: %r\n", argv0);
	close(in);
	if(close(out) < 0){
		fprint(2, "%s: close %s: %r\n", argv0, argv[2]);
		rc = -1;
	}
	if(rc < 0)
		exits("copy");
	exits(nil);
}
