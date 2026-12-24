/*
 * gfx_x11.c - native Linux X11 backend for the shared P9 Academy UI.
 *
 * This file is the only place on Linux that knows about Xlib.  It maps the
 * small gfx.h contract onto a single X11 window.  When built with Xft it
 * loads proportional sans, bold, heading, small, and monospace anti-aliased
 * faces and falls back cleanly to a core X11 font if Xft or the fonts are
 * unavailable.  Horizontal tabs are expanded to four spaces before every
 * measurement and draw as a final safety net above the shared UI layer.
 */
#include "port.h"
#include <sys/select.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/Xatom.h>
#ifdef USE_XFT
#include <X11/Xft/Xft.h>
#endif

#include "gfx.h"

int p9academy_main(int argc, char **argv);

static Display *dpy;
static int scr;
static Window win;
static Pixmap back;
static int back_w, back_h;
static GC gc;
static XFontStruct *corefont;
static Colormap cmap;
static Atom wm_delete;
static int started;
static int W, H;
static int coreascent, coreheight;
static int xbuttons;

static int xft_ok;
#ifdef USE_XFT
static XftFont *xfont[GfxFontCount];
static int xfont_owned[GfxFontCount];
static XftDraw *xftdraw;
#endif

typedef struct ColorSlot ColorSlot;
struct ColorSlot {
	GfxColor color;
	unsigned long pixel;
};

#define NCOLORSLOT 64
static ColorSlot colors[NCOLORSLOT];
static int ncolorslot;
static int colornext;

#ifdef USE_XFT
typedef struct XftSlot XftSlot;
struct XftSlot {
	GfxColor color;
	XftColor xc;
	int used;
};
#define NXFTSLOT 64
static XftSlot xftslots[NXFTSLOT];
static int nxftslot;
static int xftnext;
#endif

static void
seterr(char *errbuf, int errlen, const char *msg)
{
	int n;

	if(errbuf == nil || errlen <= 0)
		return;
	if(msg == nil)
		msg = "graphics initialization failed";
	n = (int)strlen(msg);
	if(n >= errlen)
		n = errlen - 1;
	memcpy(errbuf, msg, (unsigned long)n);
	errbuf[n] = '\0';
}

static unsigned long
xpixel(GfxColor c)
{
	int i, slot;
	XColor xc;
	unsigned long px;

	for(i = 0; i < ncolorslot; i++)
		if(colors[i].color == c)
			return colors[i].pixel;
	xc.red = (unsigned short)(((c >> 24) & 0xff) * 257);
	xc.green = (unsigned short)(((c >> 16) & 0xff) * 257);
	xc.blue = (unsigned short)(((c >> 8) & 0xff) * 257);
	xc.flags = DoRed | DoGreen | DoBlue;
	if(XAllocColor(dpy, cmap, &xc))
		px = xc.pixel;
	else
		px = BlackPixel(dpy, scr);
	if(ncolorslot < NCOLORSLOT){
		slot = ncolorslot++;
	}else{
		slot = colornext;
		colornext = (colornext + 1) % NCOLORSLOT;
	}
	colors[slot].color = c;
	colors[slot].pixel = px;
	return px;
}

static void
setfg(GfxColor c)
{
	XSetForeground(dpy, gc, xpixel(c));
}

/*
 * Expand each tab to four ASCII spaces.  Returns s itself when no tab is
 * present, otherwise a pointer to stack (when it fits) or an allocated
 * buffer which the caller frees when it differs from s and stack.
 */
static char *
expand_tabs(const char *s, int n, char *stack, int stackcap, int *outn)
{
	int i, ntabs, len;
	char *dst, *heap;

	if(outn != nil)
		*outn = n;
	if(s == nil || n <= 0)
		return (char*)s;
	ntabs = 0;
	for(i = 0; i < n; i++)
		if(s[i] == '\t')
			ntabs++;
	if(ntabs == 0)
		return (char*)s;
	len = n + ntabs * 3;
	heap = nil;
	if(len + 1 <= stackcap)
		dst = stack;
	else{
		dst = malloc((unsigned long)len + 1);
		if(dst == nil)
			return (char*)s;
		heap = dst;
	}
	{
		int j = 0;

		for(i = 0; i < n; i++){
			if(s[i] == '\t'){
				dst[j++] = ' ';
				dst[j++] = ' ';
				dst[j++] = ' ';
				dst[j++] = ' ';
			}else
				dst[j++] = s[i];
		}
		dst[j] = '\0';
		if(outn != nil)
			*outn = j;
	}
	(void)heap;
	return dst;
}

