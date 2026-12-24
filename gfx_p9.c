/*
 * gfx_p9.c - native 9front libdraw backend for the shared P9 Academy UI.
 *
 * This file is the only place on 9front that knows about libdraw,
 * libthread, the mouse device, or the keyboard device.  It maps the
 * small gfx.h contract onto a rio window and reports mouse, wheel,
 * keyboard, resize, and delete events back to main.c/ui.c.
 *
 * The shared UI talks in window-local coordinates: (0,0) is the top-left
 * of the drawable area.  A Plan 9 window's Image coordinates can start at
 * any point on the screen, so every primitive adds screen->r.min here.
 */
#include "port.h"
#include <thread.h>
#include <draw.h>
#include <mouse.h>
#include <keyboard.h>
#include "gfx.h"

int p9academy_main(int argc, char **argv);

enum {
	NColImage = 64,
	NPending = 16,
	ScrollUpBit = 1 << 3,	/* 9front mouse wheel up, button 4 */
	ScrollDownBit = 1 << 4	/* 9front mouse wheel down, button 5 */
};

typedef struct ColImage ColImage;
struct ColImage {
	GfxColor c;
	Image *img;
};

static int started;
static Mousectl *mc;
static Keyboardctl *kc;

static ColImage colimages[NColImage];
static int ncolimage;

static GfxEvent pending[NPending];
static int pendhead;
static int pendtail;
static int npending;

static int lastbuttons;
static int kbdmods;

/* Offscreen frame buffer, recreated whenever rio reports a new size. */
static Image *back;
static int back_w, back_h;

/*
 * The animation tick helper blocks on timerstart while the UI is settled
 * and only sleeps in 16ms steps while timeractive is set.  This keeps an
 * idle window at zero periodic wakeups without relying on a nonexistent
 * nbsleep() in libthread or libc.
 */
static Channel *timerstart;
static Channel *timertick;
static volatile int timeractive;
static int timerrunning;
static int timerready;

#ifndef EBUFSIZE
#define EBUFSIZE 256
#endif

static void
seterr(char *errbuf, int errlen, const char *msg)
{
	if(errbuf == nil || errlen <= 0)
		return;
	if(msg == nil || msg[0] == '\0')
		msg = "graphics initialization failed";
	strncpy(errbuf, (char*)msg, errlen - 1);
	errbuf[errlen - 1] = '\0';
}

static void
copyerrstr(char *dst, int dstlen, const char *fallback)
{
	char ebuf[EBUFSIZE];

	ebuf[0] = '\0';
	errstr(ebuf, sizeof ebuf);
	if(ebuf[0] != '\0')
		seterr(dst, dstlen, ebuf);
	else
		seterr(dst, dstlen, fallback);
}

/*
 * Solid-color images are one replicated pixel in the screen's channel
 * format.  The palette in gfx.h uses 0xRRGGBBAA, the same numeric
 * convention libdraw uses for colors.
 */
static Image *
colimage(GfxColor c)
{
	int i;
	Image *im;

	for(i = 0; i < ncolimage; i++)
		if(colimages[i].c == c)
			return colimages[i].img;
	if(screen == nil || display == nil)
		return nil;
	if(ncolimage >= NColImage){
		/* Animated color blends are unbounded; recycle old solid images. */
		for(i = 0; i < ncolimage; i++){
			if(colimages[i].img != nil){
				freeimage(colimages[i].img);
				colimages[i].img = nil;
			}
		}
		ncolimage = 0;
	}
	im = allocimage(display, Rect(0, 0, 1, 1), screen->chan, 1, (ulong)c);
	if(im == nil)
		return nil;
	colimages[ncolimage].c = c;
	colimages[ncolimage].img = im;
	ncolimage++;
	return im;
}

/* Fill a rectangle in back-buffer coordinates. */
static void
fillabs(int gx, int gy, int w, int h, GfxColor c)
{
	Image *im;

	if(back == nil || w <= 0 || h <= 0)
		return;
	im = colimage(c);
	if(im == nil)
		return;
	draw(back, Rect(gx, gy, gx + w, gy + h), im, nil, ZP);
}

