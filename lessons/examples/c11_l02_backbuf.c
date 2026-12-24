/*
 * c11.l02.backbuf - offscreen double buffering and resize handling.
 */
#include <u.h>
#include <libc.h>
#include <thread.h>
#include <draw.h>
#include <mouse.h>
#include <keyboard.h>

static Image *back;
static int inverted;

static void
redraw(void)
{
	Point min;
	Rectangle r;
	char label[64];
	int w, h;

	if(back == nil)
		return;
	min = back->r.min;	/* window origin, not (0,0) */
	w = back->r.max.x - back->r.min.x;
	h = back->r.max.y - back->r.min.y;

	draw(back, back->r, display->white, nil, ZP);
	snprint(label, sizeof label, "offscreen backbuffer %dx%d", w, h);
	string(back, addpt(min, Pt(12, 10)), display->black, ZP, font, label);
	if(w > 220 && h > 130){
		r = Rect(min.x + 24, min.y + 40,
			back->r.max.x - 24, back->r.max.y - 24);
		draw(back, r, display->black, nil, ZP);
		r = insetrect(r, 3);
		draw(back, r, inverted ? display->black : display->white, nil, ZP);
		r = insetrect(r, 16);
		string(back, addpt(r.min, Pt(0, 4)),
			inverted ? display->white : display->black, ZP, font,
			inverted ? "inverted panel: click to restore" :
			"backbuffer panel: click to invert");
	}
	/* Blit once, aligning the backbuffer origin with the screen origin. */
	draw(screen, screen->r, back, nil, back->r.min);
	flushimage(display, 1);
}

void
eresized(int new)
{
	if(new && getwindow(display, Refnone) < 0)
		sysfatal("getwindow: %r");
	if(back != nil){
		freeimage(back);
		back = nil;
	}
	back = allocimage(display, screen->r, screen->chan, 0, DWhite);
	if(back == nil)
		sysfatal("allocimage back: %r");
	redraw();
}

void
main(int argc, char **argv)
{
	Alt alts[4];
	Mousectl *mc;
	Keyboardctl *kc;
	Mouse m;
	Rune r;
	int resized, lastbuttons;

	(void)argc;
	(void)argv;
	if(initdraw(nil, nil, "c11.l02.backbuf") < 0)
		sysfatal("initdraw: %r");
	mc = initmouse(nil, screen);
	if(mc == nil)
		sysfatal("initmouse: %r");
	kc = initkeyboard(nil);
	if(kc == nil)
		sysfatal("initkeyboard: %r");

	memset(&m, 0, sizeof m);
	r = 0;
	resized = 0;
	lastbuttons = 0;
	alts[0].c = mc->c;
	alts[0].v = &m;
	alts[0].op = CHANRCV;
	alts[1].c = mc->resizec;
	alts[1].v = &resized;
	alts[1].op = CHANRCV;
	alts[2].c = kc->c;
	alts[2].v = &r;
	alts[2].op = CHANRCV;
	alts[3].c = nil;
	alts[3].v = nil;
	alts[3].op = CHANEND;

	eresized(0);
	for(;;){
		switch(alt(alts)){
		case 0:
			if((m.buttons & 1) != 0 && (lastbuttons & 1) == 0){
				inverted = !inverted;
				redraw();
			}
			lastbuttons = m.buttons;
			break;
		case 1:
			eresized(1);	/* getwindow inside, then reallocate back */
			break;
		case 2:
			if(r == 'q' || r == 'Q')
				goto done;
			break;
		}
	}

done:
	closekeyboard(kc);
	closemouse(mc);
	if(back != nil){
		freeimage(back);
		back = nil;
	}
	exits(nil);
}