static void
release_expanded(char *exp, const char *orig, char *stack)
{
	if(exp != orig && exp != stack)
		free(exp);
}

#ifdef USE_XFT
static const char *xft_names[GfxFontCount][4] = {
	{
		"DejaVu Sans:pixelsize=14:antialias=true:hinting=true",
		"Liberation Sans:pixelsize=14:antialias=true",
		"Noto Sans:pixelsize=14:antialias=true",
		"sans-serif:pixelsize=14:antialias=true"
	},
	{
		"DejaVu Sans:bold:pixelsize=14:antialias=true",
		"Liberation Sans:bold:pixelsize=14:antialias=true",
		"sans-serif:bold:pixelsize=14:antialias=true",
		nil
	},
	{
		"DejaVu Sans:bold:pixelsize=23:antialias=true",
		"Liberation Sans:bold:pixelsize=23:antialias=true",
		"sans-serif:bold:pixelsize=23:antialias=true",
		nil
	},
	{
		"DejaVu Sans:pixelsize=11:antialias=true",
		"Liberation Sans:pixelsize=11:antialias=true",
		"sans-serif:pixelsize=11:antialias=true",
		nil
	},
	{
		"DejaVu Sans Mono:pixelsize=13:antialias=true",
		"Liberation Mono:pixelsize=13:antialias=true",
		"DejaVu Sans Mono:pixelsize=13",
		"monospace:pixelsize=13:antialias=true"
	}
};

static int
load_xft_fonts(void)
{
	int r, i;

	for(r = 0; r < GfxFontCount; r++)
		xfont[r] = nil;
	for(r = 0; r < GfxFontCount; r++){
		for(i = 0; i < 4 && xft_names[r][i] != nil; i++){
			xfont[r] = XftFontOpenName(dpy, scr, xft_names[r][i]);
			if(xfont[r] != nil){
				xfont_owned[r] = 1;
				break;
			}
		}
		if(xfont[r] == nil){
			for(i = 0; i < r; i++){
				if(xfont[i] != nil && xfont_owned[i]){
					XftFontClose(dpy, xfont[i]);
					xfont[i] = nil;
					xfont_owned[i] = 0;
				}
			}
			return -1;
		}
	}
	xft_ok = 1;
	return 0;
}

static XftColor *
xftcolor(GfxColor c)
{
	int i, slot;
	XRenderColor xr;
	XftColor *out;

	for(i = 0; i < nxftslot; i++)
		if(xftslots[i].color == c && xftslots[i].used)
			return &xftslots[i].xc;
	if(nxftslot < NXFTSLOT){
		slot = nxftslot++;
	}else{
		slot = xftnext;
		xftnext = (xftnext + 1) % NXFTSLOT;
		if(xftslots[slot].used)
			XftColorFree(dpy, DefaultVisual(dpy, scr), cmap, &xftslots[slot].xc);
		xftslots[slot].used = 0;
	}
	xr.red = (unsigned short)(((c >> 24) & 0xff) * 257);
	xr.green = (unsigned short)(((c >> 16) & 0xff) * 257);
	xr.blue = (unsigned short)(((c >> 8) & 0xff) * 257);
	xr.alpha = 0xffff;
	out = &xftslots[slot].xc;
	if(!XftColorAllocValue(dpy, DefaultVisual(dpy, scr), cmap, &xr, out))
		return nil;
	xftslots[slot].color = c;
	xftslots[slot].used = 1;
	return out;
}
#endif

static int
load_core_font(void)
{
	static const char *candidates[] = {
		"10x20",
		"9x15",
		"-misc-fixed-medium-r-normal--14-120-120-75-75-c-70-iso10646-1",
		"-misc-fixed-medium-r-normal--14-*-*-*-*-*-*-*",
		"-misc-fixed-medium-r-normal--13-*-*-*-*-*-*-*",
		"fixed",
		"7x13",
		"6x13",
		nil
	};
	int i;

	for(i = 0; candidates[i] != nil; i++){
		corefont = XLoadQueryFont(dpy, candidates[i]);
		if(corefont != nil)
			return 0;
	}
	return -1;
}