static void
free_backbuffer(void)
{
	if(back != nil){
		freeimage(back);
		back = nil;
	}
	back_w = 0;
	back_h = 0;
}

static int
resize_backbuffer(void)
{
	Image *nb;
	int w, h;

	if(screen == nil || display == nil)
		return -1;
	w = Dx(screen->r);
	h = Dy(screen->r);
	if(w < 1 || h < 1)
		return -1;
	if(back != nil && back_w == w && back_h == h)
		return 0;
	nb = allocimage(display, Rect(0, 0, w, h), screen->chan, 0, DNofill);
	if(nb == nil)
		return -1;
	if(back != nil)
		freeimage(back);
	back = nb;
	back_w = w;
	back_h = h;
	return 0;
}

static void
timerproc(void *arg)
{
	(void)arg;
	for(;;){
		recvul(timerstart);
		while(timeractive){
			sleep(16);
			if(timeractive)
				nbsendul(timertick, 1);
		}
	}
}

static void
timer_start(void)
{
	if(!timerready)
		return;
	timeractive = 1;
	if(!timerrunning){
		timerrunning = 1;
		nbsendul(timerstart, 1);
	}
}

static void
timer_stop(void)
{
	timeractive = 0;
	timerrunning = 0;
}

int
gfx_init(const char *title, int width, int height, char *errbuf, int errlen)
{
	(void)width;
	(void)height;
	if(started)
		return 0;
	if(errbuf != nil && errlen > 0)
		errbuf[0] = '\0';
	ncolimage = 0;
	pendhead = 0;
	pendtail = 0;
	npending = 0;
	lastbuttons = 0;
	kbdmods = 0;

	if(initdraw(nil, nil,
		title != nil ? (char*)title : "P9 Academy") < 0){
		copyerrstr(errbuf, errlen,
			"cannot connect to the 9front display (is rio running?)");
		return -1;
	}
	mc = initmouse(nil, screen);
	if(mc == nil){
		copyerrstr(errbuf, errlen, "cannot open mouse");
		closedisplay(display);
		display = nil;
		screen = nil;
		return -1;
	}
	kc = initkeyboard(nil);
	if(kc == nil){
		copyerrstr(errbuf, errlen, "cannot open keyboard");
		closemouse(mc);
		mc = nil;
		closedisplay(display);
		display = nil;
		screen = nil;
		return -1;
	}
	if(resize_backbuffer() < 0){
		copyerrstr(errbuf, errlen, "cannot allocate offscreen draw image");
		closekeyboard(kc);
		kc = nil;
		closemouse(mc);
		mc = nil;
		closedisplay(display);
		display = nil;
		screen = nil;
		return -1;
	}
	if(!timerready){
		timerstart = chancreate(sizeof(ulong), 1);
		timertick = chancreate(sizeof(ulong), 1);
		if(timerstart != nil && timertick != nil){
			proccreate(timerproc, nil, 32 * 1024);
			timerready = 1;
		}
	}
	timeractive = 0;
	timerrunning = 0;
	started = 1;
	return 0;
}

void
gfx_shutdown(void)
{
	int i;

	if(!started)
		return;
	timer_stop();
	free_backbuffer();
	if(kc != nil){
		closekeyboard(kc);
		kc = nil;
	}
	if(mc != nil){
		closemouse(mc);
		mc = nil;
	}
	for(i = 0; i < ncolimage; i++){
		if(colimages[i].img != nil){
			freeimage(colimages[i].img);
			colimages[i].img = nil;
		}
	}
	ncolimage = 0;
	if(display != nil){
		closedisplay(display);
		display = nil;
	}
	screen = nil;
	npending = 0;
	pendhead = 0;
	pendtail = 0;
	started = 0;
}

int
gfx_width(void)
{
	if(back != nil)
		return Dx(back->r);
	return screen != nil ? Dx(screen->r) : 0;
}

