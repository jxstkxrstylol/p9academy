/*
 * c09.l03.meta - inspect metadata and change permission bits with nulldir/dirwstat.
 *
 * usage: meta path [octal-mode]
 */
#include <u.h>
#include <libc.h>

static void
usage(void)
{
	fprint(2, "usage: %s path [octal-mode]\n", argv0);
	exits("usage");
}

static void
printdir(char *label, char *path, Dir *d)
{
	char flags[8];
	int i;

	i = 0;
	if(d->mode & DMDIR) flags[i++] = 'd';
	if(d->mode & DMAPPEND) flags[i++] = 'a';
	if(d->mode & DMEXCL) flags[i++] = 'e';
	if(d->mode & DMMOUNT) flags[i++] = 'm';
	if(d->mode & DMAUTH) flags[i++] = 'A';
	if(d->mode & DMTMP) flags[i++] = 't';
	if(i == 0)
		flags[i++] = '-';
	flags[i] = '\0';
	print("%s %s: mode=%#lux perm=%03lo flags=%s qid={path=%#lux vers=%lux type=%02x} len=%lld uid=%s gid=%s muid=%s atime=%lud mtime=%lud\n",
		label, path, d->mode, (ulong)(d->mode & 0777), flags,
		d->qid.path, d->qid.vers, (int)d->qid.type, d->length,
		d->uid, d->gid, d->muid, d->atime, d->mtime);
}

static int
parseperm(char *s, ulong *out)
{
	char *end;
	long v;

	if(s == nil || *s == '\0'){
		werrstr("empty mode");
		return -1;
	}
	end = nil;
	v = strtol(s, &end, 8);
	if(end == s || end == nil || *end != '\0' || v < 0 || v > 0777){
		werrstr("mode must be an octal value from 0 to 777");
		return -1;
	}
	*out = (ulong)v;
	return 0;
}

void
main(int argc, char **argv)
{
	Dir *d, w;
	char *path;
	ulong perm, typebits;

	if(argc < 2 || argc > 3)
		usage();
	path = argv[1];
	d = dirstat(path);
	if(d == nil)
		sysfatal("dirstat %s: %r", path);
	printdir("before", path, d);
	if(argc == 3){
		if(parseperm(argv[2], &perm) < 0)
			sysfatal("mode: %r");
		nulldir(&w);
		typebits = d->mode & ~0777UL;
		w.mode = typebits | perm;
		print("wstat requested mode=%#lux typebits=%#lux perm=%03lo\n",
			w.mode, typebits, perm);
		if(dirwstat(path, &w) < 0)
			sysfatal("dirwstat %s: %r", path);
		free(d);
		d = dirstat(path);
		if(d == nil)
			sysfatal("dirstat after %s: %r", path);
		printdir("after ", path, d);
	}else
		print("no mode change requested\n");
	free(d);
	exits(nil);
}
