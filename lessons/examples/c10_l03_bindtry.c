/*
 * c10.l03.bindtry - bind unions, unmount, and namespace isolation in a child.
 *
 * usage: bindtry scratchdir
 */
#include <u.h>
#include <libc.h>

static void
usage(void)
{
	fprint(2, "usage: %s scratchdir\n", argv0);
	exits("usage");
}

static void
showprefix(char *path, long max)
{
	char buf[512];
	int fd;
	long n;

	if(max > (long)sizeof buf - 1)
		max = sizeof buf - 1;
	fd = open(path, OREAD);
	if(fd < 0){
		print("read %s failed: %r\n", path);
		return;
	}
	n = read(fd, buf, max);
	if(n < 0){
		print("read %s failed: %r\n", path);
		close(fd);
		return;
	}
	close(fd);
	buf[n] = '\0';
	print("--- %s (%ld bytes shown) ---\n%s%s\n", path, n, buf,
		n > 0 && buf[n - 1] != '\n' ? "\n" : "");
}

static void
showfile(char *path, char *label)
{
	char buf[256];
	int fd;
	long n;

	fd = open(path, OREAD);
	if(fd < 0){
		print("%s: open %s: %r\n", label, path);
		return;
	}
	n = read(fd, buf, sizeof buf - 1);
	if(n < 0){
		print("%s: read %s: %r\n", label, path);
		close(fd);
		return;
	}
	close(fd);
	buf[n] = '\0';
	print("%s: %s -> \"%s\"\n", label, path, buf);
}

static void
listdir(char *path, char *label)
{
	Dir *d, *batch;
	int fd, i;
	long n;

	d = dirstat(path);
	if(d == nil){
		print("%s: dirstat %s: %r\n", label, path);
		return;
	}
	if(!(d->mode & DMDIR)){
		print("%s: %s is not a directory\n", label, path);
		free(d);
		return;
	}
	free(d);
	fd = open(path, OREAD);
	if(fd < 0){
		print("%s: open %s: %r\n", label, path);
		return;
	}
	print("%s (%s):", label, path);
	batch = nil;
	for(;;){
		n = dirread(fd, &batch);
		if(n < 0){
			print(" dirread: %r");
			break;
		}
		if(n == 0)
			break;
		for(i = 0; i < n; i++)
			print(" %s", batch[i].name);
		free(batch);
		batch = nil;
	}
	close(fd);
	print("\n");
}

static void
childtests(char *orig, char *extra)
{
	char path[512], file[512];
	char msg[] = "created through union with MCREATE\n";
	int fd;
	long n;

	print("=== child namespace (copy of parent) ===\n");
	listdir(orig, "orig before bind");
	showfile(file, "unused");

	snprint(file, sizeof file, "%s/a.txt", orig);
	snprint(path, sizeof path, "%s/a.txt", extra);

	if(bind(extra, orig, MBEFORE|MCREATE) < 0)
		sysfatal("bind MBEFORE: %r");
	listdir(orig, "MBEFORE union");
	showfile(file, "MBEFORE a.txt (extra shadows orig)");
	if(unmount(nil, orig) < 0)
		sysfatal("unmount MBEFORE: %r");
	listdir(orig, "after unmount MBEFORE");
	showfile(file, "restored a.txt");

	if(bind(extra, orig, MREPL|MCREATE) < 0)
		sysfatal("bind MREPL: %r");
	listdir(orig, "MREPL union");
	showfile(file, "MREPL a.txt");
	snprint(path, sizeof path, "%s/b.txt", orig);
	showfile(path, "MREPL b.txt (expected failure)");
	if(unmount(nil, orig) < 0)
		sysfatal("unmount MREPL: %r");
	listdir(orig, "after unmount MREPL");

	if(bind(extra, orig, MAFTER|MCREATE) < 0)
		sysfatal("bind MAFTER: %r");
	listdir(orig, "MAFTER union");
	showfile(file, "MAFTER a.txt (orig wins)");

	snprint(path, sizeof path, "%s/new.txt", orig);
	fd = create(path, OWRITE, 0666);
	if(fd < 0)
		sysfatal("create through union %s: %r", path);
	n = write(fd, msg, strlen(msg));
	if(n != strlen(msg))
		sysfatal("write new.txt: %r");
	close(fd);
	snprint(path, sizeof path, "%s/new.txt", extra);
	showfile(path, "backing extra/new.txt");
	listdir(orig, "MAFTER union with MCREATE file");

	if(unmount(nil, orig) < 0)
		sysfatal("unmount MAFTER: %r");
	listdir(orig, "after all unmounts");
	showfile(file, "final restored a.txt");
	print("=== end child tests ===\n");
}

void
main(int argc, char **argv)
{
	char orig[512], extra[512], path[512];
	Waitmsg *wm;
	int pid, fd;
	long n;

	if(argc != 2)
		usage();
	if(snprint(orig, sizeof orig, "%s/orig", argv[1]) >= (int)sizeof orig ||
	   snprint(extra, sizeof extra, "%s/extra", argv[1]) >= (int)sizeof extra)
		sysfatal("scratch path too long");

	showprefix("/lib/namespace", 400);
	print("=== parent namespace before child ===\n");
	listdir(orig, "parent orig");

	pid = rfork(RFPROC|RFFDG|RFNAMEG);
	if(pid < 0)
		sysfatal("rfork: %r");
	if(pid == 0){
		childtests(orig, extra);
		exits(nil);
	}
	wm = wait();
	if(wm == nil)
		sysfatal("wait: %r");
	print("child pid=%d status=%s\n", wm->pid,
		wm->msg != nil && wm->msg[0] != '\0' ? wm->msg : "(success)");
	if(wm->msg != nil && wm->msg[0] != '\0'){
		free(wm);
		exits("child");
	}
	free(wm);

	print("=== parent namespace after child ===\n");
	listdir(orig, "parent orig");
	snprint(path, sizeof path, "%s/a.txt", orig);
	showfile(path, "parent a.txt remains original");
	snprint(path, sizeof path, "%s/new.txt", orig);
	fd = open(path, OREAD);
	if(fd >= 0){
		close(fd);
		fprint(2, "parent unexpectedly sees child-created new.txt\n");
		exits("leak");
	}
	print("parent cannot see child-created new.txt: %r\n");
	n = 0;
	(void)n;
	exits(nil);
}
