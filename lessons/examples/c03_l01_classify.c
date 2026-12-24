/*
 * c03.l01.classify - turn a native read result into one of three outcomes.
 */
#include <u.h>
#include <libc.h>

enum {
	ReadData = 1,
	ReadEOF,
	ReadError
};

static int
classify(long n, int *kind)
{
	if(n < 0){
		*kind = ReadError;
		return -1;
	}
	if(n == 0){
		*kind = ReadEOF;
		return 0;
	}
	*kind = ReadData;
	return 0;
}

void
main(void)
{
	int kind, rc, i;
	long samples[] = { 1, 4096, 0, -1 };

	for(i = 0; i < nelem(samples); i++){
		rc = classify(samples[i], &kind);
		if(rc < 0)
			print("read %ld -> error (errstr preserved)\n", samples[i]);
		else if(kind == ReadEOF)
			print("read %ld -> end of file\n", samples[i]);
		else
			print("read %ld -> data: %ld byte(s)\n", samples[i], samples[i]);
	}
	exits(nil);
}
