/*
 * c02.l01.typesizes - survey native scalar widths and print representative
 * values with the formats that match their types.
 */
#include <u.h>
#include <libc.h>

void
main(void)
{
	print("type      bytes  example\n");
	print("char      %-5d  %d\n", (int)sizeof(char), (int)'A');
	print("uchar     %-5d  %ud\n", (int)sizeof(uchar), (uchar)255);
	print("short     %-5d  %d\n", (int)sizeof(short), (short)-2);
	print("ushort    %-5d  %ud\n", (int)sizeof(ushort), (ushort)65535);
	print("int       %-5d  %d\n", (int)sizeof(int), 42);
	print("uint      %-5d  %ud\n", (int)sizeof(uint), 4000000000U);
	print("long      %-5d  %ld\n", (int)sizeof(long), 123456789L);
	print("ulong     %-5d  %lud\n", (int)sizeof(ulong), 4000000000UL);
	print("vlong     %-5d  %lld\n", (int)sizeof(vlong), (vlong)1 << 40);
	print("uvlong    %-5d  %llud\n", (int)sizeof(uvlong), (uvlong)1 << 40);
	print("uintptr   %-5d  %#p\n", (int)sizeof(uintptr), (void*)&main);
	print("Rune      %-5d  %C\n", (int)sizeof(Rune), (Rune)0x03bb);
	exits(nil);
}