int
gfx_height(void)
{
	if(back != nil)
		return Dy(back->r);
	return screen != nil ? Dy(screen->r) : 0;
}

int
gfx_font_height(void)
{
	return font != nil ? font->height : 0;
}

int
gfx_font_ascent(void)
{
	return font != nil ? font->ascent : 0;
}

int
gfx_text_nwidth(const char *s, int n)
{
	if(s == nil || n <= 0 || font == nil)
		return 0;
	return stringnwidth(font, (char*)s, n);
}

int
gfx_text_width(const char *s)
{
	if(s == nil || font == nil)
		return 0;
	return stringwidth(font, (char*)s);
}

void
gfx_clear(GfxColor color)
{
	if(!started || back == nil)
		return;
	fillabs(0, 0, Dx(back->r), Dy(back->r), color);
}

void
gfx_fill(int x, int y, int w, int h, GfxColor color)
{
	if(!started || back == nil || w <= 0 || h <= 0)
		return;
	fillabs(x, y, w, h, color);
}

void
gfx_frame(int x, int y, int w, int h, GfxColor color, int thick)
{
	int t;

	if(!started || back == nil || w <= 0 || h <= 0)
		return;
	t = thick < 1 ? 1 : thick;
	if(2 * t >= w || 2 * t >= h){
		fillabs(x, y, w, h, color);
		return;
	}
	fillabs(x, y, w, t, color);
	fillabs(x, y + h - t, w, t, color);
	fillabs(x, y + t, t, h - 2 * t, color);
	fillabs(x + w - t, y + t, t, h - 2 * t, color);
}

void
gfx_fill_round_rect(int x, int y, int w, int h, int r, GfxColor color)
{
	Image *im;

	if(!started || back == nil || w <= 0 || h <= 0)
		return;
	if(r > (w - 1) / 2)
		r = (w - 1) / 2;
	if(r > (h - 1) / 2)
		r = (h - 1) / 2;
	if(r <= 0){
		gfx_fill(x, y, w, h, color);
		return;
	}
	im = colimage(color);
	if(im == nil)
		return;
	/*
	 * A rounded rectangle is the union of two crossing rectangles and
	 * four full corner circles.  fillellipse avoids any ambiguity in arc
	 * angle orientation across libdraw implementations.
	 */
	if(w > 2 * r)
		draw(back, Rect(x + r, y, x + w - r, y + h), im, nil, ZP);
	if(h > 2 * r)
		draw(back, Rect(x, y + r, x + w, y + h - r), im, nil, ZP);
	fillellipse(back, Pt(x + r, y + r), r, r, im, ZP);
	fillellipse(back, Pt(x + w - r - 1, y + r), r, r, im, ZP);
	fillellipse(back, Pt(x + r, y + h - r - 1), r, r, im, ZP);
	fillellipse(back, Pt(x + w - r - 1, y + h - r - 1), r, r, im, ZP);
}

static void
corner_ellipse(Rectangle save, Rectangle quadrant, Point c, int r, Image *im)
{
	if(rectclip(&quadrant, save))
		replclipr(back, back->repl, quadrant);
	else
		replclipr(back, back->repl,
			Rect(back->r.min.x, back->r.min.y,
				back->r.min.x, back->r.min.y));
	ellipse(back, c, r, r, 0, im, ZP);
}

