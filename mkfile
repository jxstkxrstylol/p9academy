</$objtype/mkfile

TARG=p9academy
BIN=/$objtype/bin
OFILES=\
	main.$O\
	lesson.$O\
	progress.$O\
	port.$O\
	playground.$O\
	ui.$O\
	gfx_p9.$O\

HFILES=\
	port.h\
	gfx.h\
	dat.h\
	fns.h\

CFLAGS=$CFLAGS -DPLAN9

</sys/src/cmd/mkone
