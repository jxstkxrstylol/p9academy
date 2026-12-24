#ifndef PLAN9
#define _GNU_SOURCE
#endif

#include "port.h"

struct PFile {
#ifdef PLAN9
	Biobuf *bp;
#else
	FILE *fp;
#endif
	int err;
};

static char perrbuf[PORT_ERR_MAX];

void
port_clearerr(void)
{
	perrbuf[0] = '\0';
}

void
port_seterr(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
#ifdef PLAN9
	vsnprint(perrbuf, (int)sizeof perrbuf, (char *)fmt, ap);
#else
	vsnprintf(perrbuf, sizeof perrbuf, fmt, ap);
#endif
	va_end(ap);
	perrbuf[sizeof perrbuf - 1] = '\0';
}

void
port_seterr_os(const char *prefix)
{
#ifdef PLAN9
	char eb[ERRMAX];

	eb[0] = '\0';
	errstr(eb, (uint)sizeof eb);
	port_seterr("%s: %s", prefix, eb);
#else
	port_seterr("%s: %s", prefix, strerror(errno));
#endif
}

char *
port_errstr(void)
{
	if(perrbuf[0] == '\0')
		return "unknown error";
	return perrbuf;
}

void
port_warn(const char *fmt, ...)
{
	char buf[PORT_ERR_MAX * 2];
	va_list ap;

	va_start(ap, fmt);
#ifdef PLAN9
	vsnprint(buf, (int)sizeof buf, (char *)fmt, ap);
#else
	vsnprintf(buf, sizeof buf, fmt, ap);
#endif
	va_end(ap);
	buf[sizeof buf - 1] = '\0';
#ifdef PLAN9
	fprint(2, "%s\n", buf);
#else
	fprintf(stderr, "%s\n", buf);
#endif
}

void
port_fatal(const char *fmt, ...)
{
	char buf[PORT_ERR_MAX * 2];
	va_list ap;

	va_start(ap, fmt);
#ifdef PLAN9
	vsnprint(buf, (int)sizeof buf, (char *)fmt, ap);
#else
	vsnprintf(buf, sizeof buf, fmt, ap);
#endif
	va_end(ap);
	buf[sizeof buf - 1] = '\0';
#ifdef PLAN9
	sysfatal("%s", buf);
#else
	fprintf(stderr, "p9academy: %s\n", buf);
	exit(1);
#endif
}

#ifndef PLAN9
char *
smprint(const char *fmt, ...)
{
	va_list ap, aq;
	int n;
	char *s;

	va_start(ap, fmt);
	va_copy(aq, ap);
	n = vsnprintf(nil, 0, fmt, aq);
	va_end(aq);
	if(n < 0){
		va_end(ap);
		port_seterr("formatting failed");
		return nil;
	}
	s = malloc((unsigned long)n + 1);
	if(s == nil){
		va_end(ap);
		port_seterr("out of memory");
		return nil;
	}
	vsnprintf(s, (unsigned long)n + 1, fmt, ap);
	va_end(ap);
	return s;
}
#endif

PFile *
pfopen_read(const char *path)
{
	PFile *f;

	port_clearerr();
	f = malloc(sizeof *f);
	if(f == nil){
		port_seterr("out of memory opening %s", path);
		return nil;
	}
	f->err = 0;
#ifdef PLAN9
	f->bp = Bopen((char *)path, OREAD);
	if(f->bp == nil){
		port_seterr_os(path);
		free(f);
		return nil;
	}
#else
	f->fp = fopen(path, "rb");
	if(f->fp == nil){
		port_seterr_os(path);
		free(f);
		return nil;
	}
#endif
	return f;
}

char *
pfreadline(PFile *f, long *len)
{
	char *line;
	long n;

	if(len != nil)
		*len = 0;
	if(f == nil || f->err)
		return nil;
#ifdef PLAN9
	line = Brdstr(f->bp, '\n', 0);
	if(line == nil)
		return nil;
	n = (long)f->bp->rdline;
#else
	{
		size_t cap;
		ssize_t got;

		cap = 0;
		line = nil;
		got = getline(&line, &cap, f->fp);
		if(got < 0){
			if(ferror(f->fp)){
				f->err = 1;
				port_seterr_os("read error");
			}
			free(line);
			return nil;
		}
		n = (long)got;
	}
#endif
	if(n > 0 && line[n - 1] == '\n')
		line[--n] = '\0';
	if(n > 0 && line[n - 1] == '\r')
		line[--n] = '\0';
	if(len != nil)
		*len = n;
	return line;
}

int
pferror(PFile *f)
{
	return f != nil && f->err;
}

void
pfclose(PFile *f)
{
	if(f == nil)
		return;
#ifdef PLAN9
	Bterm(f->bp);
#else
	fclose(f->fp);
#endif
	free(f);
}

