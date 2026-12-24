/*
 * c11.l03.input - interactive mouse, keyboard, and resize channel handling.
 */
#include <u.h>
#include <libc.h>
#include <thread.h>
#include <draw.h>
#include <mouse.h>
#include <keyboard.h>

enum {
	MaxMarks = 64
};

static Point marks[MaxMarks];
static int nmarks;

static void
redraw(void)
{
	Rectangle r;
	char hud[96];
	int i;

	draw(screen, screen->r, display->white, nil, ZP);
	snprint(hud, sizeof hud,
		"marks=%d  left-click=mark  c=clear  q=quit", nmarks);
	string(screen, addpt(screen->r.min, Pt(10, 10)),
		display->black, ZP, font, hud);
	for(i = 0; i < nmarks; i++){
		r = Rect(marks[i].x - 4, marks[i].y - 4,
			marks[i].x + 4, marks[i].y + 4);
		draw(screen, r, display->black, nil, ZP);
	}
	flushimage(display, 1);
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
	if(initdraw(nil, nil, "c11.l03.input") < 0)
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
	nmarks = 0;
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

	redraw();
	for(;;){
		switch(alt(alts)){
		case 0:
			if((m.buttons & 1) != 0 && (lastbuttons & 1) == 0 &&
			   ptinrect(m.xy, screen->clipr)){
				if(nmarks < MaxMarks)
					marks[nmarks++] = m.xy;
				else
					print("mark list full; press c to clear\n");
				redraw();
			}
			lastbuttons = m.buttons;
			break;
		case 1:
			if(getwindow(display, Refnone) < 0)
				sysfatal("getwindow: %r");
			nmarks = 0;
			redraw();
			break;
		case 2:
			if(r == 'q' || r == 'Q')
				goto done;
			if(r == 'c' || r == 'C'){
				nmarks = 0;
				redraw();
			}
			break;
		}
		(void)resized;
	}

done:
	closekeyboard(kc);
	closemouse(mc);
	exits(nil);
}
