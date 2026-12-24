/*
 * c11.l01.firstdraw - minimal libdraw lifecycle: init, paint, flush, wait, close.
 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <event.h>

void
main(void)
{
	Event e;
	Rectangle band;

	if(initdraw(nil, nil, "firstdraw") < 0)
		sysfatal("initdraw: %r");
	einit(Emouse|Ekeyboard);

	draw(screen, screen->r, display->black, nil, ZP);
	band = Rect(screen->r.min.x, screen->r.min.y,
		screen->r.max.x, screen->r.min.y + 48);
	draw(screen, band, display->white, nil, ZP);
	flushimage(display, 1);

	for(;;){
		if(event(&e) < 0)
			break;
		if(e.kbdc == 'q' || e.kbdc == Kdel)
			break;
	}
	closedisplay(display);
	exits(nil);
}