char *
p9readfile(const char *path, long maxlen, long *len)
{
	char *buf;
	long cap, total, n;
#ifdef PLAN9
	Biobuf *bp;
#else
	FILE *fp;
#endif

	if(len != nil)
		*len = 0;
	port_clearerr();
	cap = 8192;
	if(maxlen > 0 && cap > maxlen + 1)
		cap = maxlen + 1;
	buf = malloc((unsigned long)cap + 1);
	if(buf == nil){
		port_seterr("out of memory reading %s", path);
		return nil;
	}
	total = 0;
#ifdef PLAN9
	bp = Bopen((char *)path, OREAD);
	if(bp == nil){
		port_seterr_os(path);
		free(buf);
		return nil;
	}
	for(;;){
		if(total == cap){
			long ncap;
			char *nb;

			if(maxlen > 0 && total > maxlen){
				Bterm(bp);
				free(buf);
				port_seterr("%s: file exceeds %ld bytes", path, maxlen);
				return nil;
			}
			ncap = cap * 2;
			if(maxlen > 0 && ncap > maxlen + 1)
				ncap = maxlen + 1;
			if(ncap <= cap){
				Bterm(bp);
				free(buf);
				port_seterr("%s: file exceeds %ld bytes", path, maxlen);
				return nil;
			}
			nb = realloc(buf, (unsigned long)ncap + 1);
			if(nb == nil){
				Bterm(bp);
				free(buf);
				port_seterr("out of memory reading %s", path);
				return nil;
			}
			buf = nb;
			cap = ncap;
		}
		n = Bread(bp, buf + total, cap - total);
		if(n < 0){
			port_seterr_os(path);
			Bterm(bp);
			free(buf);
			return nil;
		}
		if(n == 0)
			break;
		total += n;
		if(maxlen > 0 && total > maxlen){
			Bterm(bp);
			free(buf);
			port_seterr("%s: file exceeds %ld bytes", path, maxlen);
			return nil;
		}
	}
	Bterm(bp);
#else
	fp = fopen(path, "rb");
	if(fp == nil){
		port_seterr_os(path);
		free(buf);
		return nil;
	}
	for(;;){
		if(total == cap){
			long ncap;
			char *nb;

			if(maxlen > 0 && total > maxlen){
				fclose(fp);
				free(buf);
				port_seterr("%s: file exceeds %ld bytes", path, maxlen);
				return nil;
			}
			ncap = cap * 2;
			if(maxlen > 0 && ncap > maxlen + 1)
				ncap = maxlen + 1;
			if(ncap <= cap){
				fclose(fp);
				free(buf);
				port_seterr("%s: file exceeds %ld bytes", path, maxlen);
				return nil;
			}
			nb = realloc(buf, (unsigned long)ncap + 1);
			if(nb == nil){
				fclose(fp);
				free(buf);
				port_seterr("out of memory reading %s", path);
				return nil;
			}
			buf = nb;
			cap = ncap;
		}
		n = (long)fread(buf + total, 1, (size_t)(cap - total), fp);
		if(n <= 0){
			if(ferror(fp)){
				port_seterr_os(path);
				fclose(fp);
				free(buf);
				return nil;
			}
			break;
		}
		total += n;
		if(maxlen > 0 && total > maxlen){
			fclose(fp);
			free(buf);
			port_seterr("%s: file exceeds %ld bytes", path, maxlen);
			return nil;
		}
	}
	fclose(fp);
#endif
	buf[total] = '\0';
	if(len != nil)
		*len = total;
	return buf;
}

int
p9writefile(const char *path, const char *data, long len)
{
	long off, n;

	port_clearerr();
	if(len < 0){
		port_seterr("%s: invalid length", path);
		return -1;
	}
#ifdef PLAN9
	{
		int fd, rc;

		fd = create((char *)path, OWRITE, 0666);
		if(fd < 0){
			port_seterr_os(path);
			return -1;
		}
		off = 0;
		while(off < len){
			n = write(fd, (char *)data + off, len - off);
			if(n <= 0){
				port_seterr_os(path);
				close(fd);
				return -1;
			}
			off += n;
		}
		rc = close(fd);
		if(rc < 0){
			port_seterr_os(path);
			return -1;
		}
		return 0;
	}
#else
	{
		FILE *fp;
		int failed;

		fp = fopen(path, "wb");
		if(fp == nil){
			port_seterr_os(path);
			return -1;
		}
		failed = 0;
		off = 0;
		while(off < len){
			n = (long)fwrite(data + off, 1, (size_t)(len - off), fp);
			if(n <= 0){
				failed = 1;
				break;
			}
			off += n;
		}
		if(fflush(fp) != 0)
			failed = 1;
		if(fclose(fp) != 0)
			failed = 1;
		if(failed){
			port_seterr_os(path);
			return -1;
		}
		return 0;
	}
#endif
}