static void
free_fonts(void)
{
#ifdef USE_XFT
	int r;

	if(xft_ok || xfont[0] != nil){
		for(r = 0; r < GfxFontCount; r++){
			if(xfont[r] != nil && xfont_owned[r]){
				XftFontClose(dpy, xfont[r]);
				xfont[r] = nil;
				xfont_owned[r] = 0;
			}
		}
	}
	xft_ok = 0;
#endif
	if(corefont != nil){
		XFreeFont(dpy, corefont);
		corefont = nil;
	}
}

static void
free_backbuffer(void)
{
#ifdef USE_XFT
	if(xftdraw != nil){
		XftDrawDestroy(xftdraw);
		xftdraw = nil;
	}
#endif
	if(back != 0 && dpy != nil){
		XFreePixmap(dpy, back);
		back = 0;
	}
	back_w = 0;
	back_h = 0;
}

/*
 * Allocate the single offscreen frame buffer and bind the Xft drawable to
 * it.  Every primitive draws into this pixmap; gfx_present blits it to the
 * window in one XCopyArea operation.
 */
static int
resize_backbuffer(void)
{
	Pixmap p;

	if(dpy == nil || win == 0 || W < 1 || H < 1)
		return -1;
	if(back != 0 && back_w == W && back_h == H)
		return 0;
	p = XCreatePixmap(dpy, win, (unsigned int)W, (unsigned int)H,
		(unsigned int)DefaultDepth(dpy, scr));
	if(p == 0)
		return -1;
#ifdef USE_XFT
	if(xftdraw != nil){
		XftDrawDestroy(xftdraw);
		xftdraw = nil;
	}
#endif
	if(back != 0)
		XFreePixmap(dpy, back);
	back = p;
	back_w = W;
	back_h = H;
#ifdef USE_XFT
	if(xft_ok){
		xftdraw = XftDrawCreate(dpy, back, DefaultVisual(dpy, scr), cmap);
		if(xftdraw == nil){
			/* Keep rendering with the core font if Xft cannot bind. */
			xft_ok = 0;
			free_fonts();
			if(load_core_font() < 0)
				return -1;
			coreascent = corefont->ascent;
			coreheight = corefont->ascent + corefont->descent;
			if(coreheight < 1)
				coreheight = 1;
			if(gc != 0)
				XSetFont(dpy, gc, corefont->fid);
		}
	}
#endif
	return 0;
}

static int
role_height(int role)
{
#ifdef USE_XFT
	if(xft_ok && role >= 0 && role < GfxFontCount && xfont[role] != nil)
		return xfont[role]->ascent + xfont[role]->descent;
#else
	(void)role;
#endif
	return coreheight;
}

static int
role_ascent(int role)
{
#ifdef USE_XFT
	if(xft_ok && role >= 0 && role < GfxFontCount && xfont[role] != nil)
		return xfont[role]->ascent;
#else
	(void)role;
#endif
	return coreascent;
}

