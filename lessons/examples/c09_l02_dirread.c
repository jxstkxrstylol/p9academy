/*
 * c09.l02.dirread - stat and read directory batches with mode and Qid details.
 */
#include <u.h>
#include <libc.h>

static void
showdir(Dir *d)
{
	char kind[4];

	kind[0] = (d->mode & DMDIR) ? 'd' : '-';
	kind[1] = (d->mode & DMAPPEND) ? 'a' : '-';
	kind[2] = (d->mode & DMEXCL) ? 'e' : '-';
	kind[3] = '\0';
	print("  %-24s kind=%s perm=%03lo mode=%#lux qid={%#lux,%lux,%02x} len=%lld uid=%s gid=%s muid=%s\n",
		d->name, kind, (ulong)(d->mode & 0777), d->mode,
		d->qid.path, d->qid.vers, (int)d->qid.type, d->length,
		d->uid, d->gid, d->muid);
}

static void
usage(void)
{
	fprint(2, "usage: %s [directory]\n", argv0);
	exits("usage");
}

void
main(int argc, char **argv)
{
	Dir *st, *batch;
	long n;
	int fd, i;
	char *path;

	if(argc > 1)
		usage();
	path = argc == 1 ? argv[0] : ".";

	st = dirstat(path);
	if(st == nil)
		sysfatal("dirstat %s: %r", path);
	print("stat %s:\n", path);
	showdir(st);
	if(!(st->mode & DMDIR)){
		free(st);
		fprint(2, "%s: %s is not a directory\n", argv0, path);
		exits("notdir");
	}
	free(st);

	fd = open(path, OREAD);
	if(fd < 0)
		sysfatal("open %s: %r", path);
	batch = nil;
	for(;;){
		n = dirread(fd, &batch);
		if(n < 0)
			sysfatal("dirread %s: %r", path);
		if(n == 0)
			break;
		for(i = 0; i < n; i++)
			showdir(&batch[i]);
		free(batch);
		batch = nil;
	}
	close(fd);
	exits(nil);
}