int
p9exists(const char *path)
{
#ifdef PLAN9
	Dir *d;

	d = dirstat((char *)path);
	if(d == nil)
		return 0;
	free(d);
	return 1;
#else
	struct stat st;

	return stat(path, &st) == 0;
#endif
}

int
p9isdir(const char *path)
{
#ifdef PLAN9
	Dir *d;
	int ok;

	d = dirstat((char *)path);
	if(d == nil)
		return 0;
	ok = (d->mode & DMDIR) != 0;
	free(d);
	return ok;
#else
	struct stat st;

	if(stat(path, &st) != 0)
		return 0;
	return S_ISDIR(st.st_mode) ? 1 : 0;
#endif
}

int
p9mkdir(const char *path)
{
#ifdef PLAN9
	Dir *d;
	int fd;

	d = dirstat((char *)path);
	if(d != nil){
		int isdir;

		isdir = (d->mode & DMDIR) != 0;
		free(d);
		if(isdir)
			return 0;
		port_seterr("%s: exists and is not a directory", path);
		return -1;
	}
	fd = create((char *)path, OREAD, DMDIR | 0775);
	if(fd < 0){
		d = dirstat((char *)path);
		if(d != nil){
			int isdir;

			isdir = (d->mode & DMDIR) != 0;
			free(d);
			if(isdir)
				return 0;
		}
		port_seterr_os(path);
		return -1;
	}
	if(close(fd) < 0){
		port_seterr_os(path);
		return -1;
	}
	return 0;
#else
	if(mkdir(path, 0775) == 0)
		return 0;
	if(errno == EEXIST && p9isdir(path))
		return 0;
	port_seterr_os(path);
	return -1;
#endif
}

int
p9mkdirall(const char *path)
{
	char buf[PORT_PATH_MAX];
	int i, n;

	n = (int)strlen(path);
	if(n <= 0){
		port_seterr("empty directory path");
		return -1;
	}
	if(n >= (int)sizeof buf){
		port_seterr("directory path too long: %s", path);
		return -1;
	}
	memcpy(buf, path, n + 1);
	while(n > 1 && buf[n - 1] == '/')
		buf[--n] = '\0';
	for(i = 1; i < n; i++){
		if(buf[i] != '/')
			continue;
		buf[i] = '\0';
		if(buf[0] != '\0' && p9mkdir(buf) < 0){
			buf[i] = '/';
			return -1;
		}
		buf[i] = '/';
	}
	return p9mkdir(buf);
}

int
p9mkdir_for_file(const char *path)
{
	char buf[PORT_PATH_MAX];
	char *slash;
	int n;

	n = (int)strlen(path);
	if(n <= 0 || n >= (int)sizeof buf){
		port_seterr("invalid state path");
		return -1;
	}
	memcpy(buf, path, n + 1);
	slash = strrchr(buf, '/');
	if(slash == nil)
		return 0;
	if(slash == buf)
		return 0;
	*slash = '\0';
	return p9mkdirall(buf);
}

int
p9path_safe_relative(const char *path)
{
	const char *p, *q;

	if(path == nil || path[0] == '\0')
		return 0;
	if(path[0] == '/' || path[0] == '\\')
		return 0;
	p = path;
	while(*p != '\0'){
		q = p;
		while(*q != '\0' && *q != '/')
			q++;
		if(q == p)
			return 0;
		if((q - p == 1 && p[0] == '.') ||
		   (q - p == 2 && p[0] == '.' && p[1] == '.'))
			return 0;
		if(*q == '\0')
			break;
		p = q + 1;
		if(*p == '\0')
			return 0;
	}
	return 1;
}

char *
p9path_join(const char *a, const char *b)
{
	unsigned long na, nb;
	char *s;

	if(a == nil || b == nil)
		return nil;
	na = (unsigned long)strlen(a);
	nb = (unsigned long)strlen(b);
	s = malloc(na + nb + 2);
	if(s == nil){
		port_seterr("out of memory joining path");
		return nil;
	}
	memcpy(s, a, na);
	if(na > 0 && a[na - 1] != '/')
		s[na++] = '/';
	memcpy(s + na, b, nb);
	s[na + nb] = '\0';
	return s;
}

