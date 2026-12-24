/*
 * c02.l02.runes - decode, count, and encode UTF text with native rune calls.
 */
#include <u.h>
#include <libc.h>

static void
show(char *label, char *s)
{
	char enc[UTFmax + 1];
	Rune r, back;
	int off, n, w, m, len;

	len = strlen(s);
	print("%s: bytes=%d runes=%d\n", label, len, utflen(s));
	off = 0;
	while(off < len){
		n = chartorune(&r, s + off);
		if(r == Runeerror && n == 1){
			print("  offset %d: invalid byte %#02X\n", off,
				(int)(uchar)s[off]);
			off += n;
			continue;
		}
		w = runetochar(enc, &r);
		enc[w] = '\0';
		m = chartorune(&back, enc);
		print("  offset %d: U+%04X bytes=%d runelen=%d encoded=%d roundtrip=%d\n",
			off, (int)r, n, runelen(r), w, m == w && back == r);
		off += n;
	}
}

void
main(void)
{
	char text[] = "λx→";

	show("text", text);
	print("first 2 bytes hold %d complete rune(s)\n", utfnlen(text, 2));
	print("first 3 bytes hold %d complete rune(s)\n", utfnlen(text, 3));
	show("broken", "a\xff" "b");
	exits(nil);
}
