/*
 * c10.l02.execwait - rfork, execl, wait messages, and /proc status.
 */
#include <u.h>
#include <libc.h>

static void
readprocstatus(void)
{
	char path[64], buf[512];
	int fd;
	long n;

	snprint(path, sizeof path, "/proc/%d/status", getpid());
	fd = open(path, OREAD);
	if(fd < 0)
		sysfatal("open %s: %r", path);
	print("--- %s ---\n", path);
	for(;;){
		n = read(fd, buf, sizeof buf - 1);
		if(n < 0)
			sysfatal("read %s: %r", path);
		if(n == 0)
			break;
		buf[n] = '\0';
		print("%s", buf);
	}
	close(fd);
	print("--- end status ---\n");
}

static void
reap(char *label, int expectfail)
{
	Waitmsg *wm;
	char *status;
	int failed;

	wm = wait();
	if(wm == nil)
		sysfatal("wait for %s: %r", label);
	failed = wm->msg != nil && wm->msg[0] != '\0';
	status = failed ? wm->msg : "(success)";
	print("%s: pid=%d failed=%d msg=%s\n", label, wm->pid, failed, status);
	if(failed != expectfail){
		fprint(2, "%s: unexpected status %s\n", label, status);
		free(wm);
		exits("status");
	}
	free(wm);
}

void
main(void)
{
	int pid;

	readprocstatus();

	pid = rfork(RFPROC|RFFDG|RFNAMEG);
	if(pid < 0)
		sysfatal("rfork echo child: %r");
	if(pid == 0){
		execl("/bin/echo", "echo", "echo child", "ran", "exec", nil);
		fprint(2, "child: execl /bin/echo failed: %r\n");
		exits("exec-echo");
	}
	print("spawned echo child pid=%d\n", pid);
	reap("echo child", 0);

	pid = rfork(RFPROC|RFFDG);
	if(pid < 0)
		sysfatal("rfork failure child: %r");
	if(pid == 0){
		exits("planned-failure");
	}
	print("spawned failing child pid=%d\n", pid);
	reap("failing child", 1);

	exits(nil);
}