int
p9valid_utf8(const char *s, long len)
{
	const unsigned char *u, *end;

	u = (const unsigned char *)s;
	end = u + len;
	while(u < end){
		if(*u < 0x80){
			if(*u == 0)
				return 0;
			u++;
		}else if(*u >= 0xC2 && *u <= 0xDF){
			if(end - u < 2 || (u[1] & 0xC0) != 0x80)
				return 0;
			u += 2;
		}else if(*u == 0xE0){
			if(end - u < 3 || u[1] < 0xA0 || u[1] > 0xBF || (u[2] & 0xC0) != 0x80)
				return 0;
			u += 3;
		}else if((*u >= 0xE1 && *u <= 0xEC) || (*u >= 0xEE && *u <= 0xEF)){
			if(end - u < 3 || (u[1] & 0xC0) != 0x80 || (u[2] & 0xC0) != 0x80)
				return 0;
			u += 3;
		}else if(*u == 0xED){
			if(end - u < 3 || u[1] < 0x80 || u[1] > 0x9F || (u[2] & 0xC0) != 0x80)
				return 0;
			u += 3;
		}else if(*u == 0xF0){
			if(end - u < 4 || u[1] < 0x90 || u[1] > 0xBF || (u[2] & 0xC0) != 0x80 || (u[3] & 0xC0) != 0x80)
				return 0;
			u += 4;
		}else if(*u >= 0xF1 && *u <= 0xF3){
			if(end - u < 4 || (u[1] & 0xC0) != 0x80 || (u[2] & 0xC0) != 0x80 || (u[3] & 0xC0) != 0x80)
				return 0;
			u += 4;
		}else if(*u == 0xF4){
			if(end - u < 4 || u[1] < 0x80 || u[1] > 0x8F || (u[2] & 0xC0) != 0x80 || (u[3] & 0xC0) != 0x80)
				return 0;
			u += 4;
		}else
			return 0;
	}
	return 1;
}


long
p9today(void)
{
	long t;

	t = (long)time(nil);
	if(t < 0)
		return 0;
	return t / 86400;
}

int
p9run_command(char **argv, const char *workdir, const char *outpath,
	int *exitcode, char *err, int errlen)
{
	if(err != nil && errlen > 0)
		err[0] = '\0';
	if(exitcode != nil)
		*exitcode = 1;
	if(argv == nil || argv[0] == nil || outpath == nil){
		if(err != nil)
			snprint(err, errlen, "invalid command invocation");
		return -1;
	}
#ifdef PLAN9
	{
		int pid, fd;
		Waitmsg *w;

		pid = rfork(RFPROC|RFFDG);
		if(pid < 0){
			if(err != nil)
				snprint(err, errlen, "%s", port_errstr());
			return -1;
		}
		if(pid == 0){
			if(workdir != nil && chdir((char*)workdir) < 0)
				exits("workdir");
			fd = create((char*)outpath, OWRITE, 0666);
			if(fd < 0)
				exits("output");
			dup(fd, 1);
			dup(fd, 2);
			if(fd > 2)
				close(fd);
			exec(argv[0], argv);
			exits("exec");
		}
		w = wait();
		if(w == nil){
			port_seterr_os("wait for child");
			if(err != nil)
				snprint(err, errlen, "%s", port_errstr());
			return -1;
		}
		if(w->msg != nil && w->msg[0] != '\0')
			*exitcode = 1;
		else
			*exitcode = 0;
		free(w);
		return 0;
	}
#else
	{
		int pid, fd, st;
		char obuf[PORT_PATH_MAX];

		snprint(obuf, sizeof obuf, "%s", outpath);
		pid = fork();
		if(pid < 0){
			snprint(err != nil ? err : nil, err != nil ? errlen : 0,
				"fork: %s", strerror(errno));
			return -1;
		}
		if(pid == 0){
			if(workdir != nil && chdir(workdir) < 0)
				_exit(126);
			fd = open(obuf, O_WRONLY | O_CREAT | O_TRUNC, 0666);
			if(fd < 0)
				_exit(126);
			if(dup2(fd, 1) < 0 || dup2(fd, 2) < 0)
				_exit(126);
			if(fd > 2)
				close(fd);
			execvp(argv[0], argv);
			_exit(127);
		}
		if(waitpid(pid, &st, 0) < 0){
			if(err != nil && errlen > 0)
				snprint(err, errlen, "waitpid: %s", strerror(errno));
			return -1;
		}
		if(WIFEXITED(st))
			*exitcode = WEXITSTATUS(st);
		else if(WIFSIGNALED(st))
			*exitcode = 128 + WTERMSIG(st);
		else
			*exitcode = 1;
		return 0;
	}
#endif
}

int
p9remove(const char *path)
{
	if(path == nil || path[0] == '\0')
		return 0;
#ifdef PLAN9
	if(remove((char*)path) < 0){
		if(p9exists(path))
			return -1;
	}
	return 0;
#else
	if(remove(path) == 0 || errno == ENOENT)
		return 0;
	port_seterr_os(path);
	return -1;
#endif
}

int
p9rmdir(const char *path)
{
	if(path == nil || path[0] == '\0')
		return 0;
#ifdef PLAN9
	if(remove((char*)path) < 0){
		if(p9exists(path))
			return -1;
	}
	return 0;
#else
	if(rmdir(path) == 0 || errno == ENOENT)
		return 0;
	port_seterr_os(path);
	return -1;
#endif
}
