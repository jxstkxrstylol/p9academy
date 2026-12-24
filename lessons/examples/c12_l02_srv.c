/*
 * c12.l02.srv - lib9p tree, per-fid aux cleanup, and synthetic file reads.
 *
 * The service posts itself so a client can exercise open/read/clunk.
 * Tclunk has no Srv callback: lib9p drops the fid automatically and
 * invokes destroyfid, where fid->aux is released.
 */
#include <u.h>
#include <libc.h>
#include <auth.h>
#include <fcall.h>
#include <thread.h>
#include <9p.h>

typedef struct FileData FileData;
struct FileData {
	char *data;
	long len;
	char *kind;
};

typedef struct FidState FidState;
struct FidState {
	int id;
	int reads;
};

static char hellotext[] = "hello from lib9p\n";
static uchar blobdata[] = {
	0x00, 0x01, 0x02, 0x7f, 0x80, 0xfe, 0xff
};

static FileData hellodata = {
	hellotext,
	sizeof hellotext - 1,
	"text"
};

static FileData blob = {
	(char*)blobdata,
	sizeof blobdata,
	"blob"
};

static Srv fs;
static int sessionid;
static char srvname[] = "p9sample";
static char mountpt[] = "/tmp/p9sample";
static int made_mountpt;

static void
filedestroy(File *f)
{
	/* The two file payloads are static; nothing to release. */
	(void)f;
}

static void
fsend(Srv *s)
{
	if(s->tree != nil){
		freetree(s->tree);
		s->tree = nil;
	}
	fprint(2, "p9sample: server loop ended; tree released\n");
}

static void
fsopen(Req *r)
{
	FidState *st;

	if(r->fid->file == nil){
		respond(r, "missing file");
		return;
	}
	if((r->fid->file->mode & DMDIR) == 0){
		st = mallocz(sizeof *st, 1);
		if(st == nil){
			respond(r, "out of memory");
			return;
		}
		st->id = ++sessionid;
		r->fid->aux = st;
		fprint(2, "p9sample: open fid=%lud file=%s session=%d\n",
			r->fid->fid, r->fid->file->name, st->id);
	}
	respond(r, nil);
}

static void
fsread(Req *r)
{
	FidState *st;
	FileData *fd;

	st = r->fid->aux;
	if(st == nil){
		respond(r, "read without an open session");
		return;
	}
	fd = r->fid->file->aux;
	if(fd == nil){
		respond(r, "synthetic file has no payload");
		return;
	}
	st->reads++;
	if(strcmp(fd->kind, "text") == 0)
		readstr(r, fd->data);
	else
		readbuf(r, fd->data, fd->len);
	respond(r, nil);
}

static void
fsdestroyfid(Fid *f)
{
	FidState *st;

	st = f->aux;
	if(st != nil){
		fprint(2, "p9sample: Tclunk cleanup fid=%lud session=%d reads=%d\n",
			f->fid, st->id, st->reads);
		free(st);
		f->aux = nil;
	}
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

static void
cleanup(void)
{
	if(unmount(nil, mountpt) < 0)
		fprint(2, "p9sample: unmount %s: %r\n", mountpt);
	if(remove("/srv/p9sample") < 0)
		fprint(2, "p9sample: remove /srv/p9sample: %r\n");
	sleep(150);
	if(made_mountpt && remove(mountpt) < 0)
		fprint(2, "p9sample: remove mountpoint %s: %r\n", mountpt);
}

void
threadmain(int argc, char **argv)
{
	char path[128], buf[128], raw[32];
	long n, m;
	int fd, rc;

	(void)argc;
	(void)argv;
	fs.tree = alloctree(nil, nil, DMDIR|0777, filedestroy);
	if(fs.tree == nil)
		sysfatal("alloctree: %r");
	if(createfile(fs.tree->root, "hello", nil, 0444, &hellodata) == nil)
		sysfatal("create hello: %r");
	if(createfile(fs.tree->root, "blob", nil, 0444, &blob) == nil)
		sysfatal("create blob: %r");
	fs.open = fsopen;
	fs.read = fsread;
	fs.destroyfid = fsdestroyfid;
	fs.end = fsend;

	made_mountpt = ensuremount(mountpt);
	threadpostmountsrv(&fs, srvname, mountpt, MREPL|MCREATE);
	rc = 0;

	snprint(path, sizeof path, "%s/hello", mountpt);
	fd = open(path, OREAD);
	if(fd < 0){
		fprint(2, "p9sample: open %s: %r\n", path);
		rc = 1;
	}else{
		n = readall(fd, buf, sizeof buf - 1);
		close(fd);
		if(n < 0){
			fprint(2, "p9sample: read %s: %r\n", path);
			rc = 1;
		}else{
			buf[n] = '\0';
			print("hello read (%ld bytes): %s", n, buf);
			if(n != hellodata.len || strcmp(buf, hellotext) != 0)
				rc = 1;
		}
	}

	snprint(path, sizeof path, "%s/blob", mountpt);
	fd = open(path, OREAD);
	if(fd < 0){
		fprint(2, "p9sample: open %s: %r\n", path);
		rc = 1;
	}else{
		n = readall(fd, raw, sizeof raw);
		close(fd);
		if(n < 0){
			fprint(2, "p9sample: read %s: %r\n", path);
			rc = 1;
		}else{
			m = n == blob.len && memcmp(raw, blobdata, blob.len) == 0;
			print("blob read (%ld bytes): bytes-match=%ld\n", n, m);
			if(m == 0)
				rc = 1;
		}
	}

	snprint(path, sizeof path, "%s/hello", mountpt);
	fd = open(path, OWRITE);
	if(fd >= 0){
		close(fd);
		fprint(2, "p9sample: read-only open unexpectedly succeeded\n");
		rc = 1;
	}else
		print("read-only write open rejected: %r\n");

	cleanup();
	if(rc != 0)
		threadexits("p9sample");
	threadexits(nil);
}
