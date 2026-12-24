/*
 * c01.l04.openmiss - open the file named on the command line.
 * A failure prints the path and the preserved error string, then exits
 * with a nonempty status.
 */
#include <u.h>
#include <libc.h>

void
main(int argc, char *argv[])
{
	int fd;
	char *path;

	if(argc != 2){
		fprint(2, "usage: openmiss file\n");
		exits("usage");
	}
	path = argv[1];
	fd = open(path, OREAD);
	if(fd < 0){
		fprint(2, "openmiss: cannot open %s: %r\n", path);
		exits("open");
	}
	print("openmiss: opened %s as descriptor %d\n", path, fd);
	close(fd);
	exits(nil);
}
