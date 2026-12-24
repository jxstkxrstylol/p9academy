/*
 * c01.l04.libraryerr - preserve a low-level error and add context.
 */
#include <u.h>
#include <libc.h>

static int
readconfig(char *dir, char *name, char *buf, int n)
{
	char path[256];
	int fd, got;

	snprint(path, sizeof path, "%s/%s", dir, name);
	fd = open(path, OREAD);
	if(fd < 0){
		werrstr("readconfig %s: %r", path);
		return -1;
	}
	got = read(fd, buf, n - 1);
	if(got < 0){
		werrstr("readconfig %s: %r", path);
		close(fd);
		return -1;
	}
	close(fd);
	buf[got] = '\0';
	return got;
}

void
main(void)
{
	char buf[128];
	char *home;

	home = getenv("home");
	if(home == nil || home[0] == '\0')
		home = ".";
	if(readconfig(home, "lib/p9academy/example.conf", buf, sizeof buf) < 0){
		fprint(2, "libraryerr: %r\n");
		exits("readconfig");
	}
	print("libraryerr: read %s", buf);
	exits(nil);
}