void
gfx_stroke_round_rect(int x, int y, int w, int h, int r, int thick,
	GfxColor color)
{
	Rectangle save;
	Image *im;
	int t, xx, yy, ww, hh, rr;

	if(!started || back == nil || w <= 0 || h <= 0)
		return;
	if(thick < 1)
		thick = 1;
	if(r > (w - 1) / 2)
		r = (w - 1) / 2;
	if(r > (h - 1) / 2)
		r = (h - 1) / 2;
	if(r <= 0){
		gfx_frame(x, y, w, h, color, thick);
		return;
	}
	if(2 * thick >= w || 2 * thick >= h){
		gfx_fill(x, y, w, h, color);
		return;
	}
	im = colimage(color);
	if(im == nil)
		return;
	save = back->clipr;
	for(t = 0; t < thick; t++){
		xx = x + t;
		yy = y + t;
		ww = w - 2 * t;
		hh = h - 2 * t;
		rr = r - t;
		if(rr <= 0){
			fillabs(xx, yy, ww, 1, color);
			fillabs(xx, yy + hh - 1, ww, 1, color);
			fillabs(xx, yy, 1, hh, color);
			fillabs(xx + ww - 1, yy, 1, hh, color);
			continue;
		}
		/* Clip each full circle outline to its outward corner quadrant. */
		corner_ellipse(save, Rect(xx, yy, xx + rr, yy + rr),
			Pt(xx + rr, yy + rr), rr, im);
		corner_ellipse(save, Rect(xx + ww - rr, yy, xx + ww, yy + rr),
			Pt(xx + ww - rr - 1, yy + rr), rr, im);
		corner_ellipse(save, Rect(xx, yy + hh - rr, xx + rr, yy + hh),
			Pt(xx + rr, yy + hh - rr - 1), rr, im);
		corner_ellipse(save,
			Rect(xx + ww - rr, yy + hh - rr, xx + ww, yy + hh),
			Pt(xx + ww - rr - 1, yy + hh - rr - 1), rr, im);
		if(ww > 2 * rr){
			fillabs(xx + rr, yy, ww - 2 * rr, 1, color);
			fillabs(xx + rr, yy + hh - 1, ww - 2 * rr, 1, color);
		}
		if(hh > 2 * rr){
			fillabs(xx, yy + rr, 1, hh - 2 * rr, color);
			fillabs(xx + ww - 1, yy + rr, 1, hh - 2 * rr, color);
		}
	}
	replclipr(back, back->repl, save);
}

void
gfx_line(int x1, int y1, int x2, int y2, GfxColor color)
{
	Image *im;

	if(!started || back == nil)
		return;
	im = colimage(color);
	if(im == nil)
		return;
	line(back, Pt(x1, y1), Pt(x2, y2),
		Endsquare, Endsquare, 0, im, ZP);
}

void
gfx_textn(int x, int y, const char *s, int n, GfxColor color)
{
	Image *im;

	if(!started || back == nil || font == nil || s == nil || n <= 0)
		return;
	im = colimage(color);
	if(im == nil)
		return;
	stringn(back, Pt(x, y), im, ZP, font, (char*)s, n);
}

void
gfx_text(int x, int y, const char *s, GfxColor color)
{
	if(s == nil)
		return;
	gfx_textn(x, y, s, (int)strlen((char*)s), color);
}

/*
 * Native libdraw uses the single font installed by initdraw.  All roles map
 * onto that font so layout code above gfx.h remains identical to the Linux
 * backend, which has separate proportional, bold, heading, and mono faces.
 */
int
gfx_font_height_role(int role)
{
	(void)role;
	return gfx_font_height();
}

int
gfx_font_ascent_role(int role)
{
	(void)role;
	return gfx_font_ascent();
}

int
gfx_text_nwidth_role(int role, const char *s, int n)
{
	(void)role;
	return gfx_text_nwidth(s, n);
}

int
gfx_text_width_role(int role, const char *s)
{
	(void)role;
	return gfx_text_width(s);
}

void
gfx_textn_role(int x, int y, const char *s, int n, GfxColor color, int role)
{
	(void)role;
	gfx_textn(x, y, s, n, color);
}

void
gfx_text_role(int x, int y, const char *s, GfxColor color, int role)
{
	(void)role;
	gfx_text(x, y, s, color);
}

void
gfx_set_clip(int x, int y, int w, int h)
{
	Rectangle r, cr;

	if(!started || back == nil)
		return;
	if(w < 0)
		w = 0;
	if(h < 0)
		h = 0;
	r = Rect(x, y, x + w, y + h);
	cr = r;
	if(rectclip(&cr, back->r)){
		replclipr(back, back->repl, cr);
	}else{
		/* An empty clip rectangle inside the back buffer. */
		replclipr(back, back->repl,
			Rect(back->r.min.x, back->r.min.y,
				back->r.min.x, back->r.min.y));
	}
}

