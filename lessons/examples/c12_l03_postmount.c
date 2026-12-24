/*
 * c12.l03.postmount - post a lib9p service, mount it, exercise read/write,
 * and clean up the mount and /srv entry.
 */
#include <u.h>
#include <libc.h>
#include <auth.h>
#include <fcall.h>
#include <thread.h>
#include <9p.h>

enum {
	DataMax = 256
};

typedef struct FileData FileData;
struct FileData {
	char *name;
	char *data;
	long len;
	long cap;
	int writable;
};

static char hellotext[] = "hello from /n/p9acad/hello\n";
static char datastore[DataMax];

static FileData hellodata = {
	"hello",
	hellotext,
	sizeof hellotext - 1,
	sizeof hellotext - 1,
	0
};

static FileData datafile = {
	"data",
	datastore,
	0,
	DataMax,
	1
};

static Srv fs;
static char srvname[] = "p9acad";
static char mountpt[] = "/n/p9acad";
static int made_mountpt;

static void
filedestroy(File *f)
{
	/* Payload records are static; only the tree nodes are freed. */
	(void)f;
}

static void
fsend(Srv *s)
{
	if(s->tree != nil){
		freetree(s->tree);
		s->tree = nil;
	}
	fprint(2, "p9acad: server loop ended; tree released\n");
}

static void
fsopen(Req *r)
{
	FileData *fd;

	if(r->fid->file == nil){
		respond(r, "missing file");
		return;
	}
	if((r->fid->file->mode & DMDIR) != 0){
		respond(r, nil);
		return;
	}
	fd = r->fid->file->aux;
	if(fd == nil){
		respond(r, "synthetic file has no payload");
		return;
	}
	if((r->ifcall.mode & OTRUNC) != 0){
		if(fd->writable == 0){
			respond(r, "cannot truncate read-only file");
			return;
		}
		fd->len = 0;
		r->fid->file->length = 0;
	}
	respond(r, nil);
}

static void
fsread(Req *r)
{
	FileData *fd;

	fd = r->fid->file->aux;
	if(fd == nil){
		respond(r, "synthetic file has no payload");
		return;
	}
	if(fd->writable == 0)
		readstr(r, fd->data);
	else
		readbuf(r, fd->data, fd->len);
	respond(r, nil);
}

static void
fswrite(Req *r)
{
	FileData *fd;
	vlong off;
	u32int n;

	fd = r->fid->file->aux;
	if(fd == nil || fd->writable == 0){
		respond(r, "read-only synthetic file");
		return;
	}
	off = r->ifcall.offset;
	n = r->ifcall.count;
	if(off < 0 || (uvlong)off > (uvlong)fd->cap ||
	   (uvlong)n > (uvlong)fd->cap - (uvlong)off){
		respond(r, "write outside bounded synthetic buffer");
		return;
	}
	if(n > 0)
		memmove(fd->data + (long)off, r->ifcall.data, n);
	if(off + (vlong)n > (vlong)fd->len)
		fd->len = (long)off + n;
	r->fid->file->length = fd->len;
	r->ofcall.count = n;
	respond(r, nil);
}

static int
ensuremount(char *path)
{
	Dir *d;
	int fd;

	d = dirstat(path);
	if(d != nil){
		if((d->mode & DMDIR) == 0){
			free(d);
			sysfatal("%s exists and is not a directory", path);
		}
		free(d);
		return 0;
	}
	fd = create(path, OREAD, DMDIR|0700);
	if(fd < 0)
		sysfatal("create mountpoint %s: %r", path);
	close(fd);
	return 1;
}

static long
readall(int fd, char *buf, long max)
{
	long off, n;

	off = 0;
	while(off < max){
		n = read(fd, buf + off, max - off);
		if(n < 0)
			return -1;
		if(n == 0)
			break;
		off += n;
	}
	return off;
}

static int
writeall(int fd, char *buf, long n)
{
	long off, m;

	off = 0;
	while(off < n){
		m = write(fd, buf + off, n - off);
		if(m <= 0)
			return -1;
		off += m;
	}
	return 0;
}

