/*
 * c04.l02.utf8 - bounded byte appends and UTF-aware truncation.
 */
#include <u.h>
#include <libc.h>

/*
 * Append s to dst[0..cap), maintaining *used and a terminating NUL.
 * On failure the old string and *used are unchanged.
 */
static int
appendstr(char *dst, long cap, long *used, char *s)
{
	long n;

	if(dst == nil || used == nil || s == nil){
		werrstr("nil argument to appendstr");
		return -1;
	}
	n = strlen(s);
	if(cap <= 0 || *used < 0 || *used >= cap || n >= cap - *used){
		werrstr("need %ld bytes with terminator, capacity is %ld",
			*used + n + 1, cap);
		return -1;
	}
	memmove(dst + *used, s, n + 1);
	*used += n;
	return 0;
}

/*
 * Copy at most maxrunes complete runes from src into dst, never splitting
 * a UTF-8 sequence.  Returns bytes stored, or -1 on invalid input.
 */
static long
utfprefix(char *dst, long cap, char *src, long maxrunes)
{
	char enc[UTFmax];
	char *base;
	Rune r;
	long used;
	int copied, n, w;

	if(dst == nil || src == nil || cap <= 0 || maxrunes < 0){
		werrstr("bad argument to utfprefix");
		return -1;
	}
	dst[0] = '\0';
	base = src;
	used = 0;
	copied = 0;
	while(copied < maxrunes && *src != '\0'){
		n = chartorune(&r, src);
		if(r == Runeerror && n == 1){
			dst[used] = '\0';
			werrstr("malformed UTF-8 at byte %ld", (long)(src - base));
			return -1;
		}
		w = runetochar(enc, &r);
		if(used + w >= cap)
			break;
		memmove(dst + used, enc, w);
		used += w;
		copied++;
		src += n;
	}
	dst[used] = '\0';
	return used;
}

void
main(void)
{
	char out[10], clip[10];
	long used, n;

	out[0] = '\0';
	used = 0;
	if(appendstr(out, sizeof out, &used, "λ") < 0 ||
	   appendstr(out, sizeof out, &used, "x") < 0 ||
	   appendstr(out, sizeof out, &used, "→") < 0)
		sysfatal("appendstr: %r");
	print("built \"%s\": bytes=%ld runes=%d\n", out, used, utflen(out));
	if(appendstr(out, sizeof out, &used, "12345") < 0)
		print("overflow rejected: %r\n");
	print("old value preserved: \"%s\"\n", out);
	if(appendstr(out, sizeof out, &used, "12") < 0)
		sysfatal("appendstr fit: %r");
	print("after fit: \"%s\": bytes=%ld\n", out, used);

	n = utfprefix(clip, sizeof clip, "λx→日本語", 5);
	if(n < 0)
		sysfatal("utfprefix: %r");
	print("clip cap=%d bytes=%ld runes=%d text=\"%s\"\n",
		(int)sizeof clip, n, utflen(clip), clip);

	if(utfprefix(clip, sizeof clip, "ok\xff" "bad", 10) < 0)
		print("invalid input rejected: %r\n");
	print("partial prefix kept: \"%s\"\n", clip);
	exits(nil);
}
