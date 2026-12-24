/*
 * c12.l01.fcalltrace - decode one raw 9P2000 message from a fixture.
 *
 * The fixture is read from the named file, checked for a plausible length,
 * and converted with convM2S before any Fcall fields are inspected.
 */
#include <u.h>
#include <libc.h>
#include <fcall.h>

static char *
typename(int t)
{
	switch(t){
	case Tversion: return "Tversion";
	case Rversion: return "Rversion";
	case Tattach:  return "Tattach";
	case Rattach:  return "Rattach";
	case Twalk:    return "Twalk";
	case Rwalk:    return "Rwalk";
	case Topen:    return "Topen";
	case Ropen:    return "Ropen";
	case Tread:    return "Tread";
	case Rread:    return "Rread";
	case Tclunk:   return "Tclunk";
	case Rclunk:   return "Rclunk";
	default:       return "unknown";
	}
}

void
main(int argc, char **argv)
{
	Fcall f;
	uchar *buf, *p;
	long n, size;
	int fd, msize;

	if(argc != 2){
		fprint(2, "usage: %s message.bin\n", argv0);
		exits("usage");
	}
	fd = open(argv[1], OREAD);
	if(fd < 0)
		sysfatal("open %s: %r", argv[1]);
	buf = malloc(8192);
	if(buf == nil)
		sysfatal("malloc: %r");
	n = read(fd, buf, 8192);
	close(fd);
	if(n < 4)
		sysfatal("short fixture: %ld bytes", n);
	msize = buf[0] | buf[1] << 8 | buf[2] << 16 | (uint)buf[3] << 24;
	if(msize < 4 || msize > n)
		sysfatal("bad message length %d for %ld-byte fixture", msize, n);
	if(convM2S(buf, (uint)msize, &f) != msize)
		sysfatal("convM2S rejected the message");
	print("size=%d type=%s(%d) tag=%d fid=%d\n", msize,
		typename(f.type), f.type, f.tag, f.fid);
	if(f.type == Tversion)
		print("msize=%ud version=\"%s\"\n", f.msize, f.version);
	if(f.type == Tread)
		print("offset=%lld count=%ud\n", f.offset, f.count);
	p = buf;
	(void)p;
	free(buf);
	exits(nil);
}
