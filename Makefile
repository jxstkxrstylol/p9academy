# Linux native X11 build for P9 Academy.
# Shared sources (main.c, lesson.c, progress.c, port.c, playground.c, ui.c)
# are identical to the 9front build; gfx_x11.c is the Linux platform backend.
# Xft is used when available for anti-aliased proportional and monospace
# fonts; otherwise gfx_x11.c falls back to clean X11 core fonts.

CC = gcc
CFLAGS = -O2 -Wall -Wextra -std=c99 -D_DEFAULT_SOURCE
CPPFLAGS =
LDLIBS = -lX11

HAVE_XFT := $(shell pkg-config --exists xft 2>/dev/null && echo yes)
ifeq ($(HAVE_XFT),yes)
CFLAGS += -DUSE_XFT $(shell pkg-config --cflags xft)
LDLIBS += $(shell pkg-config --libs xft)
endif

OBJS = main.o lesson.o progress.o port.o playground.o ui.o gfx_x11.o

all: p9academy

p9academy: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDLIBS)

%.o: %.c port.h gfx.h dat.h fns.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

gfx_x11.o: gfx_x11.c port.h gfx.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -c gfx_x11.c -o gfx_x11.o

clean:
	rm -f $(OBJS) p9academy

.PHONY: all clean
