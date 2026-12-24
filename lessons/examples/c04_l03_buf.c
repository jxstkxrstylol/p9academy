/*
 * c04.l03.buf - explicit-length byte buffer with bounded growth and rune counts.
 */
#include <u.h>
#include <libc.h>

typedef struct Buf Buf;
struct Buf {
	uchar *data;
	long len;
	long cap;
	long max;
};

static void
bufinit(Buf *b, long max)
{
	b->data = nil;
	b->len = 0;
	b->cap = 0;
	b->max = max;
}

static void
buffree(Buf *b)
{
	if(b == nil)
		return;
	free(b->data);
	b->data = nil;
	b->len = 0;
	b->cap = 0;
}

static int
bufreserve(Buf *b, long extra)
{
	long need, ncap;
	uchar *nd;

	if(b == nil || extra < 0 || b->len < 0 || b->len > b->max ||
	   extra > b->max - b->len){
		werrstr("buffer limit exceeded");
		return -1;
	}
	need = b->len + extra;
	if(need <= b->cap)
		return 0;
	ncap = b->cap > 0 ? b->cap : 8;
	while(ncap < need){
		if(ncap > b->max / 2){
			ncap = b->max;
			break;
		}
		ncap *= 2;
	}
	if(ncap < need)
		ncap = need;
	nd = realloc(b->data, (ulong)ncap);
	if(nd == nil){
		werrstr("out of memory growing buffer to %ld bytes", ncap);
		return -1;
	}
	b->data = nd;
	b->cap = ncap;
	return 0;
}

static int
bufadd(Buf *b, void *src, long n)
{
	if(n < 0 || (n > 0 && src == nil)){
		werrstr("bad append argument");
		return -1;
	}
	if(bufreserve(b, n) < 0)
		return -1;
	if(n > 0)
		memmove(b->data + b->len, src, n);
	b->len += n;
	return 0;
}

static int
bufrunes(Buf *b, long *nr, long *bad)
{
	char tmp[UTFmax + 1];
	Rune r;
	long off, n, k, runes, badbytes;

	if(b == nil || (b->len > 0 && b->data == nil) || nr == nil || bad == nil){
		werrstr("bad rune-count argument");
		return -1;
	}
	runes = 0;
	badbytes = 0;
	for(off = 0; off < b->len; off += n){
		k = b->len - off;
		if(k > UTFmax)
			k = UTFmax;
		memmove(tmp, b->data + off, k);
		tmp[k] = '\0';
		n = chartorune(&r, tmp);
		if(n <= 0)
			n = 1;
		if(r == Runeerror && n == 1)
			badbytes++;
		else
			runes++;
	}
	*nr = runes;
	*bad = badbytes;
	return 0;
}

void
main(void)
{
	Buf b;
	char raw[] = { 'a', 'b', '\0', 'c', 'd' };
	char save[20];
	char big[50];
	long runes, bad, oldlen, oldcap;
	int intact, keep;

	bufinit(&b, 64);
	if(bufadd(&b, raw, sizeof raw) < 0)
		sysfatal("append raw: %r");
	print("after raw: len=%ld cap=%ld\n", b.len, b.cap);
	if(bufadd(&b, "λ→", strlen("λ→")) < 0)
		sysfatal("append utf: %r");
	print("after utf: len=%ld cap=%ld\n", b.len, b.cap);
	if(bufadd(&b, "0123456789", 10) < 0)
		sysfatal("append digits: %r");
	print("after digits: len=%ld cap=%ld\n", b.len, b.cap);

	if(bufrunes(&b, &runes, &bad) < 0)
		sysfatal("bufrunes: %r");
	print("bounded scan: runes=%ld bad=%ld embedded-nul-at=%ld\n",
		runes, bad, (long)((char*)memchr(b.data, '\0', 5) - (char*)b.data));

	oldlen = b.len;
	oldcap = b.cap;
	memmove(save, b.data, sizeof save);
	memset(big, 'Z', sizeof big);
	if(bufadd(&b, big, sizeof big) < 0)
		print("oversize append rejected: %r\n");
	intact = b.len == oldlen && b.cap == oldcap &&
		memcmp(save, b.data, sizeof save) == 0;
	print("old buffer preserved after rejection: len=%ld cap=%ld intact=%d\n",
		b.len, b.cap, intact);

	if(bufadd(&b, " grow-grow-abc", 14) < 0)
		sysfatal("append growth: %r");
	print("after growth: len=%ld cap=%ld\n", b.len, b.cap);
	if(bufrunes(&b, &runes, &bad) < 0)
		sysfatal("bufrunes 2: %r");
	print("final scan: runes=%ld bad=%ld\n", runes, bad);

	keep = b.data != nil && b.len == 34;
	buffree(&b);
	print("released=%d data=%p len=%ld cap=%ld\n",
		keep, (void*)b.data, b.len, b.cap);
	exits(nil);
}