int
gfx_init(const char *title, int width, int height, char *errbuf, int errlen)
{
	XSetWindowAttributes attrs;
	XSizeHints hints;
	XWindowAttributes wa;
	XClassHint chint;
#ifdef USE_XFT
	int i;
#endif

	if(started)
		return 0;
	if(errbuf != nil && errlen > 0)
		errbuf[0] = '\0';
	dpy = XOpenDisplay(nil);
	if(dpy == nil){
		seterr(errbuf, errlen, "cannot open X display (is DISPLAY set?)");
		return -1;
	}
	scr = DefaultScreen(dpy);
	cmap = DefaultColormap(dpy, scr);
	ncolorslot = 0;
	colornext = 0;
	xft_ok = 0;
#ifdef USE_XFT
	nxftslot = 0;
	xftnext = 0;
	for(i = 0; i < GfxFontCount; i++){
		xfont[i] = nil;
		xfont_owned[i] = 0;
	}
	for(i = 0; i < NXFTSLOT; i++)
		xftslots[i].used = 0;
#endif
	xbuttons = 0;
#ifdef USE_XFT
	if(load_xft_fonts() < 0){
		xft_ok = 0;
	}
#endif
	if(!xft_ok){
		if(load_core_font() < 0){
			seterr(errbuf, errlen, "cannot load X11 fonts (Xft or core fallback)");
			XCloseDisplay(dpy);
			dpy = nil;
			return -1;
		}
		coreascent = corefont->ascent;
		coreheight = corefont->ascent + corefont->descent;
		if(coreheight < 1)
			coreheight = 1;
	}
	if(width < 1)
		width = 1;
	if(height < 1)
		height = 1;
	W = width;
	H = height;

	attrs.background_pixel = BlackPixel(dpy, scr);
	attrs.border_pixel = BlackPixel(dpy, scr);
	attrs.event_mask = ExposureMask | KeyPressMask | ButtonPressMask |
		ButtonReleaseMask | PointerMotionMask | StructureNotifyMask |
		ButtonMotionMask | EnterWindowMask | LeaveWindowMask;
	win = XCreateWindow(dpy, RootWindow(dpy, scr), 0, 0,
		(unsigned int)W, (unsigned int)H, 0, CopyFromParent,
		InputOutput, CopyFromParent,
		CWBackPixel | CWBorderPixel | CWEventMask, &attrs);
	if(win == 0){
		seterr(errbuf, errlen, "XCreateWindow failed");
		free_fonts();
		XCloseDisplay(dpy);
		dpy = nil;
		return -1;
	}
	memset(&hints, 0, sizeof hints);
	hints.flags = PSize | PMinSize;
	hints.width = W;
	hints.height = H;
	hints.min_width = 240;
	hints.min_height = 180;
	XSetWMNormalHints(dpy, win, &hints);
	XStoreName(dpy, win, title != nil ? title : "P9 Academy");
	chint.res_name = "p9academy";
	chint.res_class = "P9Academy";
	XSetClassHint(dpy, win, &chint);
	wm_delete = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
	XSetWMProtocols(dpy, win, &wm_delete, 1);

	gc = XCreateGC(dpy, win, 0, nil);
	if(gc == 0){
		seterr(errbuf, errlen, "XCreateGC failed");
		XDestroyWindow(dpy, win);
		win = 0;
		free_fonts();
		XCloseDisplay(dpy);
		dpy = nil;
		return -1;
	}
	if(!xft_ok)
		XSetFont(dpy, gc, corefont->fid);
	XSetGraphicsExposures(dpy, gc, False);
	XMapWindow(dpy, win);
	XFlush(dpy);

	/* Pick up the actual geometry after the window manager maps us. */
	if(XGetWindowAttributes(dpy, win, &wa) != 0){
		if(wa.width > 0)
			W = wa.width;
		if(wa.height > 0)
			H = wa.height;
	}
	if(resize_backbuffer() < 0){
		seterr(errbuf, errlen, "cannot allocate offscreen back buffer");
		free_backbuffer();
		free_fonts();
		XFreeGC(dpy, gc);
		gc = 0;
		XDestroyWindow(dpy, win);
		win = 0;
		XCloseDisplay(dpy);
		dpy = nil;
		return -1;
	}
	started = 1;
	return 0;
}

void
gfx_shutdown(void)
{
#ifdef USE_XFT
	int i;
#endif

	if(!started)
		return;
	free_backbuffer();
#ifdef USE_XFT
	for(i = 0; i < nxftslot; i++){
		if(xftslots[i].used){
			XftColorFree(dpy, DefaultVisual(dpy, scr), cmap, &xftslots[i].xc);
			xftslots[i].used = 0;
		}
	}
	nxftslot = 0;
#endif
	if(gc != 0){
		XFreeGC(dpy, gc);
		gc = 0;
	}
	free_fonts();
	if(win != 0){
		XDestroyWindow(dpy, win);
		win = 0;
	}
	if(dpy != nil){
		XCloseDisplay(dpy);
		dpy = nil;
	}
	started = 0;
}

int
gfx_width(void)
{
	return W;
}

int
gfx_height(void)
{
	return H;
}

int
gfx_font_height(void)
{
	return role_height(GfxFontBody);
}

int
gfx_font_ascent(void)
{
	return role_ascent(GfxFontBody);
}

int
gfx_font_height_role(int role)
{
	if(role < 0 || role >= GfxFontCount)
		role = GfxFontBody;
	return role_height(role);
}

int
gfx_font_ascent_role(int role)
{
	if(role < 0 || role >= GfxFontCount)
		role = GfxFontBody;
	return role_ascent(role);
}