static void
cleanup(void)
{
	if(unmount(nil, mountpt) < 0)
		fprint(2, "p9acad: unmount %s: %r\n", mountpt);
	if(remove("/srv/p9acad") < 0)
		fprint(2, "p9acad: remove /srv/p9acad: %r\n");
	sleep(200);
	if(made_mountpt && remove(mountpt) < 0)
		fprint(2, "p9acad: remove mountpoint %s: %r\n", mountpt);
}

void
threadmain(int argc, char **argv)
{
	char path[128], buf[300], payload[] = "written through 9P\n";
	Dir *d;
	long n;
	int fd, rc;
	int match;

	(void)argc;
	(void)argv;
	fs.tree = alloctree(nil, nil, DMDIR|0777, filedestroy);
	if(fs.tree == nil)
		sysfatal("alloctree: %r");
	if(createfile(fs.tree->root, "hello", nil, 0444, &hellodata) == nil)
		sysfatal("create hello: %r");
	if(createfile(fs.tree->root, "data", nil, 0666, &datafile) == nil)
		sysfatal("create data: %r");
	fs.open = fsopen;
	fs.read = fsread;
	fs.write = fswrite;
	fs.end = fsend;

	made_mountpt = ensuremount(mountpt);
	threadpostmountsrv(&fs, srvname, mountpt, MREPL|MCREATE);
	rc = 0;

	snprint(path, sizeof path, "%s/hello", mountpt);
	fd = open(path, OREAD);
	if(fd < 0){
		fprint(2, "p9acad: open %s: %r\n", path);
		rc = 1;
	}else{
		n = readall(fd, buf, sizeof buf - 1);
		close(fd);
		if(n < 0){
			fprint(2, "p9acad: read %s: %r\n", path);
			rc = 1;
		}else{
			buf[n] = '\0';
			match = n == hellodata.len &&
				memcmp(buf, hellotext, hellodata.len) == 0;
			print("client read hello (%ld bytes): match=%d\n", n, match);
			if(match == 0)
				rc = 1;
		}
	}

	snprint(path, sizeof path, "%s/data", mountpt);
	fd = open(path, ORDWR|OTRUNC);
	if(fd < 0){
		fprint(2, "p9acad: open %s ORDWR|OTRUNC: %r\n", path);
		rc = 1;
	}else if(writeall(fd, payload, strlen(payload)) < 0){
		fprint(2, "p9acad: write %s: %r\n", path);
		close(fd);
		rc = 1;
	}else{
		if(seek(fd, 0, 0) < 0){
			fprint(2, "p9acad: seek %s: %r\n", path);
			rc = 1;
		}
		n = readall(fd, buf, sizeof buf - 1);
		if(n < 0){
			fprint(2, "p9acad: read back %s: %r\n", path);
			rc = 1;
		}else{
			buf[n] = '\0';
			match = n == (long)strlen(payload) &&
				memcmp(buf, payload, n) == 0;
			print("client write/readback (%ld bytes): match=%d value=%s",
				n, match, buf);
			if(match == 0)
				rc = 1;
		}
		close(fd);
	}

	snprint(path, sizeof path, "%s/data", mountpt);
	d = dirstat(path);
	if(d == nil){
		fprint(2, "p9acad: dirstat %s: %r\n", path);
		rc = 1;
	}else{
		print("client stat data length=%lld\n", d->length);
		if(d->length != (vlong)strlen(payload))
			rc = 1;
		free(d);
	}

	snprint(path, sizeof path, "%s/hello", mountpt);
	fd = open(path, OWRITE);
	if(fd >= 0){
		close(fd);
		fprint(2, "p9acad: read-only open unexpectedly succeeded\n");
		rc = 1;
	}else
		print("client read-only open rejected: %r\n");

	cleanup();
	if(rc != 0)
		threadexits("p9acad");
	threadexits(nil);
}
