/*
 * playground.c - editable native code buffer runner for the shared UI.
 *
 * On Linux the buffer is compiled with gcc and executed as a local child.
 * On 9front the buffer is compiled with 6c and linked with 6l, the native
 * architecture tools for amd64.  Source, object, binary, and captured logs
 * live in a per-process directory under /tmp and are removed afterwards.
 * Compiler diagnostics and program output are copied into the Playground
 * state so the UI never needs to know about temporary files.
 */
#include "fns.h"

#ifdef PLAN9
static const char default_code[] =
	"#include <u.h>\n"
	"#include <libc.h>\n"
	"\n"
	"void\n"
	"main(void)\n"
	"{\n"
	"\tint i, sum;\n"
	"\n"
	"\tsum = 0;\n"
	"\tfor(i = 1; i <= 10; i++)\n"
	"\t\tsum += i;\n"
	"\tprint(\"sum 1..10 = %d\\n\", sum);\n"
	"\texits(nil);\n"
	"}\n";
#else
static const char default_code[] =
	"#include <stdio.h>\n"
	"\n"
	"int\n"
	"main(void)\n"
	"{\n"
	"    int i, sum;\n"
	"\n"
	"    sum = 0;\n"
	"    for(i = 1; i <= 10; i++)\n"
	"        sum += i;\n"
	"    printf(\"sum 1..10 = %d\\n\", sum);\n"
	"    return 0;\n"
	"}\n";
#endif

const char *
playground_toolchain_name(void)
{
#ifdef PLAN9
	return "6c + 6l";
#else
	return "gcc";
#endif
}

const char *
playground_default_code(void)
{
	return default_code;
}

void
playground_init(Playground *pg)
{
	int n;

	memset(pg, 0, sizeof *pg);
	n = (int)strlen(default_code);
	if(n >= (int)sizeof pg->code)
		n = (int)sizeof pg->code - 1;
	memcpy(pg->code, default_code, (unsigned long)n);
	pg->code[n] = '\0';
	pg->len = n;
	pg->cursor = n;
	pg->anchor = n;
	pg->has_sel = 0;
	pg->top = 0;
	pg->ran = 0;
	pg->ok = 0;
	pg->exitcode = 0;
}

static void
copy_out(char *dst, int cap, const char *src)
{
	int n;

	if(dst == nil || cap <= 0)
		return;
	if(src == nil){
		dst[0] = '\0';
		return;
	}
	n = (int)strlen(src);
	if(n >= cap)
		n = cap - 1;
	if(n > 0)
		memcpy(dst, src, (unsigned long)n);
	dst[n] = '\0';
}

#ifdef PLAN9
static void
append_out(char *dst, int cap, const char *src)
{
	int n, m;

	if(dst == nil || cap <= 0 || src == nil || src[0] == '\0')
		return;
	n = (int)strlen(dst);
	if(n >= cap - 1)
		return;
	m = (int)strlen(src);
	if(n + m >= cap)
		m = cap - 1 - n;
	if(m > 0)
		memcpy(dst + n, src, (unsigned long)m);
	dst[n + m] = '\0';
}

#endif

static void
read_log(const char *path, char *dst, int cap)
{
	char *text;
	long len;

	text = p9readfile(path, P9_OUT_MAX, &len);
	if(text == nil){
		dst[0] = '\0';
		return;
	}
	copy_out(dst, cap, text);
	free(text);
}

static void
cleanup_files(const char *srcpath, const char *objpath, const char *progpath,
	const char *cclog, const char *linklog, const char *runlog,
	const char *tmpdir)
{
	if(srcpath != nil)
		(void)p9remove(srcpath);
	if(objpath != nil)
		(void)p9remove(objpath);
	if(progpath != nil)
		(void)p9remove(progpath);
	if(cclog != nil)
		(void)p9remove(cclog);
	if(linklog != nil)
		(void)p9remove(linklog);
	if(runlog != nil)
		(void)p9remove(runlog);
	if(tmpdir != nil)
		(void)p9rmdir(tmpdir);
}