int
gfx_text_nwidth_role(int role, const char *s, int n)
{
	char stack[2048];
	char *exp;
	int en;

	if(s == nil || n <= 0)
		return 0;
	if(role < 0 || role >= GfxFontCount)
		role = GfxFontBody;
	exp = expand_tabs(s, n, stack, (int)sizeof stack, &en);
#ifdef USE_XFT
	if(xft_ok && xfont[role] != nil){
		XGlyphInfo gi;
		int w;

		memset(&gi, 0, sizeof gi);
		XftTextExtentsUtf8(dpy, xfont[role], (FcChar8*)exp, en, &gi);
		w = (int)gi.xOff;
		release_expanded(exp, s, stack);
		return w;
	}
#endif
	if(corefont == nil)
		return 0;
	{
		int w;

		w = XTextWidth(corefont, exp, en);
		release_expanded(exp, s, stack);
		return w;
	}
}

int
gfx_text_nwidth(const char *s, int n)
{
	return gfx_text_nwidth_role(GfxFontBody, s, n);
}

int
gfx_text_width_role(int role, const char *s)
{
	if(s == nil)
		return 0;
	return gfx_text_nwidth_role(role, s, (int)strlen(s));
}

int
gfx_text_width(const char *s)
{
	return gfx_text_width_role(GfxFontBody, s);
}

void
gfx_clear(GfxColor color)
{
	if(!started || back == 0)
		return;
	setfg(color);
	XFillRectangle(dpy, back, gc, 0, 0, (unsigned int)W, (unsigned int)H);
}

void
gfx_fill(int x, int y, int w, int h, GfxColor color)
{
	if(!started || back == 0 || w <= 0 || h <= 0)
		return;
	setfg(color);
	XFillRectangle(dpy, back, gc, x, y, (unsigned int)w, (unsigned int)h);
}

void
gfx_frame(int x, int y, int w, int h, GfxColor color, int thick)
{
	int t;

	if(!started || back == 0 || w <= 0 || h <= 0)
		return;
	t = thick < 1 ? 1 : thick;
	if(2 * t >= w || 2 * t >= h){
		gfx_fill(x, y, w, h, color);
		return;
	}
	setfg(color);
	XFillRectangle(dpy, back, gc, x, y, (unsigned int)w, (unsigned int)t);
	XFillRectangle(dpy, back, gc, x, y + h - t, (unsigned int)w, (unsigned int)t);
	XFillRectangle(dpy, back, gc, x, y + t, (unsigned int)t, (unsigned int)(h - 2 * t));
	XFillRectangle(dpy, back, gc, x + w - t, y + t, (unsigned int)t, (unsigned int)(h - 2 * t));
}

/*
 * Coverage (0..16) of corner pixel (i,j) by a quarter disc of radius r
 * centred at (c,c), using 4x4 samples in eighth-pixel units.
 */
static int
disc_cover(int i, int j, int c, int r)
{
	int sx, sy, dx, dy, n;

	n = 0;
	if(r <= 0)
		return 0;
	for(sy = 0; sy < 4; sy++){
		dy = 8 * c - (8 * j + 2 * sy + 1);
		for(sx = 0; sx < 4; sx++){
			dx = 8 * c - (8 * i + 2 * sx + 1);
			/* Samples past the centre lines are inside the straight part. */
			if(dx < 0 || dy < 0){
				if(dx <= 8 * r && dy <= 8 * r)
					n++;
			}else if(dx * dx + dy * dy <= 64 * r * r)
				n++;
		}
	}
	return n;
}

/* Blend one pixel; without Xft, round coverage to on or off. */
static void
blend_pixel(int x, int y, GfxColor color, int cov)
{
	if(cov <= 0)
		return;
#ifdef USE_XFT
	if(cov < 16 && xftdraw != nil){
		XftColor xc;
		unsigned int a;

		a = (unsigned int)cov * 0xffffU / 16U;
		xc.pixel = xpixel(color);
		xc.color.red = (unsigned short)(((color >> 24) & 0xff) * 257U * a / 0xffffU);
		xc.color.green = (unsigned short)(((color >> 16) & 0xff) * 257U * a / 0xffffU);
		xc.color.blue = (unsigned short)(((color >> 8) & 0xff) * 257U * a / 0xffffU);
		xc.color.alpha = (unsigned short)a;
		XftDrawRect(xftdraw, &xc, x, y, 1, 1);
		return;
	}
#endif
	if(cov >= 8){
		setfg(color);
		XDrawPoint(dpy, back, gc, x, y);
	}
}