void
gfx_reset_clip(void)
{
	if(!started || back == nil)
		return;
	replclipr(back, back->repl, back->r);
}

void
gfx_present(void)
{
	if(!started || display == nil || screen == nil || back == nil)
		return;
	replclipr(back, back->repl, back->r);
	draw(screen, screen->r, back, nil, ZP);
	flushimage(display, 1);
}

unsigned long
gfx_now_ms(void)
{
	vlong ns;

	ns = nsec();
	return (unsigned long)(ns / 1000000LL);
}

static void
queue_event(int type, int x, int y, int button, int buttons, int delta,
	unsigned int key)
{
	GfxEvent ev;

	if(npending >= NPending)
		return;
	memset(&ev, 0, sizeof ev);
	ev.type = type;
	ev.x = x;
	ev.y = y;
	ev.button = button;
	ev.buttons = buttons;
	ev.delta = delta;
	ev.key = key;
	ev.mods = kbdmods;
	pending[pendtail] = ev;
	pendtail = (pendtail + 1) % NPending;
	npending++;
}

static int
dequeue_event(GfxEvent *ev)
{
	if(npending <= 0)
		return 0;
	*ev = pending[pendhead];
	pendhead = (pendhead + 1) % NPending;
	npending--;
	return 1;
}

/*
 * Translate one 9front Mouse message into one or more GfxEvents.
 * 9front button bits 1, 2, and 4 are left, middle, and right; bits 8
 * and 16 are the wheel pulses.  Mouse messages report the whole button
 * mask, so presses and releases are found by comparing with the last
 * mask.
 */
static void
mouse_events(Mouse *m)
{
	int lx, ly, old, cur, down, up, pushed;

	lx = m->xy.x - screen->r.min.x;
	ly = m->xy.y - screen->r.min.y;
	old = lastbuttons;
	cur = m->buttons;
	down = cur & ~old;
	up = old & ~cur;
	lastbuttons = cur;
	pushed = 0;

	if((down & ScrollUpBit) != 0){
		queue_event(GfxEvWheel, lx, ly, 0, cur & 7, -1, 0);
		pushed++;
	}
	if((down & ScrollDownBit) != 0){
		queue_event(GfxEvWheel, lx, ly, 0, cur & 7, 1, 0);
		pushed++;
	}
	if((down & 1) != 0){
		queue_event(GfxEvMouseDown, lx, ly, 1, cur & 7, 0, 0);
		pushed++;
	}
	if((up & 1) != 0){
		queue_event(GfxEvMouseUp, lx, ly, 1, cur & 7, 0, 0);
		pushed++;
	}
	if((down & 2) != 0){
		queue_event(GfxEvMouseDown, lx, ly, 2, cur & 7, 0, 0);
		pushed++;
	}
	if((up & 2) != 0){
		queue_event(GfxEvMouseUp, lx, ly, 2, cur & 7, 0, 0);
		pushed++;
	}
	if((down & 4) != 0){
		queue_event(GfxEvMouseDown, lx, ly, 3, cur & 7, 0, 0);
		pushed++;
	}
	if((up & 4) != 0){
		queue_event(GfxEvMouseUp, lx, ly, 3, cur & 7, 0, 0);
		pushed++;
	}
	if(pushed == 0)
		queue_event(GfxEvMouseMove, lx, ly, 0, cur & 7, 0, 0);
}

