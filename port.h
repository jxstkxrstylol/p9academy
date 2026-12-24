/*
 * port.h - thin portability layer shared by the 9front and Linux builds.
 *
 * On 9front (mkfile passes -DPLAN9) the native libc and bio(2) line reader
 * are used.  On Linux the standard C library supplies equivalent helpers.
 * Application logic above this layer uses only these names and native
 * Plan 9 conventions such as nil, error strings, and checked returns.
 */
#ifndef P9_PORT_H
#define P9_PORT_H

#ifdef PLAN9
#include <u.h>
#include <libc.h>
#include <stdarg.h>
#include <bio.h>
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#ifndef nil
#define nil ((void *)0)
#endif
#ifndef nelem
#define nelem(x) (sizeof(x) / sizeof((x)[0]))
#endif
#define snprint snprintf
#endif

#define PORT_PATH_MAX 1024
#define PORT_ERR_MAX 256

/*
 * Error channel.  port_seterr formats a message; port_seterr_os appends
 * the operating system's current error for prefix.  port_errstr returns
 * the most recent message (valid until the next port error call).
 */
void port_clearerr(void);
void port_seterr(const char *fmt, ...);
void port_seterr_os(const char *prefix);
char *port_errstr(void);

/* Diagnostics.  port_warn writes to standard error; port_fatal exits. */
void port_warn(const char *fmt, ...);
void port_fatal(const char *fmt, ...);

#ifndef PLAN9
char *smprint(const char *fmt, ...);
#endif

/* Line reader: returned lines are allocated and NUL-terminated. */
typedef struct PFile PFile;
PFile *pfopen_read(const char *path);
char *pfreadline(PFile *f, long *len);
int pferror(PFile *f);
void pfclose(PFile *f);

/*
 * Whole-file helpers.  p9readfile returns an allocated NUL-terminated
 * buffer and stores its byte length; maxlen <= 0 means no project limit.
 */
char *p9readfile(const char *path, long maxlen, long *len);
int p9writefile(const char *path, const char *data, long len);

/* Filesystem helpers, all using Plan 9-style 0 success / -1 failure. */
int p9exists(const char *path);
int p9isdir(const char *path);
int p9mkdir(const char *path);
int p9mkdirall(const char *path);
int p9mkdir_for_file(const char *path);
int p9remove(const char *path);	/* remove a file; missing files are tolerated */
int p9rmdir(const char *path);	/* remove an empty directory; missing is tolerated */

/*
 * Path safety: relative paths supplied by content may not be absolute and
 * may not contain "." or ".." components.  Returns 1 when safe.
 */
int p9path_safe_relative(const char *path);
char *p9path_join(const char *a, const char *b);

/* Validate UTF-8; returns 1 when valid.  Control ASCII is allowed. */
int p9valid_utf8(const char *s, long len);

/*
 * Local calendar helpers for study streaks.  p9today returns days since the
 * Unix epoch in UTC (or 0 when the clock is unavailable).
 */
long p9today(void);

/*
 * Run argv (nil-terminated) in workdir with stdout and stderr appended to
 * outpath.  Returns 0 when the child was created and waited for, storing its
 * exit status in *exitcode; returns -1 and fills err on setup/wait failure.
 * The child's exit code is 127 on Linux when exec itself fails; on 9front any
 * nonempty child status maps to 1.
 */
int p9run_command(char **argv, const char *workdir, const char *outpath,
	int *exitcode, char *err, int errlen);

#endif