/* Mirror the top-left corner into all four; t == 0 means filled. */
static void
round_corners(int x, int y, int w, int h, int r, int t, GfxColor color)
{
	int i, j, cov;

	for(j = 0; j < r; j++){
		for(i = 0; i < r; i++){
			cov = disc_cover(i, j, r, r);
			if(t > 0 && i >= t && j >= t)
				cov -= disc_cover(i - t, j - t, r - t, r - t);
			blend_pixel(x + i, y + j, color, cov);
			blend_pixel(x + w - 1 - i, y + j, color, cov);
			blend_pixel(x + i, y + h - 1 - j, color, cov);
			blend_pixel(x + w - 1 - i, y + h - 1 - j, color, cov);
		}
	}
}

static int
clamp_radius(int w, int h, int r)
{
	if(r > w / 2)
		r = w / 2;
	if(r > h / 2)
		r = h / 2;
	return r;
}

void
gfx_fill_round_rect(int x, int y, int w, int h, int r, GfxColor color)
{
	if(!started || back == 0 || w <= 0 || h <= 0)
		return;
	r = clamp_radius(w, h, r);
	if(r <= 0){
		gfx_fill(x, y, w, h, color);
		return;
	}
	gfx_fill(x + r, y, w - 2 * r, r, color);
	gfx_fill(x, y + r, w, h - 2 * r, color);
	gfx_fill(x + r, y + h - r, w - 2 * r, r, color);
	round_corners(x, y, w, h, r, 0, color);
}

void
gfx_stroke_round_rect(int x, int y, int w, int h, int r, int thick,
	GfxColor color)
{
	int t;

	if(!started || back == 0 || w <= 0 || h <= 0)
		return;
	t = thick < 1 ? 1 : thick;
	r = clamp_radius(w, h, r);
	if(r <= 0 || 2 * t >= w || 2 * t >= h){
		gfx_frame(x, y, w, h, color, t);
		return;
	}
	gfx_fill(x + r, y, w - 2 * r, t, color);
	gfx_fill(x + r, y + h - t, w - 2 * r, t, color);
	gfx_fill(x, y + r, t, h - 2 * r, color);
	gfx_fill(x + w - t, y + r, t, h - 2 * r, color);
	round_corners(x, y, w, h, r, t, color);
}

void
gfx_line(int x1, int y1, int x2, int y2, GfxColor color)
{
	if(!started || back == 0)
		return;
	setfg(color);
	XDrawLine(dpy, back, gc, x1, y1, x2, y2);
}

void
gfx_textn_role(int x, int y, const char *s, int n, GfxColor color, int role)
{
	char stack[2048];
	char *exp;
	int en;

	if(!started || s == nil || n <= 0)
		return;
	if(role < 0 || role >= GfxFontCount)
		role = GfxFontBody;
	exp = expand_tabs(s, n, stack, (int)sizeof stack, &en);
#ifdef USE_XFT
	if(xft_ok && xfont[role] != nil && xftdraw != nil){
		XftColor *xc;

		xc = xftcolor(color);
		if(xc != nil)
			XftDrawStringUtf8(xftdraw, xc, xfont[role], x,
				y + role_ascent(role), (FcChar8*)exp, en);
		release_expanded(exp, s, stack);
		return;
	}
#endif
	if(corefont == nil)
		return;
	if(back == 0)
		return;
	setfg(color);
	XSetFont(dpy, gc, corefont->fid);
	XDrawString(dpy, back, gc, x, y + coreascent, exp, en);
	release_expanded(exp, s, stack);
}

void
gfx_textn(int x, int y, const char *s, int n, GfxColor color)
{
	gfx_textn_role(x, y, s, n, color, GfxFontBody);
}

void
gfx_text_role(int x, int y, const char *s, GfxColor color, int role)
{
	if(s == nil)
		return;
	gfx_textn_role(x, y, s, (int)strlen(s), color, role);
}

void
gfx_text(int x, int y, const char *s, GfxColor color)
{
	gfx_text_role(x, y, s, color, GfxFontBody);
}