static int
key_code(Rune r, unsigned int *out)
{
	switch(r){
	case Kup:
		*out = GKeyUp;
		return 1;
	case Kdown:
		*out = GKeyDown;
		return 1;
	case Kleft:
		*out = GKeyLeft;
		return 1;
	case Kright:
		*out = GKeyRight;
		return 1;
	case Khome:
		*out = GKeyHome;
		return 1;
	case Kend:
		*out = GKeyEnd;
		return 1;
	case Kpgup:
		*out = GKeyPageUp;
		return 1;
	case Kpgdown:
		*out = GKeyPageDown;
		return 1;
	case Kdel:
		*out = GKeyDelete;
		return 1;
	case Kesc:
		*out = GKeyEscape;
		return 1;
	case Kbs:
		*out = GKeyBackspace;
		return 1;
	case '\n':
	case '\r':
		*out = GKeyEnter;
		return 1;
	case '\t':
		*out = GKeyTab;
		return 1;
	}
	if(r >= 0x20 && r < 0x7f){
		*out = (unsigned int)r;
		return 1;
	}
	return 0;
}

static int
p9_wait_event(GfxEvent *ev, int timeout_ms)
{
	Alt alts[5];
	Mouse m;
	Rune r;
	int one, idx, usetimer;
	unsigned int key;

	memset(ev, 0, sizeof *ev);
	if(!started || mc == nil || kc == nil || screen == nil || back == nil){
		ev->type = GfxEvQuit;
		return 1;
	}
	usetimer = timeout_ms > 0 && timerready;
	if(usetimer)
		timer_start();
	else
		timer_stop();
	if(dequeue_event(ev))
		return 1;
	if(timeout_ms == 0)
		return 0;
	for(;;){
		memset(&m, 0, sizeof m);
		r = 0;
		one = 0;
		alts[0].c = mc->c;
		alts[0].v = &m;
		alts[0].op = CHANRCV;
		alts[1].c = mc->resizec;
		alts[1].v = &one;
		alts[1].op = CHANRCV;
		alts[2].c = kc->c;
		alts[2].v = &r;
		alts[2].op = CHANRCV;
		if(usetimer){
			alts[3].c = timertick;
			alts[3].v = &one;
			alts[3].op = CHANRCV;
			alts[4].c = nil;
			alts[4].v = nil;
			alts[4].op = CHANEND;
		}else{
			alts[3].c = nil;
			alts[3].v = nil;
			alts[3].op = CHANEND;
		}

		idx = alt(alts);
		if(usetimer && idx == 3)
			return 0;
		if(idx == 0){
			mouse_events(&m);
			if(dequeue_event(ev))
				return 1;
			continue;
		}
		if(idx == 1){
			if(getwindow(display, Refnone) < 0){
				ev->type = GfxEvQuit;
				return 1;
			}
			mc->image = screen;
			if(resize_backbuffer() < 0){
				ev->type = GfxEvQuit;
				return 1;
			}
			ev->type = GfxEvResize;
			ev->x = gfx_width();
			ev->y = gfx_height();
			return 1;
		}
		if(idx == 2){
			if(r == Kshift){
				kbdmods ^= GfxModShift;
				continue;
			}
			if(r == Kctl){
				kbdmods ^= GfxModCtrl;
				continue;
			}
			if(r == Kalt){
				kbdmods ^= GfxModAlt;
				continue;
			}
			if(r == Kscrolloneup){
				ev->type = GfxEvWheel;
				ev->delta = -1;
				return 1;
			}
			if(r == Kscrollonedown){
				ev->type = GfxEvWheel;
				ev->delta = 1;
				return 1;
			}
			if(key_code(r, &key)){
				ev->type = GfxEvKey;
				ev->key = key;
				ev->mods = kbdmods;
				return 1;
			}
			continue;
		}
		ev->type = GfxEvQuit;
		return 1;
	}
}

void
gfx_wait_event(GfxEvent *ev)
{
	(void)p9_wait_event(ev, -1);
}

int
gfx_wait_event_timeout(GfxEvent *ev, int timeout_ms)
{
	if(timeout_ms <= 0)
		return p9_wait_event(ev, 0);
	return p9_wait_event(ev, timeout_ms);
}

void
threadmain(int argc, char **argv)
{
	int rc;

	rc = p9academy_main(argc, argv);
	threadexitsall(rc == 0 ? nil : "p9academy");
}
