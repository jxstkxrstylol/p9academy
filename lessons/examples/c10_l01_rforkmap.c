/*
 * c10.l01.rforkmap - print what a child shares or copies after rfork.
 */
#include <u.h>
#include <libc.h>

static int sharedcount = 1;

void
main(void)
{
	int pid, fd;
	char msg[32];

	fd = open("/env/user", OREAD);
	if(fd < 0)
		print("parent: open /env/user: %r\n");
	sharedcount = 1;
	pid = rfork(RFPROC|RFFDG|RFNAMEG|RFENVG|RFNOTEG);
	if(pid < 0)
		sysfatal("rfork: %r");
	if(pid == 0){
		sharedcount = 99;
		print("child:  pid %d sharedcount %d fd %d\n", getpid(), sharedcount, fd);
		if(fd >= 0)
			close(fd);
		exits(nil);
	}
	waitpid();
	close(fd);
	print("parent: pid %d sharedcount %d (copy-on-write memory)\n",
		getpid(), sharedcount);
	(void)msg;
	exits(nil);
}