void
gfx_set_clip(int x, int y, int w, int h)
{
	XRectangle r;

	if(!started)
		return;
	if(w < 0)
		w = 0;
	if(h < 0)
		h = 0;
	r.x = (short)x;
	r.y = (short)y;
	r.width = (unsigned short)w;
	r.height = (unsigned short)h;
	XSetClipRectangles(dpy, gc, 0, 0, &r, 1, YXBanded);
#ifdef USE_XFT
	if(xftdraw != nil)
		XftDrawSetClipRectangles(xftdraw, 0, 0, &r, 1);
#endif
}

void
gfx_reset_clip(void)
{
	if(!started)
		return;
	XSetClipMask(dpy, gc, None);
#ifdef USE_XFT
	if(xftdraw != nil)
		XftDrawSetClip(xftdraw, None);
#endif
}

void
gfx_present(void)
{
	if(!started || back == 0)
		return;
	XSetClipMask(dpy, gc, None);
	XCopyArea(dpy, back, win, gc, 0, 0, (unsigned int)W, (unsigned int)H, 0, 0);
	XFlush(dpy);
}

unsigned long
gfx_now_ms(void)
{
	struct timespec ts;

	if(clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
		return 0;
	return (unsigned long)ts.tv_sec * 1000UL +
		(unsigned long)(ts.tv_nsec / 1000000L);
}

static unsigned int
state_buttons(unsigned int state)
{
	unsigned int b;

	b = 0;
	if(state & Button1Mask)
		b |= 1;
	if(state & Button2Mask)
		b |= 2;
	if(state & Button3Mask)
		b |= 4;
	return b;
}

static int
xmods(unsigned int state)
{
	int m;

	m = 0;
	if(state & ShiftMask)
		m |= GfxModShift;
	if(state & ControlMask)
		m |= GfxModCtrl;
	if(state & Mod1Mask)
		m |= GfxModAlt;
	return m;
}

static int
x11_translate_event(GfxEvent *ev)
{
	XEvent xe;
	KeySym ks;
	char buf[8];
	int n, mods, ow, oh;

	memset(ev, 0, sizeof *ev);
	if(XPending(dpy) <= 0)
		return 0;
	XNextEvent(dpy, &xe);
	switch(xe.type){
	case Expose:
		ev->type = GfxEvExpose;
		return 1;
	case ConfigureNotify:
		if(xe.xconfigure.width != W || xe.xconfigure.height != H){
			ow = W;
			oh = H;
			if(xe.xconfigure.width > 0)
				W = xe.xconfigure.width;
			if(xe.xconfigure.height > 0)
				H = xe.xconfigure.height;
			if(resize_backbuffer() < 0){
				W = ow;
				H = oh;
				ev->type = GfxEvQuit;
				return 1;
			}
			ev->type = GfxEvResize;
			ev->x = W;
			ev->y = H;
			return 1;
		}
		return 0;
	case KeyPress:
		mods = xmods(xe.xkey.state);
		ks = XLookupKeysym(&xe.xkey, 0);
		if(ks == XK_Up)
			ev->key = GKeyUp;
		else if(ks == XK_Down)
			ev->key = GKeyDown;
		else if(ks == XK_Left)
			ev->key = GKeyLeft;
		else if(ks == XK_Right)
			ev->key = GKeyRight;
		else if(ks == XK_Home)
			ev->key = GKeyHome;
		else if(ks == XK_End)
			ev->key = GKeyEnd;
		else if(ks == XK_Page_Up)
			ev->key = GKeyPageUp;
		else if(ks == XK_Page_Down)
			ev->key = GKeyPageDown;
		else if(ks == XK_Delete)
			ev->key = GKeyDelete;
		else if(ks == XK_Escape)
			ev->key = GKeyEscape;
		else if(ks == XK_Return || ks == XK_KP_Enter)
			ev->key = GKeyEnter;
		else if(ks == XK_BackSpace)
			ev->key = GKeyBackspace;
		else if(ks == XK_Tab || ks == XK_ISO_Left_Tab)
			ev->key = GKeyTab;
		else{
			n = XLookupString(&xe.xkey, buf, (int)sizeof buf, &ks, nil);
			if(n == 1 && (unsigned char)buf[0] >= 0x20 &&
				(unsigned char)buf[0] < 0x7f){
				ev->key = (unsigned char)buf[0];
			}else if(n == 1 && (mods & GfxModCtrl) &&
				(unsigned char)buf[0] >= 1 &&
				(unsigned char)buf[0] <= 26){
				ev->key = (unsigned int)('a' + buf[0] - 1);
			}else
				return 0;
		}
		ev->type = GfxEvKey;
		ev->x = xe.xkey.x;
		ev->y = xe.xkey.y;
		ev->mods = mods;
		return 1;
	case ButtonPress:
		if(xe.xbutton.button == 4 || xe.xbutton.button == 5){
			ev->type = GfxEvWheel;
			ev->delta = xe.xbutton.button == 4 ? -1 : 1;
			ev->x = xe.xbutton.x;
			ev->y = xe.xbutton.y;
			ev->mods = xmods(xe.xbutton.state);
			return 1;
		}
		if(xe.xbutton.button >= 1 && xe.xbutton.button <= 3){
			xbuttons |= 1 << (xe.xbutton.button - 1);
			ev->type = GfxEvMouseDown;
			ev->button = xe.xbutton.button;
			ev->buttons = (int)state_buttons(xe.xbutton.state) | xbuttons;
			ev->x = xe.xbutton.x;
			ev->y = xe.xbutton.y;
			ev->mods = xmods(xe.xbutton.state);
			return 1;
		}
		return 0;
	case ButtonRelease:
		if(xe.xbutton.button >= 1 && xe.xbutton.button <= 3){
			xbuttons &= ~(1 << (xe.xbutton.button - 1));
			ev->type = GfxEvMouseUp;
			ev->button = xe.xbutton.button;
			ev->buttons = (int)state_buttons(xe.xbutton.state) &
				~(1 << (xe.xbutton.button - 1));
			ev->x = xe.xbutton.x;
			ev->y = xe.xbutton.y;
			ev->mods = xmods(xe.xbutton.state);
			return 1;
		}
		return 0;
	case MotionNotify:
		ev->type = GfxEvMouseMove;
		ev->x = xe.xmotion.x;
		ev->y = xe.xmotion.y;
		ev->buttons = (int)state_buttons(xe.xmotion.state);
		ev->mods = xmods(xe.xmotion.state);
		return 1;
	case ClientMessage:
		if((Atom)xe.xclient.data.l[0] == wm_delete){
			ev->type = GfxEvQuit;
			return 1;
		}
		return 0;
	case DestroyNotify:
		/* Someone already destroyed the window; never double-destroy. */
		win = 0;
		ev->type = GfxEvQuit;
		return 1;
	default:
		return 0;
	}
}

static int
x11_wait_event(GfxEvent *ev, int timeout_ms)
{
	unsigned long start;
	struct timeval tv;
	fd_set rfds;
	int r, fd, remain;

	memset(ev, 0, sizeof *ev);
	if(!started){
		ev->type = GfxEvQuit;
		return 1;
	}
	start = gfx_now_ms();
	for(;;){
		while(XPending(dpy) > 0){
			if(x11_translate_event(ev))
				return 1;
		}
		if(timeout_ms == 0)
			return 0;
		fd = ConnectionNumber(dpy);
		FD_ZERO(&rfds);
		FD_SET(fd, &rfds);
		if(timeout_ms > 0){
			remain = timeout_ms - (int)(gfx_now_ms() - start);
			if(remain <= 0)
				return 0;
			tv.tv_sec = remain / 1000;
			tv.tv_usec = (remain % 1000) * 1000;
			r = select(fd + 1, &rfds, nil, nil, &tv);
		}else{
			r = select(fd + 1, &rfds, nil, nil, nil);
		}
		if(r > 0)
			continue;
		if(r == 0)
			return 0;
		if(errno == EINTR)
			continue;
		if(timeout_ms < 0){
			ev->type = GfxEvQuit;
			return 1;
		}
		return 0;
	}
}

void
gfx_wait_event(GfxEvent *ev)
{
	(void)x11_wait_event(ev, -1);
}

int
gfx_wait_event_timeout(GfxEvent *ev, int timeout_ms)
{
	if(timeout_ms <= 0)
		return x11_wait_event(ev, 0);
	return x11_wait_event(ev, timeout_ms);
}

int
main(int argc, char **argv)
{
	return p9academy_main(argc, argv);
}