int
playground_run(Playground *pg, char *err, int errlen)
{
	char tmpdir[64];
	char srcpath[PORT_PATH_MAX];
	char objpath[PORT_PATH_MAX];
	char progpath[PORT_PATH_MAX];
	char cclog[PORT_PATH_MAX];
	char linklog[PORT_PATH_MAX];
	char runlog[PORT_PATH_MAX];
	char shellerr[P9_ERROR_MAX];
	char *argv[12];
	int code, rc, pid;
#ifdef PLAN9
	char *linkargv[8];
#endif

	if(err != nil && errlen > 0)
		err[0] = '\0';
	if(pg == nil)
		return -1;
	pg->ran = 1;
	pg->ok = 0;
	pg->exitcode = 1;
	pg->compiler_out[0] = '\0';
	pg->out[0] = '\0';
	pg->err[0] = '\0';
	if(pg->len <= 0){
		pg->ok = 0;
		copy_out(pg->err, (int)sizeof pg->err, "The code buffer is empty.");
		if(err != nil && errlen > 0)
			copy_out(err, errlen, pg->err);
		return 0;
	}
	pid = (int)getpid();
	snprint(tmpdir, sizeof tmpdir, "/tmp/p9academy-pg-%d", pid);
	if(p9mkdirall(tmpdir) < 0){
		snprint(pg->err, sizeof pg->err, "Could not create %.60s: %.120s",
			tmpdir, port_errstr());
		if(err != nil && errlen > 0)
			copy_out(err, errlen, pg->err);
		return -1;
	}
	snprint(srcpath, sizeof srcpath, "%s/main.c", tmpdir);
	if(p9writefile(srcpath, pg->code, pg->len) < 0){
		snprint(pg->err, sizeof pg->err, "Could not write source: %s",
			port_errstr());
		cleanup_files(srcpath, nil, nil, nil, nil, nil, tmpdir);
		if(err != nil && errlen > 0)
			copy_out(err, errlen, pg->err);
		return -1;
	}
	snprint(progpath, sizeof progpath, "%s/prog", tmpdir);
	snprint(cclog, sizeof cclog, "%s/cc.log", tmpdir);
	snprint(linklog, sizeof linklog, "%s/ld.log", tmpdir);
	snprint(runlog, sizeof runlog, "%s/run.log", tmpdir);
	snprint(objpath, sizeof objpath, "%s/main.6", tmpdir);

	argv[0] = "gcc";
	argv[1] = "-O0";
	argv[2] = "-Wall";
	argv[3] = "-Wextra";
	argv[4] = "-std=c99";
	argv[5] = "-o";
	argv[6] = progpath;
	argv[7] = srcpath;
	argv[8] = nil;
	shellerr[0] = '\0';
	code = 1;
#ifdef PLAN9
	argv[0] = "6c";
	argv[1] = "-o";
	argv[2] = objpath;
	argv[3] = srcpath;
	argv[4] = nil;
	rc = p9run_command(argv, tmpdir, cclog, &code, shellerr,
		(int)sizeof shellerr);
	if(rc == 0 && code == 0){
		read_log(cclog, pg->compiler_out, (int)sizeof pg->compiler_out);
		linkargv[0] = "6l";
		linkargv[1] = "-o";
		linkargv[2] = progpath;
		linkargv[3] = objpath;
		linkargv[4] = nil;
		rc = p9run_command(linkargv, tmpdir, linklog, &code, shellerr,
			(int)sizeof shellerr);
		if(rc == 0){
			char linkbuf[P9_OUT_MAX];

			read_log(linklog, linkbuf, (int)sizeof linkbuf);
			if(linkbuf[0] != '\0'){
				if(pg->compiler_out[0] != '\0')
					append_out(pg->compiler_out,
						(int)sizeof pg->compiler_out, "\n");
				append_out(pg->compiler_out,
					(int)sizeof pg->compiler_out, linkbuf);
			}
		}
	}else if(rc == 0)
		read_log(cclog, pg->compiler_out, (int)sizeof pg->compiler_out);
#else
	rc = p9run_command(argv, tmpdir, cclog, &code, shellerr,
		(int)sizeof shellerr);
	if(rc == 0)
		read_log(cclog, pg->compiler_out, (int)sizeof pg->compiler_out);
#endif
	if(rc < 0){
		copy_out(pg->err, (int)sizeof pg->err,
			shellerr[0] != '\0' ? shellerr : "could not start compiler");
		pg->exitcode = 1;
		cleanup_files(srcpath, objpath, progpath, cclog, linklog, runlog, tmpdir);
		if(err != nil && errlen > 0)
			copy_out(err, errlen, pg->err);
		return -1;
	}
	if(code != 0){
		pg->ok = 0;
		pg->exitcode = code;
		if(pg->compiler_out[0] == '\0')
			snprint(pg->compiler_out, sizeof pg->compiler_out,
				"compiler exited with status %d\n", code);
		cleanup_files(srcpath, objpath, progpath, cclog, linklog, runlog, tmpdir);
		return 0;
	}
	argv[0] = progpath;
	argv[1] = nil;
	shellerr[0] = '\0';
	rc = p9run_command(argv, tmpdir, runlog, &code, shellerr,
		(int)sizeof shellerr);
	if(rc < 0){
		copy_out(pg->err, (int)sizeof pg->err,
			shellerr[0] != '\0' ? shellerr : "could not execute compiled program");
		pg->ok = 0;
		pg->exitcode = 1;
		cleanup_files(srcpath, objpath, progpath, cclog, linklog, runlog, tmpdir);
		if(err != nil && errlen > 0)
			copy_out(err, errlen, pg->err);
		return -1;
	}
	read_log(runlog, pg->out, (int)sizeof pg->out);
	pg->exitcode = code;
	pg->ok = code == 0;
	cleanup_files(srcpath, objpath, progpath, cclog, linklog, runlog, tmpdir);
	return 0;
}
