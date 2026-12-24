/*
 * ui.c - shared responsive interface, layout, input dispatch, and actions.
 *
 * The same view code runs on 9front with the global libdraw font and on
 * Linux with the X11 backend.  All geometry is recomputed from the current
 * gfx window size and font metrics.  One frame is measured in a draw-less
 * pass to find content height and clamp scrolling, then drawn in a second
 * pass that also rebuilds hit rectangles.
 */
#include "fns.h"

typedef struct WrapLine WrapLine;
struct WrapLine {
	const char *s;
	int n;
};

typedef struct WrapList WrapList;
struct WrapList {
	WrapLine *v;
	int n;
	int cap;
	int oom;
};

typedef struct Ctx Ctx;
struct Ctx {
	App *a;
	Ui *u;
	int draw;		/* 0 measure, 1 draw and record hits */
	int sx;			/* screen x of document origin */
	int view_y;
	int view_h;
	int scroll;
	int w;			/* document width */
	int y;			/* current document y */
	GfxRect view;
};

typedef struct ButtonSpec ButtonSpec;
struct ButtonSpec {
	const char *label;
	int primary;
	int action;
	int arg;
};

/* ------------------------------------------------------------------ */
/* Small arithmetic, geometry, and text utilities                      */

static int
imin(int a, int b)
{
	return a < b ? a : b;
}

static int
imax(int a, int b)
{
	return a > b ? a : b;
}

static int
role_h(int role)
{
	int h;

	h = gfx_font_height_role(role);
	return h > 0 ? h : 1;
}

static int
role_w(int role, const char *s)
{
	if(s == nil)
		return 0;
	return gfx_text_width_role(role, s);
}

static int
role_nw(int role, const char *s, int n)
{
	if(s == nil || n <= 0)
		return 0;
	return gfx_text_nwidth_role(role, s, n);
}

static int
line_h(Ui *u)
{
	if(u->dense)
		return role_h(GfxFontBody) + 2;
	return role_h(GfxFontBody) + imax(3, u->G / 2);
}

/*
 * Expand every tab to exactly four spaces.  Shared code uses this before
 * measuring or drawing code, editor, and output lines so 9front libdraw
 * and X11 show identical layout and never paint a tab glyph.
 */
static int
expand_tabs_line(const char *src, int n, char *dst, int cap)
{
	int i, j;

	if(dst == nil || cap <= 0)
		return 0;
	j = 0;
	if(src != nil){
		for(i = 0; i < n && j + 1 < cap; i++){
			if(src[i] == '\t'){
				if(j + 4 > cap - 1)
					break;
				dst[j++] = ' ';
				dst[j++] = ' ';
				dst[j++] = ' ';
				dst[j++] = ' ';
			}else
				dst[j++] = src[i];
		}
	}
	dst[j] = '\0';
	return j;
}

/* Convert days since 1970-01-01 to YYYY-MM-DD (UTC). */
static void
format_day(long day, char *buf, int cap)
{
	long z, era, doe, yoe, y, doy, mp;
	int d, m, yi;

	z = day + 719468;
	era = (z >= 0 ? z : z - 146096) / 146097;
	doe = z - era * 146097;
	yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	y = yoe + era * 400;
	doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	mp = (5 * doy + 2) / 153;
	d = (int)(doy - (153 * mp + 2) / 5 + 1);
	m = (int)(mp + (mp < 10 ? 3 : -9));
	y += (m <= 2);
	yi = (int)(y % 10000);
	if(yi < 0)
		yi = 0;
	snprint(buf, cap, "%04d-%02d-%02d", yi, m, d);
}

static int
rect_contains(GfxRect r, int x, int y)
{
	return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

static int
rect_intersect(GfxRect *out, GfxRect a, GfxRect b)
{
	int x0, y0, x1, y1;

	x0 = imax(a.x, b.x);
	y0 = imax(a.y, b.y);
	x1 = imin(a.x + a.w, b.x + b.w);
	y1 = imin(a.y + a.h, b.y + b.h);
	if(x1 <= x0 || y1 <= y0)
		return 0;
	out->x = x0;
	out->y = y0;
	out->w = x1 - x0;
	out->h = y1 - y0;
	return 1;
}

/* ------------------------------------------------------------------ */
/* Color interpolation and short event-driven animations               */

static int
mix_chan(int a, int b, int t)
{
	return a + ((b - a) * t) / 256;
}

static GfxColor
mix_color(GfxColor a, GfxColor b, int t)
{
	int ar, ag, ab, aa, br, bg, bb, ba;

	if(t <= 0)
		return a;
	if(t >= 256)
		return b;
	ar = (int)((a >> 24) & 0xff);
	ag = (int)((a >> 16) & 0xff);
	ab = (int)((a >> 8) & 0xff);
	aa = (int)(a & 0xff);
	br = (int)((b >> 24) & 0xff);
	bg = (int)((b >> 16) & 0xff);
	bb = (int)((b >> 8) & 0xff);
	ba = (int)(b & 0xff);
	return ((GfxColor)mix_chan(ar, br, t) << 24) |
		((GfxColor)mix_chan(ag, bg, t) << 16) |
		((GfxColor)mix_chan(ab, bb, t) << 8) |
		(GfxColor)mix_chan(aa, ba, t);
}

static unsigned int
strhash(const char *s)
{
	unsigned int h;

	h = 2166136261u;
	if(s == nil)
		return h;
	while(*s != '\0'){
		h ^= (unsigned char)*s++;
		h *= 16777619u;
	}
	return h;
}

static int
anim_key(int a, int b, int c)
{
	unsigned int h;

	h = (unsigned int)(a + 1) * 2654435761u;
	h ^= (unsigned int)(b + 17) * 2246822519u;
	h ^= (unsigned int)c * 3266489917u;
	h ^= h >> 15;
	if(h == 0 || (int)(h & 0x3fffffff) == 0)
		h ^= 0x5bd1e995u;
	return (int)(h & 0x3fffffff);
}

static void
anim_begin_frame(App *a)
{
	Ui *u;
	AnimSlot *s;
	unsigned long now, dt;
	int i, step;

	u = &a->ui;
	if(u->anim_seen == 0)
		u->anim_last_ms = gfx_now_ms();
	now = gfx_now_ms();
	dt = now - u->anim_last_ms;
	if(dt > 100)
		dt = 100;
	u->anim_last_ms = now;
	u->anim_seen++;
	if(u->anim_seen <= 0){
		u->anim_seen = 1;
		for(i = 0; i < P9_ANIM_SLOTS; i++)
			u->anim[i].seen = 0;
	}
	if(dt == 0)
		return;
	step = (int)((dt * 256UL + (unsigned long)(P9_ANIM_MS / 2)) /
		(unsigned long)P9_ANIM_MS);
	if(step < 1)
		step = 1;
	for(i = 0; i < P9_ANIM_SLOTS; i++){
		s = &u->anim[i];
		if(s->key == 0)
			continue;
		if(s->value < s->target){
			s->value += step;
			if(s->value > s->target)
				s->value = s->target;
		}else if(s->value > s->target){
			s->value -= step;
			if(s->value < s->target)
				s->value = s->target;
		}
	}
}

static void
anim_finish_frame(App *a)
{
	Ui *u;
	AnimSlot *s;
	unsigned long now;
	int i, active;

	u = &a->ui;
	now = gfx_now_ms();
	active = 0;
	for(i = 0; i < P9_ANIM_SLOTS; i++){
		s = &u->anim[i];
		if(s->key == 0)
			continue;
		if(s->seen != u->anim_seen || (s->value == 0 && s->target == 0)){
			s->key = 0;
			s->value = 0;
			s->target = 0;
			s->seen = 0;
			continue;
		}
		if(s->value != s->target)
			active = 1;
	}
	if(u->bar_animating){
		if(now - u->bar_start_ms < (unsigned long)P9_BAR_MS)
			active = 1;
		else
			u->bar_animating = 0;
	}
	if(u->pulse_active){
		if(now - u->pulse_start_ms < (unsigned long)P9_PULSE_MS)
			active = 1;
		else
			u->pulse_active = 0;
	}
	u->animating = active;
}

static int
anim_amount(App *a, int key, int target)
{
	Ui *u;
	AnimSlot *s, *slot;
	int i;

	u = &a->ui;
	if(target < 0)
		target = 0;
	else if(target > 256)
		target = 256;
	if(u->anim_seen == 0)
		return target;
	slot = nil;
	for(i = 0; i < P9_ANIM_SLOTS; i++){
		s = &u->anim[i];
		if(s->key == key && key != 0){
			s->target = target;
			s->seen = u->anim_seen;
			return s->value;
		}
		if(s->key == 0 && slot == nil)
			slot = s;
	}
	if(target <= 0 || slot == nil)
		return target;
	slot->key = key;
	slot->value = 0;
	slot->target = target;
	slot->seen = u->anim_seen;
	return slot->value;
}

static void
anim_start_bars(App *a)
{
	a->ui.bar_start_ms = gfx_now_ms();
	a->ui.bar_animating = 1;
}

static int
progress_eased(App *a)
{
	Ui *u;
	unsigned long el;
	int t, inv;

	u = &a->ui;
	if(!u->bar_animating)
		return 256;
	el = gfx_now_ms() - u->bar_start_ms;
	if(el >= (unsigned long)P9_BAR_MS)
		return 256;
	t = (int)(el * 256UL / (unsigned long)P9_BAR_MS);
	inv = 256 - t;
	return 256 - (inv * inv * inv) / (256 * 256);
}

static void
anim_start_pulse(App *a, int kind, int bindidx)
{
	a->ui.pulse_start_ms = gfx_now_ms();
	a->ui.pulse_active = 1;
	a->ui.pulse_kind = kind;
	a->ui.pulse_bind = bindidx;
}

static int
pulse_unit(App *a, int kind, int bindidx)
{
	Ui *u;
	unsigned long el;
	int t;

	u = &a->ui;
	if(!u->pulse_active || u->pulse_kind != kind)
		return -1;
	if(kind == 2 && u->pulse_bind != bindidx)
		return -1;
	el = gfx_now_ms() - u->pulse_start_ms;
	if(el >= (unsigned long)P9_PULSE_MS)
		return -1;
	t = (int)(el * 256UL / (unsigned long)P9_PULSE_MS);
	if(t > 255)
		t = 255;
	return t;
}

static int
pulse_amount(App *a, int kind, int bindidx)
{
	int t;

	t = pulse_unit(a, kind, bindidx);
	if(t < 0)
		return 0;
	if(t < 32)
		return t * 8;
	return 256 - t;
}

static void
upcopy(char *dst, int cap, const char *src)
{
	int i;

	if(cap <= 0)
		return;
	if(src == nil){
		dst[0] = '\0';
		return;
	}
	for(i = 0; i + 1 < cap && src[i] != '\0'; i++){
		char c;

		c = src[i];
		if(c >= 'a' && c <= 'z')
			c = c - 'a' + 'A';
		dst[i] = c;
	}
	dst[i] = '\0';
}

static int
is_space_byte(int c)
{
	return c == ' ' || c == '\t' || c == '\r';
}

static int
utf8_seq_len(const char *s, int rem)
{
	unsigned char c;

	if(rem <= 0)
		return 1;
	c = (unsigned char)s[0];
	if(c < 0x80)
		return 1;
	if((c & 0xE0) == 0xC0 && rem >= 2)
		return 2;
	if((c & 0xF0) == 0xE0 && rem >= 3)
		return 3;
	if((c & 0xF8) == 0xF0 && rem >= 4)
		return 4;
	return 1;
}

/*
 * Wrapping stores slices of the original UTF-8 text.  Lines never split a
 * UTF-8 sequence; long unbroken tokens are split at rune boundaries.
 * Empty lines are omitted so paragraphs join with a single vertical gap.
 */
static void
wl_add(WrapList *wl, const char *s, int n)
{
	int nc;
	WrapLine *nv;

	if(n <= 0 || wl->oom)
		return;
	if(wl->n >= wl->cap){
		nc = wl->cap > 0 ? wl->cap * 2 : 8;
		if(nc > 8192)
			nc = 8192;
		if(wl->n >= nc){
			wl->oom = 1;
			return;
		}
		nv = realloc(wl->v, (unsigned long)nc * sizeof(WrapLine));
		if(nv == nil){
			wl->oom = 1;
			return;
		}
		wl->v = nv;
		wl->cap = nc;
	}
	wl->v[wl->n].s = s;
	wl->v[wl->n].n = n;
	wl->n++;
}

static void
wrap_para_role(const char *s, int len, int width, WrapList *wl, int role)
{
	int p, wstart, wend, line_start, line_end, b, fit, cl;

	p = 0;
	while(p < len && !wl->oom){
		while(p < len && is_space_byte((unsigned char)s[p]))
			p++;
		if(p >= len)
			break;
		line_start = p;
		line_end = p;
		while(p < len && !wl->oom){
			wstart = p;
			while(p < len && !is_space_byte((unsigned char)s[p]))
				p++;
			wend = p;
			if(gfx_text_nwidth_role(role, s + line_start, wend - line_start) <= width){
				line_end = wend;
				while(p < len && is_space_byte((unsigned char)s[p]))
					p++;
				if(p >= len){
					wl_add(wl, s + line_start, line_end - line_start);
					return;
				}
				continue;
			}
			if(line_end == line_start){
				/* Single word wider than the line: split at runes. */
				b = wstart;
				fit = wstart;
				while(b < wend){
					cl = utf8_seq_len(s + b, wend - b);
					if(b + cl > wend)
						cl = wend - b;
					if(gfx_text_nwidth_role(role, s + wstart, b + cl - wstart) > width && fit > wstart)
						break;
					b += cl;
					fit = b;
					if(gfx_text_nwidth_role(role, s + wstart, fit - wstart) > width)
						break;
				}
				if(fit == wstart){
					cl = utf8_seq_len(s + wstart, wend - wstart);
					if(wstart + cl > wend)
						cl = wend - wstart;
					fit = wstart + cl;
				}
				wl_add(wl, s + wstart, fit - wstart);
				p = fit;
				line_start = -1;
				break;
			}
			wl_add(wl, s + line_start, line_end - line_start);
			p = wstart;
			line_start = -1;
			break;
		}
		if(line_start != -1 && p >= len && line_end > line_start)
			wl_add(wl, s + line_start, line_end - line_start);
	}
}

static void
wrap_text_role(const char *text, int width, WrapList *wl, int role)
{
	int len, pos, start, end;

	memset(wl, 0, sizeof *wl);
	if(text == nil || width < 1)
		return;
	len = (int)strlen(text);
	pos = 0;
	while(pos < len && !wl->oom){
		start = pos;
		end = start;
		while(end < len && text[end] != '\n')
			end++;
		if(end > start)
			wrap_para_role(text + start, end - start, width, wl, role);
		if(end >= len)
			break;
		pos = end + 1;
	}
}

static void
wrap_text(const char *text, int width, WrapList *wl)
{
	wrap_text_role(text, width, wl, GfxFontBody);
}

static void
wrap_free(WrapList *wl)
{
	free(wl->v);
	wl->v = nil;
	wl->n = 0;
}

/* ------------------------------------------------------------------ */
/* Screen-space drawing helpers                                        */

static void
draw_fit_n_role(int x, int y, int w, const char *s, int n, GfxColor col, int role)
{
	int ew, fit, pos, cl, tw;

	if(w <= 0 || s == nil || n <= 0)
		return;
	tw = role_nw(role, s, n);
	if(tw <= w){
		gfx_textn_role(x, y, s, n, col, role);
		return;
	}
	ew = role_w(role, "...");
	if(ew > w)
		return;
	fit = 0;
	pos = 0;
	while(pos < n){
		cl = utf8_seq_len(s + pos, n - pos);
		if(pos + cl > n)
			cl = n - pos;
		if(role_nw(role, s, pos + cl) + ew > w)
			break;
		pos += cl;
		fit = pos;
	}
	if(fit > 0)
		gfx_textn_role(x, y, s, fit, col, role);
	gfx_text_role(x + role_nw(role, s, fit), y, "...", col, role);
}

static void
draw_fit_role(int x, int y, int w, const char *s, GfxColor col, int role)
{
	if(s == nil)
		return;
	draw_fit_n_role(x, y, w, s, (int)strlen(s), col, role);
}

static void
draw_fit(int x, int y, int w, const char *s, GfxColor col)
{
	draw_fit_role(x, y, w, s, col, GfxFontBody);
}

/* ------------------------------------------------------------------ */
/* Document context primitives                                         */

static int
ctx_sy(Ctx *c, int y)
{
	return c->view_y + y - c->scroll;
}

static void
ctx_fill(Ctx *c, int x, int y, int w, int h, GfxColor col)
{
	int sy;

	if(!c->draw || w <= 0 || h <= 0)
		return;
	sy = ctx_sy(c, y);
	if(sy + h <= c->view_y || sy >= c->view_y + c->view_h)
		return;
	gfx_fill(c->sx + x, sy, w, h, col);
}

static void
ctx_round_fill(Ctx *c, int x, int y, int w, int h, int r, GfxColor col)
{
	int sy;

	if(!c->draw || w <= 0 || h <= 0)
		return;
	sy = ctx_sy(c, y);
	if(sy + h <= c->view_y || sy >= c->view_y + c->view_h)
		return;
	gfx_fill_round_rect(c->sx + x, sy, w, h, r, col);
}

static void
ctx_round_frame(Ctx *c, int x, int y, int w, int h, int r, int thick,
	GfxColor col)
{
	int sy;

	if(!c->draw || w <= 0 || h <= 0)
		return;
	sy = ctx_sy(c, y);
	if(sy + h <= c->view_y || sy >= c->view_y + c->view_h)
		return;
	gfx_stroke_round_rect(c->sx + x, sy, w, h, r, thick, col);
}

/*
 * Accent bar inset from the rounded corners so it never paints outside
 * the card shape.
 */
static void
ctx_stripe(Ctx *c, int x, int y, int h, int r, GfxColor col)
{
	int top, hh;

	if(h <= 0)
		return;
	top = y + r;
	hh = h - 2 * r;
	if(hh < 6){
		top = y + h / 4;
		hh = h / 2;
	}
	if(hh > 0)
		ctx_fill(c, x + 1, top, 3, hh, col);
}

static int
ctx_hover(Ctx *c, int x, int y, int w, int h)
{
	GfxRect r, t;
	int sy;

	if(!c->draw || !c->u->mouse_known || w <= 0 || h <= 0)
		return 0;
	sy = ctx_sy(c, y);
	r.x = c->sx + x;
	r.y = sy;
	r.w = w;
	r.h = h;
	if(!rect_intersect(&t, r, c->view))
		return 0;
	return rect_contains(t, c->u->mouse_x, c->u->mouse_y);
}

static void
ctx_text_nr(Ctx *c, int x, int y, const char *s, int n, GfxColor col, int role)
{
	int sy, h;

	if(!c->draw || s == nil || n <= 0)
		return;
	h = role_h(role);
	sy = ctx_sy(c, y);
	if(sy + h <= c->view_y || sy >= c->view_y + c->view_h)
		return;
	gfx_textn_role(c->sx + x, sy, s, n, col, role);
}

static void
ctx_text_fitr(Ctx *c, int x, int y, int w, const char *s, GfxColor col, int role)
{
	int sy, h;

	if(!c->draw || s == nil || w <= 0)
		return;
	h = role_h(role);
	sy = ctx_sy(c, y);
	if(sy + h <= c->view_y || sy >= c->view_y + c->view_h)
		return;
	draw_fit_role(c->sx + x, sy, w, s, col, role);
}

static void
ctx_text_fit(Ctx *c, int x, int y, int w, const char *s, GfxColor col)
{
	ctx_text_fitr(c, x, y, w, s, col, GfxFontBody);
}

static void
ctx_seg(Ctx *c, int x1, int y1, int x2, int y2, GfxColor col)
{
	if(!c->draw)
		return;
	gfx_line(c->sx + x1, ctx_sy(c, y1), c->sx + x2, ctx_sy(c, y2), col);
}

static void
ctx_hit(Ctx *c, int x, int y, int w, int h, int action, int arg)
{
	GfxRect r, clip;
	App *a;

	if(!c->draw || action == ActNone || w <= 0 || h <= 0)
		return;
	a = c->a;
	if(a->ui.nhits >= P9_MAX_HITS)
		return;
	r.x = c->sx + x;
	r.y = ctx_sy(c, y);
	r.w = w;
	r.h = h;
	clip = c->view;
	if(rect_intersect(&r, r, clip)){
		a->ui.hits[a->ui.nhits].r = r;
		a->ui.hits[a->ui.nhits].action = action;
		a->ui.hits[a->ui.nhits].arg = arg;
		a->ui.nhits++;
	}
}

/* Draw already-wrapped lines at a document position; returns new y. */
static int
ctx_draw_lines_role(Ctx *c, WrapList *wl, int x, int y, GfxColor col,
	int role, int lh)
{
	int i;

	for(i = 0; i < wl->n; i++)
		ctx_text_nr(c, x, y + i * lh, wl->v[i].s, wl->v[i].n, col, role);
	return y + wl->n * lh;
}

static int
ctx_draw_lines(Ctx *c, WrapList *wl, int x, int y, GfxColor col)
{
	return ctx_draw_lines_role(c, wl, x, y, col, GfxFontBody, line_h(c->u));
}

/* Add a wrapped paragraph to the document flow. */
static void
ctx_para_role(Ctx *c, const char *text, int x, int w, GfxColor col, int gap,
	int role)
{
	WrapList wl;
	int y, lh;

	lh = role_h(role) + (c->u->dense ? 2 : imax(3, c->u->G / 2));
	wrap_text_role(text, w, &wl, role);
	y = ctx_draw_lines_role(c, &wl, x, c->y, col, role, lh);
	c->y = y + (wl.n > 0 ? gap : 0);
	wrap_free(&wl);
}

static void
ctx_para(Ctx *c, const char *text, int x, int w, GfxColor col, int gap)
{
	ctx_para_role(c, text, x, w, col, gap, GfxFontBody);
}

/* Add a single-line fitted label. */
static void
ctx_line(Ctx *c, int x, int w, const char *s, GfxColor col, int gap)
{
	ctx_text_fit(c, x, c->y, w, s, col);
	c->y += c->u->U + gap;
}

static void
ctx_rule(Ctx *c, int x, int y, int w, GfxColor col)
{
	ctx_fill(c, x, y, w, 1, col);
}

/* ------------------------------------------------------------------ */
/* Hits and wrapped buttons inside document flow                       */

static int
button_height(Ui *u)
{
	return role_h(GfxFontBold) + 2 * imax(8, 3 * u->G / 4);
}

static int
button_width(Ui *u, const char *label, int primary)
{
	int pad;

	(void)primary;
	pad = imax(12, u->G + 4);
	return role_w(GfxFontBold, label) + 2 * pad;
}

/*
 * style: 0 secondary panel button, 1 blue primary action, 2 danger action.
 */
static void
ctx_button(Ctx *c, int x, int y, int w, const char *label, int primary,
	int action, int arg)
{
	Ui *u;
	int bh, pad, tx, ty, txw, tw, hov, amt;
	GfxColor bg, border, ink;

	u = c->u;
	bh = button_height(u);
	pad = imax(12, u->G + 4);
	hov = ctx_hover(c, x, y, w, bh);
	amt = 0;
	if(c->draw && action != ActNone)
		amt = anim_amount(c->a,
			anim_key(1, action, (int)(strhash(label) ^ (unsigned int)(primary * 131))),
			hov ? 256 : 0);
	if(primary == 1){
		bg = mix_color(ColBlue, mix_color(ColBlue, ColWhite, 64), amt);
		border = mix_color(ColBlueBorder, mix_color(ColBlueBorder, ColWhite, 90), amt);
		ink = ColWhite;
	}else if(primary == 2){
		bg = mix_color(ColErrorWash, mix_color(ColErrorWash, ColError, 70), amt);
		border = mix_color(ColError, mix_color(ColError, ColWhite, 60), amt);
		ink = mix_color(ColError, ColWhite, amt / 2);
	}else{
		bg = mix_color(ColPanel, ColRaised, amt);
		border = mix_color(ColRule, ColBlueBorder, amt);
		ink = ColInk;
	}
	ctx_round_fill(c, x, y, w, bh, RadiusButton, bg);
	ctx_round_frame(c, x, y, w, bh, RadiusButton, 1, border);
	txw = w - 2 * pad;
	if(txw < 8)
		txw = 8;
	tw = role_w(GfxFontBold, label);
	if(tw > txw)
		tw = txw;
	tx = x + (w - tw) / 2;
	if(tx < x + pad)
		tx = x + pad;
	ty = y + (bh - role_h(GfxFontBold)) / 2;
	ctx_text_fitr(c, tx, ty, txw, label, ink, GfxFontBold);
	ctx_hit(c, x, y, w, bh, action, arg);
}

/*
 * Place up to two buttons in a row when they fit, otherwise stack them.
 * The caller supplies the starting document y; returns the new y.
 */
static int
ctx_button_pair(Ctx *c, int x, int y, int w, const ButtonSpec *btns, int n)
{
	Ui *u;
	int i, bh, gap, total, cx, cy, bw;

	u = c->u;
	bh = button_height(u);
	gap = u->G;
	total = 0;
	for(i = 0; i < n; i++)
		total += button_width(u, btns[i].label, btns[i].primary);
	if(n > 1)
		total += gap * (n - 1);
	if(total <= w){
		cx = x;
		for(i = 0; i < n; i++){
			bw = button_width(u, btns[i].label, btns[i].primary);
			ctx_button(c, cx, y, bw, btns[i].label, btns[i].primary,
				btns[i].action, btns[i].arg);
			cx += bw + gap;
		}
		return y + bh;
	}
	cy = y;
	for(i = 0; i < n; i++){
		bw = button_width(u, btns[i].label, btns[i].primary);
		if(bw > w)
			bw = w;
		ctx_button(c, x, cy, bw, btns[i].label, btns[i].primary,
			btns[i].action, btns[i].arg);
		cy += bh + gap;
	}
	return cy - (n > 0 ? gap : 0);
}

/* ------------------------------------------------------------------ */
/* Application status, progress, navigation, and lesson loading        */

void
app_set_status(App *a, int kind, const char *fmt, ...)
{
	va_list ap;

	if(a == nil)
		return;
	if(fmt == nil)
		a->ui.status[0] = '\0';
	else{
		va_start(ap, fmt);
#ifdef PLAN9
		vsnprint(a->ui.status, (int)sizeof a->ui.status, (char *)fmt, ap);
#else
		vsnprintf(a->ui.status, sizeof a->ui.status, fmt, ap);
#endif
		va_end(ap);
		a->ui.status[sizeof a->ui.status - 1] = '\0';
	}
	a->ui.status_kind = kind;
}

static int
app_save_progress(App *a, int quiet)
{
	char err[P9_ERROR_MAX];
	int was_unsaved;

	was_unsaved = a->progress_unsaved;
	err[0] = '\0';
	if(progress_save(&a->prog, a->state_path, err, (int)sizeof err) < 0){
		a->progress_unsaved = 1;
		app_set_status(a, StatusError, "Could not save progress: %s",
			err[0] != '\0' ? err : "write failed");
		return -1;
	}
	a->progress_dirty = 0;
	a->progress_unsaved = 0;
	if(!quiet && was_unsaved)
		app_set_status(a, StatusOk, "Progress saved to %s", a->state_path);
	return 0;
}

static void
route_clear(Route *r)
{
	memset(r, 0, sizeof *r);
}

static void
history_push(App *a)
{
	int i;

	if(a->nhist >= P9_MAX_HISTORY){
		for(i = 1; i < P9_MAX_HISTORY; i++)
			a->hist[i - 1] = a->hist[i];
		a->nhist = P9_MAX_HISTORY - 1;
	}
	a->hist[a->nhist++] = a->route;
}

static void
lesson_set_error(App *a, const char *path, int line, const char *msg)
{
	a->lesson_loaded = 0;
	a->lesson_failed = 1;
	a->lesson_error_line = line;
	if(path != nil)
		snprint(a->lesson_error_path, sizeof a->lesson_error_path, "%s", path);
	else
		a->lesson_error_path[0] = '\0';
	if(msg != nil)
		snprint(a->lesson_error, sizeof a->lesson_error, "%s", msg);
	else
		a->lesson_error[0] = '\0';
}

static int
app_load_lesson_route(App *a, int idx)
{
	LessonMeta *m;
	char *full;
	char err[P9_ERROR_MAX];
	int errline;

	lesson_free(&a->cur);
	lesson_init(&a->cur);
	a->lesson_loaded = 0;
	a->lesson_failed = 0;
	a->lesson_error[0] = '\0';
	a->lesson_error_path[0] = '\0';
	a->lesson_error_line = 0;
	if(idx < 0 || idx >= a->cat.nlesson){
		lesson_set_error(a, nil, 0, "Lesson is not installed in the local catalog.");
		return -1;
	}
	m = &a->cat.lessons[idx];
	if(!m->valid){
		lesson_set_error(a, m->path, m->error_line, m->error);
		return -1;
	}
	full = p9path_join(a->root, m->path);
	if(full == nil){
		lesson_set_error(a, m->path, 0, "Out of memory opening lesson.");
		return -1;
	}
	err[0] = '\0';
	errline = 0;
	if(lesson_load(full, m->path, m->id, a->root, &a->cur, err, (int)sizeof err, &errline) < 0){
		lesson_set_error(a, m->path, errline, err[0] != '\0' ? err : "lesson parse failed");
		free(full);
		return -1;
	}
	free(full);
	(void)lesson_load_examples(&a->cur, a->root);
	a->lesson_loaded = 1;
	return 0;
}

static void
app_note_viewed(App *a)
{
	if(!a->lesson_loaded || a->route.type != RouteLesson)
		return;
	if(a->route.lesson_id[0] == '\0')
		return;
	if(strcmp(a->prog.last, a->route.lesson_id) == 0)
		return;
	progress_set_last(&a->prog, a->route.lesson_id);
	a->progress_dirty = 1;
	(void)app_save_progress(a, 1);
}

static void
app_sync_route(App *a)
{
	Ui *u;
	Course *c;
	int ci, li;

	u = &a->ui;
	u->dragging = 0;
	u->press_active = 0;
	if(a->route.type == RouteCourses){
		ci = catalog_course_index(&a->cat, a->route.course_id);
		if(ci < 0 && a->cat.ncourse > 0){
			ci = 0;
			c = &a->cat.courses[ci];
			snprint(a->route.course_id, sizeof a->route.course_id, "%s", c->id);
		}
		u->selected_course = ci;
	}else if(a->route.type == RouteLesson){
		li = catalog_lesson_index(&a->cat, a->route.lesson_id);
		(void)app_load_lesson_route(a, li);
		app_note_viewed(a);
	}
}

int
app_open_lesson(App *a, int lesson_idx)
{
	LessonMeta *m;

	if(a == nil || lesson_idx < 0 || lesson_idx >= a->cat.nlesson)
		return -1;
	m = &a->cat.lessons[lesson_idx];
	if(a->route.type == RouteLesson && strcmp(a->route.lesson_id, m->id) == 0 && a->lesson_loaded)
		return 0;
	if(!(a->route.type == RouteLesson && strcmp(a->route.lesson_id, m->id) == 0))
		history_push(a);
	route_clear(&a->route);
	a->route.type = RouteLesson;
	snprint(a->route.course_id, sizeof a->route.course_id, "%s", m->course);
	snprint(a->route.lesson_id, sizeof a->route.lesson_id, "%s", m->id);
	(void)app_load_lesson_route(a, lesson_idx);
	app_note_viewed(a);
	a->ui.dragging = 0;
	a->ui.press_active = 0;
	a->ui.editor_focus = 0;
	return 0;
}

static void
app_open_course(App *a, int ci)
{
	Course *c;

	if(ci < 0 || ci >= a->cat.ncourse)
		return;
	c = &a->cat.courses[ci];
	a->ui.selected_course = ci;
	if(a->route.type == RouteCourses){
		a->route.course_id[0] = '\0';
		snprint(a->route.course_id, sizeof a->route.course_id, "%s", c->id);
		a->route.scroll = 0;
		return;
	}
	history_push(a);
	route_clear(&a->route);
	a->route.type = RouteCourses;
	snprint(a->route.course_id, sizeof a->route.course_id, "%s", c->id);
	a->ui.dragging = 0;
	a->ui.press_active = 0;
	a->ui.editor_focus = 0;
}

static void
app_go_dashboard(App *a)
{
	if(a->route.type == RouteDashboard)
		return;
	history_push(a);
	route_clear(&a->route);
	a->route.type = RouteDashboard;
	a->ui.dragging = 0;
	a->ui.press_active = 0;
	a->ui.editor_focus = 0;
}

static void
app_go_courses(App *a)
{
	Ui *u;
	Course *c;

	u = &a->ui;
	if(a->route.type == RouteCourses)
		return;
	history_push(a);
	route_clear(&a->route);
	a->route.type = RouteCourses;
	if(u->selected_course >= 0 && u->selected_course < a->cat.ncourse){
		c = &a->cat.courses[u->selected_course];
		snprint(a->route.course_id, sizeof a->route.course_id, "%s", c->id);
	}else if(a->cat.ncourse > 0){
		c = &a->cat.courses[0];
		u->selected_course = 0;
		snprint(a->route.course_id, sizeof a->route.course_id, "%s", c->id);
	}
	u->dragging = 0;
	u->press_active = 0;
}

static void
app_go_page(App *a, int type)
{
	Ui *u;

	u = &a->ui;
	if(a->route.type == type)
		return;
	history_push(a);
	route_clear(&a->route);
	a->route.type = type;
	u->dragging = 0;
	u->press_active = 0;
	u->editor_focus = 0;
	u->editor_dragging = 0;
}

static void
app_back(App *a)
{
	if(a->nhist <= 0)
		return;
	a->route = a->hist[--a->nhist];
	app_sync_route(a);
}

static void
app_next_lesson(App *a)
{
	LessonMeta *m;
	Course *c;
	int li, ci, next;

	if(a->route.type != RouteLesson)
		return;
	li = catalog_lesson_index(&a->cat, a->route.lesson_id);
	if(li < 0)
		return;
	m = &a->cat.lessons[li];
	ci = m->course_idx;
	if(ci < 0 || ci >= a->cat.ncourse)
		return;
	c = &a->cat.courses[ci];
	next = c->first_lesson + m->order + 1;
	if(next < c->first_lesson || next >= c->first_lesson + c->nlesson)
		return;
	(void)app_open_lesson(a, next);
}

static void
app_toggle_done(App *a)
{
	int rc;

	if(a->route.type != RouteLesson || !a->lesson_loaded)
		return;
	rc = progress_toggle(&a->prog, a->route.lesson_id);
	if(rc < 0){
		app_set_status(a, StatusError, "Could not change completion: %s", port_errstr());
		return;
	}
	a->progress_dirty = 1;
	if(rc == 1)
		(void)progress_touch_day(&a->prog, p9today());
	if(app_save_progress(a, 1) == 0){
		if(rc == 1)
			app_set_status(a, StatusOk, "Marked %s complete - progress saved",
				a->route.lesson_id);
		else
			app_set_status(a, StatusOk, "Marked %s open - progress saved",
				a->route.lesson_id);
	}
}

/* ------------------------------------------------------------------ */
/* Exercise extraction and shared initialization                       */

static int
valid_ex_id(const char *s)
{
	int i, n;

	n = (int)strlen(s);
	if(n <= 0 || n >= P9_ID_MAX)
		return 0;
	for(i = 0; i < n; i++)
		if(!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '.'))
			return 0;
	return 1;
}

static void
exercise_identity(const char *title, const char *lesson_id, int ord,
	char *id, int idcap, char *clean, int cleancap)
{
	char tok[P9_ID_MAX];
	int i, n;
	const char *p;

	id[0] = '\0';
	clean[0] = '\0';
	p = title != nil ? title : "";
	while(*p == ' ' || *p == '\t')
		p++;
	n = 0;
	while(*p != '\0' && *p != ' ' && *p != '\t' && *p != '-' && n < (int)sizeof tok - 1)
		tok[n++] = *p++;
	tok[n] = '\0';
	if(valid_ex_id(tok)){
		snprint(id, idcap, "%s", tok);
		while(*p == ' ' || *p == '\t')
			p++;
		if(*p == '-' || *p == ':')
			p++;
		while(*p == ' ' || *p == '\t')
			p++;
		snprint(clean, cleancap, "%s", *p != '\0' ? p : title);
	}else{
		snprint(id, idcap, "%s.ex%02d", lesson_id, ord + 1);
		snprint(clean, cleancap, "%s", title != nil ? title : "Exercise");
	}
	/* Keep identifiers lowercase and within the shared id alphabet. */
	for(i = 0; id[i] != '\0'; i++){
		if(id[i] >= 'A' && id[i] <= 'Z')
			id[i] = id[i] - 'A' + 'a';
		else if(!((id[i] >= 'a' && id[i] <= 'z') || (id[i] >= '0' && id[i] <= '9') || id[i] == '.'))
			id[i] = '.';
	}
}

static void
load_exercises(App *a)
{
	Lesson tmp;
	Block *b;
	LessonMeta *m;
	char *full;
	char err[P9_ERROR_MAX];
	char clean[P9_TITLE_MAX];
	char id[P9_ID_MAX];
	int i, j, eline, exno;

	a->nexercises = 0;
	if(a == nil)
		return;
	for(i = 0; i < a->cat.nlesson && a->nexercises < P9_MAX_EXERCISES; i++){
		m = &a->cat.lessons[i];
		if(!m->valid)
			continue;
		full = p9path_join(a->root, m->path);
		if(full == nil)
			continue;
		err[0] = '\0';
		eline = 0;
		lesson_init(&tmp);
		if(lesson_load(full, m->path, m->id, a->root, &tmp, err,
			(int)sizeof err, &eline) < 0){
			lesson_free(&tmp);
			free(full);
			continue;
		}
		free(full);
		exno = 0;
		for(j = 0; j < tmp.nblocks && a->nexercises < P9_MAX_EXERCISES; j++){
			b = &tmp.blocks[j];
			if(b->type != BlockExercise)
				continue;
			exercise_identity(b->title, m->id, exno, id, (int)sizeof id,
				clean, (int)sizeof clean);
			exno++;
			if(a->nexercises > 0){
				int k, dup, suffix;
				char base[P9_ID_MAX];

				dup = 0;
				for(k = 0; k < a->nexercises; k++)
					if(strcmp(a->exercises[k].id, id) == 0)
						dup = 1;
				if(dup){
					snprint(base, sizeof base, "%s", id);
					suffix = a->nexercises;
					snprint(id, sizeof id, "%.20s.x%d", base, suffix);
				}
			}
			memset(&a->exercises[a->nexercises], 0, sizeof a->exercises[0]);
			snprint(a->exercises[a->nexercises].id,
				sizeof a->exercises[a->nexercises].id, "%s", id);
			snprint(a->exercises[a->nexercises].type,
				sizeof a->exercises[a->nexercises].type, "%s",
				b->meta != nil ? b->meta : "check");
			snprint(a->exercises[a->nexercises].title,
				sizeof a->exercises[a->nexercises].title, "%s", clean);
			snprint(a->exercises[a->nexercises].lesson_id,
				sizeof a->exercises[a->nexercises].lesson_id, "%s", m->id);
			a->exercises[a->nexercises].lesson_idx = i;
			a->exercises[a->nexercises].is_project =
				strcmp(a->exercises[a->nexercises].type, "project") == 0;
			snprint(a->exercises[a->nexercises].prompt,
				sizeof a->exercises[a->nexercises].prompt, "%s",
				b->text != nil ? b->text : "");
			a->nexercises++;
		}
		lesson_free(&tmp);
	}
	a->ex_loaded = 1;
}

void
ui_init_state(App *a)
{
	if(a == nil)
		return;
	playground_init(&a->pg);
	a->lab.tab = 0;
	a->lab.bindmask = 3;
	a->lab.node = 0;
	a->lab.step = 0;
	a->set_dense = 0;
	a->set_hints = 1;
	a->reset_armed = 0;
	a->ui.ex_filter = 0;
	a->ui.editor_focus = 0;
	a->ui.editor_dragging = 0;
	a->ui.anim_seen = 0;
	a->ui.anim_last_ms = 0;
	a->ui.animating = 0;
	a->ui.bar_animating = 0;
	a->ui.bar_start_ms = 0;
	a->ui.pulse_active = 0;
	a->ui.pulse_kind = 0;
	a->ui.pulse_bind = -1;
	load_exercises(a);
	a->inited = 1;
}

static void
app_reload_lesson(App *a)
{
	Catalog *tmp;
	char err[P9_ERROR_MAX];
	int li, ci;

	tmp = malloc(sizeof *tmp);
	if(tmp == nil){
		app_set_status(a, StatusError, "Reload failed: out of memory");
		return;
	}
	catalog_init(tmp);
	err[0] = '\0';
	if(catalog_load(tmp, a->root, err, (int)sizeof err) < 0){
		app_set_status(a, StatusError, "Reload failed: %s",
			err[0] != '\0' ? err : "catalog load failed");
		free(tmp);
		return;
	}
	a->cat = *tmp;
	free(tmp);
	load_exercises(a);
	if(a->ui.selected_course >= a->cat.ncourse)
		a->ui.selected_course = a->cat.ncourse > 0 ? a->cat.ncourse - 1 : -1;
	if(a->route.type == RouteCourses){
		ci = catalog_course_index(&a->cat, a->route.course_id);
		if(ci < 0 && a->cat.ncourse > 0){
			ci = 0;
			snprint(a->route.course_id, sizeof a->route.course_id, "%s",
				a->cat.courses[ci].id);
		}
		a->ui.selected_course = ci;
		app_set_status(a, StatusOk, "Reloaded catalog: %d lessons in %d courses",
			catalog_valid_lesson_count(&a->cat), a->cat.ncourse);
		return;
	}
	if(a->route.type == RouteLesson){
		li = catalog_lesson_index(&a->cat, a->route.lesson_id);
		(void)app_load_lesson_route(a, li);
		if(a->lesson_loaded){
			app_note_viewed(a);
			app_set_status(a, StatusOk, "Reloaded %s from local content",
				a->route.lesson_id);
		}else{
			app_set_status(a, StatusError, "Reload failed: %s",
				a->lesson_error[0] != '\0' ? a->lesson_error : "lesson error");
		}
		return;
	}
	app_set_status(a, StatusOk, "Reloaded catalog: %d lessons in %d %s",
		catalog_valid_lesson_count(&a->cat), a->cat.ncourse,
		a->cat.ncourse == 1 ? "course" : "courses");
}

/* ------------------------------------------------------------------ */
/* Chips, panels, and structured lesson block rendering                */

static void
ctx_text_fit_nr(Ctx *c, int x, int y, int w, const char *s, int n, GfxColor col,
	int role)
{
	int sy, h;

	if(!c->draw || s == nil || n <= 0 || w <= 0)
		return;
	h = role_h(role);
	sy = ctx_sy(c, y);
	if(sy + h <= c->view_y || sy >= c->view_y + c->view_h)
		return;
	draw_fit_n_role(c->sx + x, sy, w, s, n, col, role);
}

static int
chip_height(Ui *u)
{
	return role_h(GfxFontSmall) + imax(8, u->G / 2 + 2);
}

static int
chip_width(Ui *u, const char *label)
{
	(void)u;
	return role_w(GfxFontSmall, label) + 20;
}

static void
ctx_chip(Ctx *c, int x, int y, const char *label, GfxColor bg,
	GfxColor border, GfxColor ink)
{
	Ui *u;
	int w, h, pad, ty;

	u = c->u;
	w = chip_width(u, label);
	h = chip_height(u);
	pad = 10;
	ctx_round_fill(c, x, y, w, h, RadiusPill, bg);
	ctx_round_frame(c, x, y, w, h, RadiusPill, 1, border);
	ty = y + (h - role_h(GfxFontSmall)) / 2;
	ctx_text_fitr(c, x + pad, ty, w - 2 * pad, label, ink, GfxFontSmall);
}

static void
render_text_panel(Ctx *c, const char *label, const char *title,
	const char *text, GfxColor bg, GfxColor border, GfxColor barcol,
	GfxColor labelcol)
{
	Ui *u;
	WrapList wt, wb;
	int x, y0, w, pad, inner_x, inner_w, h, lh, lb, ls, ty;
	int have_title;

	u = c->u;
	x = 0;
	w = c->w;
	y0 = c->y;
	pad = u->P;
	inner_x = x + pad + 4;
	inner_w = w - 2 * pad - 4;
	if(inner_w < 20)
		inner_w = 20;
	lh = line_h(u);
	lb = role_h(GfxFontBold) + imax(3, u->G / 2);
	ls = role_h(GfxFontSmall) + imax(3, u->G / 2);
	have_title = title != nil && title[0] != '\0';
	memset(&wt, 0, sizeof wt);
	memset(&wb, 0, sizeof wb);
	if(have_title)
		wrap_text_role(title, inner_w, &wt, GfxFontBold);
	wrap_text(text != nil ? text : "", inner_w, &wb);

	h = pad + role_h(GfxFontBold) + imax(4, u->G / 2);
	if(have_title)
		h += wt.n * lb + imax(3, u->G / 2);
	h += wb.n * lh;
	h += pad;

	ctx_round_fill(c, x, y0, w, h, RadiusCard, bg);
	ctx_round_frame(c, x, y0, w, h, RadiusCard, 1, border);
	ctx_stripe(c, x, y0, h, RadiusCard, barcol);
	ctx_text_fitr(c, inner_x, y0 + pad, inner_w, label, labelcol, GfxFontBold);
	ty = y0 + pad + role_h(GfxFontBold) + imax(4, u->G / 2);
	if(have_title){
		ty = ctx_draw_lines_role(c, &wt, inner_x, ty, ColInk, GfxFontBold, lb);
		ty += imax(3, u->G / 2);
	}
	(void)ctx_draw_lines_role(c, &wb, inner_x, ty, ColInk, GfxFontBody, lh);
	(void)ls;
	wrap_free(&wt);
	wrap_free(&wb);
	c->y = y0 + h + u->G;
}

static void
render_list_panel(Ctx *c, const char *label, char **items, int nitems,
	GfxColor bg, GfxColor border, GfxColor barcol, GfxColor labelcol)
{
	Ui *u;
	WrapList wls[P9_MAX_ITEMS];
	int x, y0, w, pad, inner_x, text_x, inner_w, text_w;
	int h, lh, gap, i, ty, indent;
	unsigned long cap;

	u = c->u;
	x = 0;
	w = c->w;
	y0 = c->y;
	pad = u->P;
	inner_x = x + pad + 4;
	inner_w = w - 2 * pad - 4;
	if(inner_w < 24)
		inner_w = 24;
	indent = imax(u->G + 4, 12);
	text_x = inner_x + indent;
	text_w = inner_w - indent;
	if(text_w < 16)
		text_w = 16;
	lh = line_h(u);
	gap = imax(3, u->G / 2);
	cap = (unsigned long)((nitems > P9_MAX_ITEMS) ? P9_MAX_ITEMS : nitems);
	memset(wls, 0, sizeof wls);
	h = pad + role_h(GfxFontBold) + imax(4, u->G / 2);
	for(i = 0; i < (int)cap; i++){
		wrap_text(items[i], text_w, &wls[i]);
		h += wls[i].n * lh;
		if(i + 1 < (int)cap)
			h += gap;
	}
	h += pad;

	ctx_round_fill(c, x, y0, w, h, RadiusCard, bg);
	ctx_round_frame(c, x, y0, w, h, RadiusCard, 1, border);
	ctx_stripe(c, x, y0, h, RadiusCard, barcol);
	ctx_text_fitr(c, inner_x, y0 + pad, inner_w, label, labelcol, GfxFontBold);
	ty = y0 + pad + role_h(GfxFontBold) + imax(4, u->G / 2);
	for(i = 0; i < (int)cap; i++){
		ctx_fill(c, inner_x + 1, ty + imax(4, role_h(GfxFontBody) / 2 - 2), 5, 5, barcol);
		ty = ctx_draw_lines_role(c, &wls[i], text_x, ty, ColInk, GfxFontBody, lh);
		if(i + 1 < (int)cap)
			ty += gap;
		wrap_free(&wls[i]);
	}
	c->y = y0 + h + u->G;
}

static int
code_line_count(const char *src, long len)
{
	long i;
	int n;

	if(len <= 0)
		return 1;
	n = 1;
	for(i = 0; i < len; i++)
		if(src[i] == '\n' && i + 1 < len)
			n++;
	return n;
}

static void
render_code_error(Ctx *c, Block *b)
{
	char msg[P9_ERROR_MAX + P9_PATH_MAX + 128];

	if(b->srcloaded && !b->srcerr)
		render_text_panel(c, "EXAMPLE SOURCE ERROR", nil, "Source not available.",
			ColErrorWash, ColError, ColError, ColError);
	else
		snprint(msg, sizeof msg, "%s: %s",
			b->path != nil ? b->path : "(no path)",
			b->srcerrmsg[0] != '\0' ? b->srcerrmsg : "source file could not be loaded");
	render_text_panel(c, "EXAMPLE SOURCE ERROR", b->title, msg,
		ColErrorWash, ColError, ColError, ColError);
}

static void
render_code_card(Ctx *c, Block *b)
{
	Ui *u;
	WrapList wt, wm;
	int x, y0, w, pad, inner_x, inner_w, lb, ls, h, ty, code_y, rule_y;
	int clh, nlines, digits, charw, gutter_w, src_x, avail, i, elen;
	int mono_h;
	long pos, start, end;
	long srclen;
	const char *src;
	char meta[P9_PATH_MAX + P9_ID_MAX + 16];
	char num[32];
	char ebuf[2048];
	GfxColor barcol;

	if(!b->srcloaded || b->srcerr){
		render_code_error(c, b);
		return;
	}
	u = c->u;
	x = 0;
	w = c->w;
	y0 = c->y;
	pad = u->P;
	inner_x = x + pad + 4;
	inner_w = w - 2 * pad - 4;
	if(inner_w < 24)
		inner_w = 24;
	lb = role_h(GfxFontBold) + imax(3, u->G / 2);
	ls = role_h(GfxFontSmall) + imax(3, u->G / 2);
	mono_h = role_h(GfxFontMono);
	clh = mono_h + (u->dense ? 2 : imax(3, u->G / 3));
	memset(&wt, 0, sizeof wt);
	memset(&wm, 0, sizeof wm);
	snprint(meta, sizeof meta, "%s  -  %s",
		b->path != nil ? b->path : "(no path)",
		(b->meta != nil && b->meta[0] != '\0') ? b->meta : "text");
	wrap_text_role(b->title != nil ? b->title : "Example", inner_w, &wt, GfxFontBold);
	wrap_text_role(meta, inner_w, &wm, GfxFontSmall);

	src = b->src;
	srclen = b->srclen;
	nlines = code_line_count(src, srclen);
	digits = 1;
	for(i = nlines; i >= 10; i /= 10)
		digits++;
	charw = role_w(GfxFontMono, "0");
	if(charw < 1)
		charw = 1;
	gutter_w = digits * charw + u->G * 2;

	h = pad + wt.n * lb + imax(3, u->G / 2) + wm.n * ls;
	h += u->G / 2 + 1 + u->G / 2;
	h += nlines * clh + pad;
	code_y = y0 + pad + wt.n * lb + imax(3, u->G / 2) + wm.n * ls + u->G / 2;
	rule_y = code_y;
	code_y += 1 + u->G / 2;
	barcol = ColAccent;

	ctx_round_fill(c, x, y0, w, h, RadiusCard, ColCodePaper);
	ctx_round_frame(c, x, y0, w, h, RadiusCard, 1, ColRule);
	ctx_stripe(c, x, y0, h, RadiusCard, barcol);
	ty = ctx_draw_lines_role(c, &wt, inner_x, y0 + pad, ColInk, GfxFontBold, lb);
	ty += imax(3, u->G / 2);
	(void)ctx_draw_lines_role(c, &wm, inner_x, ty, ColCodeMuted, GfxFontSmall, ls);
	ctx_rule(c, inner_x, rule_y, inner_w, ColRule);

	src_x = inner_x + gutter_w + 2;
	avail = inner_x + inner_w - src_x;
	if(avail < 24){
		src_x = inner_x + 2;
		avail = inner_w - 2;
	}
	if(srclen <= 0){
		snprint(num, sizeof num, "1");
		ctx_text_fitr(c, inner_x + digits * charw - role_w(GfxFontMono, num), code_y,
			digits * charw + 2, num, ColCodeMuted, GfxFontMono);
		ctx_text_fitr(c, src_x, code_y, avail, "(empty source file)", ColCodeMuted, GfxFontMono);
	}else{
		pos = 0;
		for(i = 0; i < nlines; i++){
			start = pos;
			while(pos < srclen && src[pos] != '\n')
				pos++;
			end = pos;
			if(end > start && src[end - 1] == '\r')
				end--;
			if(pos < srclen && src[pos] == '\n')
				pos++;
			snprint(num, sizeof num, "%d", i + 1);
			ctx_text_fitr(c, inner_x + digits * charw - role_w(GfxFontMono, num),
				code_y, digits * charw + 2, num, ColCodeMuted, GfxFontMono);
			elen = expand_tabs_line(src + start, (int)(end - start), ebuf, (int)sizeof ebuf);
			if(elen > 0)
				ctx_text_fit_nr(c, src_x, code_y, avail, ebuf, elen, ColCodeInk, GfxFontMono);
			code_y += clh;
		}
	}
	wrap_free(&wt);
	wrap_free(&wm);
	c->y = y0 + h + u->G;
}

static void
render_section(Ctx *c, Block *b)
{
	Ui *u;
	WrapList wt, wb;
	int x, y0, w, lh, lb, ty, h;

	u = c->u;
	x = 0;
	w = c->w;
	y0 = c->y;
	lh = line_h(u);
	lb = role_h(GfxFontBold) + imax(3, u->G / 2);
	memset(&wt, 0, sizeof wt);
	memset(&wb, 0, sizeof wb);
	wrap_text_role(b->title != nil ? b->title : "", w - u->G, &wt, GfxFontBold);
	wrap_text(b->text != nil ? b->text : "", w, &wb);
	h = wt.n * lb + imax(4, u->G / 2) + wb.n * lh;
	if(wt.n > 0)
		ctx_fill(c, x, y0 + 2, 3, imax(4, role_h(GfxFontBold) - 4), ColAccent);
	ty = ctx_draw_lines_role(c, &wt, x + u->G, y0, ColInk, GfxFontBold, lb);
	ty += imax(4, u->G / 2);
	(void)ctx_draw_lines_role(c, &wb, x, ty, ColInk, GfxFontBody, lh);
	wrap_free(&wt);
	wrap_free(&wb);
	c->y = y0 + h + u->G;
}

static void
render_block(Ctx *c, Block *b)
{
	switch(b->type){
	case BlockSection:
		render_section(c, b);
		break;
	case BlockObjectives:
		render_list_panel(c, "OBJECTIVES", b->items, b->nitems,
			ColPanel, ColRule, ColAccent, ColAccent);
		break;
	case BlockOutcomes:
		render_list_panel(c, "EXPECTED OUTCOMES", b->items, b->nitems,
			ColPanel, ColRule, ColAccent, ColAccent);
		break;
	case BlockReferences:
		render_list_panel(c, "REFERENCES", b->items, b->nitems,
			ColPanel, ColRule, ColMuted, ColMuted);
		break;
	case BlockNote:
		render_text_panel(c, "NOTE", nil, b->text,
			ColPanel, ColRule, ColAccent, ColAccent);
		break;
	case BlockWarning:
		render_text_panel(c, "WARNING", nil, b->text,
			ColAmberWash, ColAmber, ColAmber, ColAmber);
		break;
	case BlockExercise:
		render_text_panel(c, "PRACTICE EXERCISE", b->title, b->text,
			ColPanel, ColRule, ColAmber, ColAmber);
		break;
	case BlockCode:
		render_code_card(c, b);
		break;
	}
}

/* ------------------------------------------------------------------ */
/* Shared page header and viewer helpers                               */

static void
view_header(Ctx *c, const char *eyebrow, const char *title, const char *subtitle)
{
	Ui *u;
	WrapList wt;
	int x, w, th;

	u = c->u;
	x = 0;
	w = c->w;
	if(eyebrow != nil && eyebrow[0] != '\0'){
		ctx_text_fitr(c, x, c->y, w, eyebrow, ColAccent, GfxFontSmall);
		c->y += role_h(GfxFontSmall) + imax(4, u->G / 2);
	}
	memset(&wt, 0, sizeof wt);
	wrap_text_role(title, w, &wt, GfxFontHeading);
	th = role_h(GfxFontHeading) + 4;
	c->y = ctx_draw_lines_role(c, &wt, x, c->y, ColInk, GfxFontHeading, th);
	wrap_free(&wt);
	if(subtitle != nil && subtitle[0] != '\0'){
		c->y += imax(4, u->G / 2);
		ctx_para(c, subtitle, x, w, ColMuted, 0);
	}
	c->y += u->G + 2;
}

/* ------------------------------------------------------------------ */
/* Lesson viewer and content-error page                                */

static int
lesson_next_index(App *a, int li)
{
	LessonMeta *m;
	Course *c;
	int next;

	if(li < 0 || li >= a->cat.nlesson)
		return -1;
	m = &a->cat.lessons[li];
	if(m->course_idx < 0 || m->course_idx >= a->cat.ncourse)
		return -1;
	c = &a->cat.courses[m->course_idx];
	next = c->first_lesson + m->order + 1;
	if(next < c->first_lesson || next >= c->first_lesson + c->nlesson)
		return -1;
	return next;
}

static void
view_lesson_error(Ctx *c, int draw)
{
	App *a;
	Ui *u;
	WrapList wt;
	char diag[P9_PATH_MAX + P9_ERROR_MAX + 96];
	char ebuf[P9_ID_MAX * 2 + 32];
	char labelbuf[P9_PATH_MAX + 128];
	char up[P9_ID_MAX * 2];
	ButtonSpec btns[2];
	int nb, x, y, w, ty;

	a = c->a;
	u = c->u;
	if(!draw)
		u->nblock_y = 0;
	x = 0;
	w = c->w;
	upcopy(up, (int)sizeof up, a->route.lesson_id);
	snprint(ebuf, sizeof ebuf, "LESSON CONTENT ERROR%s%s",
		up[0] != '\0' ? "  /  " : "", up);
	ctx_text_fitr(c, x, c->y, w, ebuf, ColError, GfxFontSmall);
	c->y += role_h(GfxFontSmall) + imax(6, u->G);

	memset(&wt, 0, sizeof wt);
	wrap_text_role("Could not load lesson", w, &wt, GfxFontHeading);
	ty = ctx_draw_lines_role(c, &wt, x, c->y, ColInk, GfxFontHeading,
		role_h(GfxFontHeading) + 4);
	c->y = ty + u->G / 2;
	wrap_free(&wt);
	if(a->route.lesson_id[0] != '\0'){
		snprint(ebuf, sizeof ebuf, "Lesson ID: %s", a->route.lesson_id);
		ctx_para(c, ebuf, x, w, ColMuted, u->G);
	}
	snprint(diag, sizeof diag, "Path: %s\nLine: %d\n%s",
		a->lesson_error_path[0] != '\0' ? a->lesson_error_path : "(not resolved)",
		a->lesson_error_line, a->lesson_error[0] != '\0' ?
		a->lesson_error : "The lesson file could not be parsed.");
	render_text_panel(c, "CONTENT DIAGNOSTIC", nil, diag,
		ColErrorWash, ColError, ColError, ColError);
	ctx_para(c, "Fix the local file, then choose Reload lesson. Other courses and lessons remain available while this one is unreadable.",
		x, w, ColMuted, u->G);

	nb = 0;
	if(a->nhist > 0){
		btns[nb].label = "Back";
		btns[nb].primary = 0;
		btns[nb].action = ActBack;
		btns[nb].arg = 0;
		nb++;
	}
	btns[nb].label = "Reload lesson";
	btns[nb].primary = 1;
	btns[nb].action = ActReloadLesson;
	btns[nb].arg = 0;
	nb++;
	y = ctx_button_pair(c, x, c->y, w, btns, nb);
	c->y = y + u->G / 2;

	snprint(labelbuf, sizeof labelbuf, "Reload re-reads the catalog index and %s.",
		a->lesson_error_path[0] != '\0' ? a->lesson_error_path : "this lesson file");
	ctx_para(c, labelbuf, x, w, ColMuted, 0);
	if(draw){
		u->primary_action = ActReloadLesson;
		u->primary_arg = 0;
	}
}

static void
view_lesson(Ctx *c, int draw)
{
	App *a;
	Ui *u;
	Lesson *l;
	LessonMeta *m;
	Course *course;
	WrapList wt;
	char eyebrow[P9_ID_MAX * 4 + 16];
	char upcourse[P9_ID_MAX * 2];
	char upid[P9_ID_MAX * 2];
	char meta[P9_DIFFICULTY_MAX + P9_EFFORT_MAX + P9_PREREQ_MAX + 128];
	char prog[P9_TITLE_MAX + 96];
	int li, x, w, y, ty, done, next, course_done, total, ch, cw1, cw2, gap;
	ButtonSpec btns[2];
	int nb;

	a = c->a;
	u = c->u;
	if(!a->lesson_loaded){
		view_lesson_error(c, draw);
		return;
	}
	li = catalog_lesson_index(&a->cat, a->route.lesson_id);
	if(li < 0){
		view_lesson_error(c, draw);
		return;
	}
	l = &a->cur;
	m = &a->cat.lessons[li];
	x = 0;
	w = c->w;
	done = progress_is_done(&a->prog, l->id);

	upcopy(upcourse, (int)sizeof upcourse, m->course);
	upcopy(upid, (int)sizeof upid, m->id);
	snprint(eyebrow, sizeof eyebrow, "%s  /  %s", upcourse, upid);
	ctx_text_fitr(c, x, c->y, w, eyebrow, ColAccent, GfxFontSmall);
	c->y += role_h(GfxFontSmall) + imax(4, u->G / 2);

	memset(&wt, 0, sizeof wt);
	wrap_text_role(l->title, w, &wt, GfxFontHeading);
	ty = ctx_draw_lines_role(c, &wt, x, c->y, ColInk, GfxFontHeading,
		role_h(GfxFontHeading) + 4);
	c->y = ty + u->G / 2;
	wrap_free(&wt);

	snprint(meta, sizeof meta, "Difficulty: %s   Effort: %s   Prerequisite: %s",
		l->difficulty, l->effort, l->prereq[0] != '\0' ? l->prereq : "none");
	ctx_para(c, meta, x, w, ColMuted, u->G / 2);

	/* Text state chips: Done/Open and Progress saved/Unsaved. */
	ch = chip_height(u);
	gap = u->G / 2;
	cw1 = chip_width(u, done ? "Done" : "Open");
	cw2 = chip_width(u, a->progress_unsaved ? "Unsaved - save failed" : "Progress saved");
	if(cw1 + gap + cw2 <= w){
		ctx_chip(c, x, c->y, done ? "Done" : "Open",
			done ? ColAccentWash : ColPanel, done ? ColAccent : ColRule,
			done ? ColAccent : ColInk);
		ctx_chip(c, x + cw1 + gap, c->y,
			a->progress_unsaved ? "Unsaved - save failed" : "Progress saved",
			a->progress_unsaved ? ColErrorWash : ColPanel,
			a->progress_unsaved ? ColError : ColRule,
			a->progress_unsaved ? ColError : ColMuted);
		c->y += ch + u->G / 2;
	}else{
		ctx_chip(c, x, c->y, done ? "Done" : "Open",
			done ? ColAccentWash : ColPanel, done ? ColAccent : ColRule,
			done ? ColAccent : ColInk);
		c->y += ch + gap;
		ctx_chip(c, x, c->y,
			a->progress_unsaved ? "Unsaved - save failed" : "Progress saved",
			a->progress_unsaved ? ColErrorWash : ColPanel,
			a->progress_unsaved ? ColError : ColRule,
			a->progress_unsaved ? ColError : ColMuted);
		c->y += ch + u->G / 2;
	}
	ctx_rule(c, x, c->y, w, ColRule);
	c->y += 1 + u->G;

	if(l->summary[0] != '\0')
		ctx_para(c, l->summary, x, w, ColInk, u->G);

	if(!draw)
		u->nblock_y = l->nblocks < P9_MAX_BLOCKS ? l->nblocks : P9_MAX_BLOCKS;
	for(li = 0; li < l->nblocks; li++){
		if(!draw && li < P9_MAX_BLOCKS)
			u->block_y[li] = c->y;
		render_block(c, &l->blocks[li]);
	}

	ctx_rule(c, x, c->y, w, ColRule);
	c->y += 1 + u->G;

	nb = 0;
	btns[nb].label = done ? "Completed - mark open" : "Mark complete";
	btns[nb].primary = !done;
	btns[nb].action = ActToggleDone;
	btns[nb].arg = 0;
	nb++;
	next = lesson_next_index(a, catalog_lesson_index(&a->cat, l->id));
	if(next >= 0){
		btns[nb].label = "Next lesson";
		btns[nb].primary = done ? 1 : 0;
		btns[nb].action = ActNextLesson;
		btns[nb].arg = next;
		nb++;
	}
	y = ctx_button_pair(c, x, c->y, w, btns, nb);
	c->y = y + u->G / 2;

	if(next < 0)
		ctx_para(c, "This is the last installed lesson in this course.",
			x, w, ColMuted, u->G / 2);

	/* Real course counts and a text indicator, independent of color. */
	total = 0;
	course_done = 0;
	prog[0] = '\0';
	if(m->course_idx >= 0 && m->course_idx < a->cat.ncourse){
		course = &a->cat.courses[m->course_idx];
		total = course->nlesson;
		course_done = progress_course_done(&a->cat, &a->prog, m->course_idx);
		snprint(prog, sizeof prog, "%s: %d of %d lessons complete (%d%%)",
			course->title, course_done, total,
			total > 0 ? course_done * 100 / total : 0);
	}
	ctx_para(c, prog, x, w, ColMuted, 0);

	if(draw){
		if(done){
			if(next >= 0){
				u->primary_action = ActNextLesson;
				u->primary_arg = next;
			}
		}else{
			u->primary_action = ActToggleDone;
			u->primary_arg = 0;
		}
	}
}

/* ------------------------------------------------------------------ */
/* Shared dashboard metrics and section headings                       */

static int
dash_lessons_done(App *a)
{
	int i, n;

	n = 0;
	for(i = 0; i < a->cat.nlesson; i++)
		if(a->cat.lessons[i].valid && progress_is_done(&a->prog, a->cat.lessons[i].id))
			n++;
	return n;
}

static void
dash_exercise_counts(App *a, int *solved, int *total, int *psolved, int *ptotal)
{
	int i;

	*solved = 0;
	*total = a->nexercises;
	*psolved = 0;
	*ptotal = 0;
	for(i = 0; i < a->nexercises; i++){
		int is_solved;

		is_solved = progress_is_solved(&a->prog, a->exercises[i].id);
		if(is_solved)
			(*solved)++;
		if(a->exercises[i].is_project){
			(*ptotal)++;
			if(is_solved)
				(*psolved)++;
		}
	}
}

static void
section_heading(Ctx *c, const char *title, const char *note)
{
	Ui *u;
	int w, noteh, th, nw, y0;

	u = c->u;
	w = c->w;
	y0 = c->y;
	th = role_h(GfxFontBold);
	noteh = role_h(GfxFontSmall);
	ctx_text_fitr(c, 0, y0, w, title, ColInk, GfxFontBold);
	if(note != nil && note[0] != '\0'){
		nw = role_w(GfxFontSmall, note);
		if(nw + 14 < w)
			ctx_text_fitr(c, w - nw, y0 + th - noteh - 1, nw, note,
				ColMuted, GfxFontSmall);
	}
	c->y = y0 + th + imax(6, u->G) + 2;
}

static int
metric_card_h(void)
{
	return 14 + role_h(GfxFontSmall) + 5 + role_h(GfxFontHeading) + 2 +
		role_h(GfxFontSmall) + 14;
}

static void
metric_card(Ctx *c, int x, int y, int w, int h, const char *label,
	const char *value, const char *sub, GfxColor accent)
{
	int pad, sh, hh;

	pad = imax(14, c->u->P);
	sh = role_h(GfxFontSmall);
	hh = role_h(GfxFontHeading);
	ctx_round_fill(c, x, y, w, h, RadiusCard, ColPanel);
	ctx_round_frame(c, x, y, w, h, RadiusCard, 1, ColRule);
	ctx_stripe(c, x, y, h, RadiusCard, accent);
	ctx_text_fitr(c, x + pad, y + pad, w - 2 * pad, label, ColMuted, GfxFontSmall);
	ctx_text_fitr(c, x + pad, y + pad + sh + 5, w - 2 * pad, value, ColInk,
		GfxFontHeading);
	ctx_text_fitr(c, x + pad, y + pad + sh + 5 + hh + 2, w - 2 * pad, sub,
		ColMuted, GfxFontSmall);
}

static int
metrics_row(Ctx *c, int x, int y, int w)
{
	App *a;
	char lval[48], eval[48], pval[48], sval[48];
	char lsub[96], esub[96], psub[96], ssub[96];
	int solved, total, psolved, ptotal, done, valid, streak, active;
	int ncol, gap, cw, ch, col, row, nrows, i, cx, cy;

	a = c->a;
	done = dash_lessons_done(a);
	valid = catalog_valid_lesson_count(&a->cat);
	dash_exercise_counts(a, &solved, &total, &psolved, &ptotal);
	streak = progress_streak(&a->prog, p9today());
	active = progress_active_days(&a->prog);
	snprint(lval, sizeof lval, "%d/%d", done, valid);
	snprint(lsub, sizeof lsub, "across %d stage%s", a->cat.ncourse,
		a->cat.ncourse == 1 ? "" : "s");
	snprint(eval, sizeof eval, "%d/%d", solved, total);
	snprint(esub, sizeof esub, total > solved ? "%d open exercise%s" : "all exercises solved",
		total - solved, total - solved == 1 ? "" : "s");
	snprint(pval, sizeof pval, "%d/%d", psolved, ptotal);
	snprint(psub, sizeof psub, "%d project exercise%s", ptotal,
		ptotal == 1 ? "" : "s");
	snprint(sval, sizeof sval, "%d %s", streak, streak == 1 ? "day" : "days");
	snprint(ssub, sizeof ssub, "%d active day%s recorded", active,
		active == 1 ? "" : "s");

	ncol = 4;
	gap = 12;
	if(w < 360)
		ncol = 1;
	else if(w < 640)
		ncol = 2;
	nrows = (4 + ncol - 1) / ncol;
	cw = (w - (ncol - 1) * gap) / ncol;
	ch = metric_card_h();
	for(row = 0; row < nrows; row++){
		for(col = 0; col < ncol; col++){
			i = row * ncol + col;
			if(i >= 4)
				break;
			cx = x + col * (cw + gap);
			cy = y + row * (ch + gap);
			if(i == 0)
				metric_card(c, cx, cy, cw, ch, "LESSONS COMPLETED", lval, lsub, ColAccent);
			else if(i == 1)
				metric_card(c, cx, cy, cw, ch, "EXERCISES SOLVED", eval, esub, ColBlue);
			else if(i == 2)
				metric_card(c, cx, cy, cw, ch, "PROJECTS FINISHED", pval, psub, ColAmber);
			else
				metric_card(c, cx, cy, cw, ch, "STUDY STREAK", sval, ssub, ColBlueBorder);
		}
	}
	return nrows * ch + (nrows - 1) * gap;
}

/* ------------------------------------------------------------------ */
/* Dashboard                                                           */

static int
continue_hero(Ctx *c, int x, int y, int w, int target, int have_last)
{
	App *a;
	Ui *u;
	LessonMeta *m;
	Course *co;
	WrapList wt, wm, ws;
	char meta[P9_TITLE_MAX + P9_DIFFICULTY_MAX + P9_EFFORT_MAX + 64];
	char ptext[P9_ID_MAX + 128];
	char btnlabel[48];
	int pad, inner_x, inner_w, th, lh, sh, h, ty, bh, bw, by;
	int ci, done, total, pct, barh, meta_n;

	a = c->a;
	u = c->u;
	m = &a->cat.lessons[target];
	pad = imax(16, u->P + 4);
	inner_x = x + pad;
	inner_w = w - 2 * pad;
	if(inner_w < 40)
		inner_w = 40;
	th = role_h(GfxFontHeading) + 4;
	lh = line_h(u);
	sh = role_h(GfxFontSmall);
	memset(&wt, 0, sizeof wt);
	memset(&wm, 0, sizeof wm);
	memset(&ws, 0, sizeof ws);
	wrap_text_role(m->title, inner_w, &wt, GfxFontHeading);
	ci = m->course_idx;
	if(ci >= 0 && ci < a->cat.ncourse){
		co = &a->cat.courses[ci];
		snprint(meta, sizeof meta, "%s  -  %s  -  %s", co->title,
			m->difficulty, m->effort);
		done = progress_course_done(&a->cat, &a->prog, ci);
		total = co->nlesson;
		pct = total > 0 ? done * 100 / total : 0;
		snprint(ptext, sizeof ptext, "%s course progress  -  %d/%d lessons (%d%%)",
			co->id, done, total, pct);
	}else{
		snprint(meta, sizeof meta, "%s  -  %s  -  %s", m->id,
			m->difficulty, m->effort);
		done = 0;
		total = 0;
		pct = 0;
		snprint(ptext, sizeof ptext, "Lessons completed: %d/%d", done, total);
	}
	wrap_text(meta, inner_w, &wm);
	if(m->summary[0] != '\0')
		wrap_text(m->summary, inner_w, &ws);
	meta_n = 4;
	if(ws.n > meta_n)
		ws.n = meta_n;
	bh = button_height(u);
	(void)have_last;
	snprint(btnlabel, sizeof btnlabel, "Open lesson ->");
	bw = button_width(u, btnlabel, 1);
	if(bw > inner_w)
		bw = inner_w;
	barh = 8;
	h = pad + sh + 8 + wt.n * th + 8 + wm.n * lh + 6 + ws.n * lh +
		12 + sh + 6 + barh + 16 + bh + pad;
	by = y + h - pad - bh;

	ctx_round_fill(c, x, y, w, h, RadiusCard, ColPanel);
	ctx_round_frame(c, x, y, w, h, RadiusCard, 1, ColRule);
	ctx_stripe(c, x, y, h, RadiusCard, ColBlue);
	ty = y + pad;
	ctx_text_fitr(c, inner_x, ty, inner_w, "CONTINUE LEARNING",
		ColBlueBorder, GfxFontSmall);
	ty += sh + 8;
	ty = ctx_draw_lines_role(c, &wt, inner_x, ty, ColInk, GfxFontHeading, th);
	ty += 8;
	ty = ctx_draw_lines_role(c, &wm, inner_x, ty, ColMuted, GfxFontBody, lh);
	ty += 6;
	if(ws.n > 0){
		ty = ctx_draw_lines_role(c, &ws, inner_x, ty, ColInk, GfxFontBody, lh);
		ty += 12;
	}
	ctx_text_fitr(c, inner_x, ty, inner_w, ptext, ColMuted, GfxFontSmall);
	ty += sh + 6;
	ctx_round_fill(c, inner_x, ty, inner_w, barh, RadiusPill, ColRule);
	if(total > 0 && done > 0){
		int fw, ease;

		ease = progress_eased(a);
		fw = (int)((long)inner_w * done * ease / ((long)total * 256));
		if(fw > 0 && fw < 1)
			fw = 1;
		if(fw > inner_w)
			fw = inner_w;
		if(fw > 0)
			ctx_round_fill(c, inner_x, ty, fw, barh, RadiusPill, ColBlue);
	}
	ctx_hit(c, x, y, w, h, ActOpenLesson, target);
	ctx_button(c, inner_x, by, bw, btnlabel, 1, ActOpenLesson, target);
	wrap_free(&wt);
	wrap_free(&wm);
	wrap_free(&ws);
	return h;
}

typedef struct ActItem ActItem;
struct ActItem {
	char title[P9_TITLE_MAX + 32];
	char sub[P9_ID_MAX * 2 + 96];
	int lesson;
	GfxColor col;
};

static int
build_activity(App *a, ActItem *items, int max)
{
	int n, i, li, ei, found;
	char date[64];

	n = 0;
	li = catalog_lesson_index(&a->cat, a->prog.last);
	if(li >= 0 && n < max){
		snprint(items[n].title, sizeof items[n].title, "Opened %s",
			a->cat.lessons[li].title);
		snprint(items[n].sub, sizeof items[n].sub, "%s  -  last lesson viewed",
			a->cat.lessons[li].id);
		items[n].lesson = li;
		items[n].col = ColBlueBorder;
		n++;
	}
	for(i = a->prog.ndone - 1; i >= 0 && n < max; i--){
		if(strcmp(a->prog.done[i], a->prog.last) == 0)
			continue;
		li = catalog_lesson_index(&a->cat, a->prog.done[i]);
		if(li < 0)
			continue;
		snprint(items[n].title, sizeof items[n].title, "Completed %s",
			a->cat.lessons[li].title);
		snprint(items[n].sub, sizeof items[n].sub, "%s  -  marked complete",
			a->cat.lessons[li].id);
		items[n].lesson = li;
		items[n].col = ColAccent;
		n++;
	}
	for(i = a->prog.nsolved - 1; i >= 0 && n < max; i--){
		found = -1;
		for(ei = 0; ei < a->nexercises; ei++){
			if(strcmp(a->exercises[ei].id, a->prog.solved[i]) == 0){
				found = ei;
				break;
			}
		}
		if(found < 0)
			continue;
		snprint(items[n].title, sizeof items[n].title, "Solved %s",
			a->exercises[found].title);
		snprint(items[n].sub, sizeof items[n].sub, "%s  -  exercise marked solved",
			a->exercises[found].lesson_id);
		items[n].lesson = a->exercises[found].lesson_idx;
		items[n].col = ColAmber;
		n++;
	}
	if(n < max && a->prog.ndays > 0){
		format_day(a->prog.days[a->prog.ndays - 1], date, (int)sizeof date);
		snprint(items[n].title, sizeof items[n].title, "Studied on %s", date);
		snprint(items[n].sub, sizeof items[n].sub, "%d active day%s recorded locally",
			a->prog.ndays, a->prog.ndays == 1 ? "" : "s");
		items[n].lesson = -1;
		items[n].col = ColAmber;
		n++;
	}
	return n;
}

static int
activity_panel(Ctx *c, int x, int y, int w)
{
	App *a;
	Ui *u;
	ActItem items[6];
	WrapList wl1, wl2;
	char empty_text[] = "Open a lesson, solve an exercise, or run code in the Playground. Real local progress appears here.";
	int pad, inner_x, inner_w, h, ty, n, i, row_h, lh, sh;
	GfxColor col;

	a = c->a;
	u = c->u;
	pad = 16;
	inner_x = x + pad;
	inner_w = w - 2 * pad;
	if(inner_w < 40)
		inner_w = 40;
	lh = line_h(u);
	sh = role_h(GfxFontSmall);
	n = build_activity(a, items, 5);
	row_h = role_h(GfxFontBody) + 2 + sh + 10;
	memset(&wl1, 0, sizeof wl1);
	memset(&wl2, 0, sizeof wl2);
	if(n == 0){
		wrap_text_role("No activity yet.", inner_w - 16, &wl1, GfxFontBold);
		wrap_text_role(empty_text, inner_w - 16, &wl2, GfxFontBody);
		h = pad + role_h(GfxFontBold) + 10 + wl1.n * (role_h(GfxFontBold) + 4) +
			6 + wl2.n * lh + pad;
	}else
		h = pad + role_h(GfxFontBold) + 10 + n * row_h + pad;
	ctx_round_fill(c, x, y, w, h, RadiusCard, ColPanel);
	ctx_round_frame(c, x, y, w, h, RadiusCard, 1, ColRule);
	ctx_text_fitr(c, inner_x, y + pad, inner_w, "Recent activity", ColInk, GfxFontBold);
	ty = y + pad + role_h(GfxFontBold) + 10;
	if(n == 0){
		ctx_fill(c, inner_x, ty + 2, 6, 6, ColMuted);
		ty = ctx_draw_lines_role(c, &wl1, inner_x + 16, ty, ColInk, GfxFontBold,
			role_h(GfxFontBold) + 4);
		ty += 6;
		ty = ctx_draw_lines_role(c, &wl2, inner_x + 16, ty, ColMuted, GfxFontBody, lh);
		wrap_free(&wl1);
		wrap_free(&wl2);
	}else{
		for(i = 0; i < n; i++){
			col = items[i].col;
			ctx_fill(c, inner_x, ty + imax(4, role_h(GfxFontBody) / 2 - 2), 6, 6, col);
			ctx_text_fitr(c, inner_x + 16, ty, inner_w - 16, items[i].title,
				ColInk, GfxFontBody);
			ctx_text_fitr(c, inner_x + 16, ty + role_h(GfxFontBody) + 2,
				inner_w - 16, items[i].sub, ColMuted, GfxFontSmall);
			if(items[i].lesson >= 0)
				ctx_hit(c, x + 6, ty - 4, w - 12, row_h - 2, ActOpenLesson, items[i].lesson);
			ty += row_h;
		}
	}
	return h;
}

static int
stage_row(Ctx *c, int x, int y, int w, int ci)
{
	App *a;
	Course *co;
	char idx[16], cnt[32], sub[P9_TITLE_MAX + 96];
	int pad, inner_x, inner_w, done, total, pct, h, ty, barh, sh, bh, cntw, fw, ease;
	GfxColor barcol;

	a = c->a;
	co = &a->cat.courses[ci];
	pad = imax(14, c->u->P);
	inner_x = x + pad;
	inner_w = w - 2 * pad;
	if(inner_w < 40)
		inner_w = 40;
	sh = role_h(GfxFontSmall);
	bh = role_h(GfxFontBold);
	done = progress_course_done(&a->cat, &a->prog, ci);
	total = co->nlesson;
	pct = total > 0 ? done * 100 / total : 0;
	snprint(idx, sizeof idx, "%02d", ci + 1);
	snprint(cnt, sizeof cnt, "%d/%d", done, total);
	snprint(sub, sizeof sub, "%s  -  %d lesson%s  -  %d%% complete",
		co->meta[0] != '\0' ? co->meta : "stage", total,
		total == 1 ? "" : "s", pct);
	barh = 8;
	h = pad + bh + 10 + barh + 10 + sh + pad;
	barcol = total > 0 && done >= total ? ColAccent : (done > 0 ? ColBlue : ColRule);
	ctx_round_fill(c, x, y, w, h, RadiusCard, ColPanel);
	ctx_round_frame(c, x, y, w, h, RadiusCard, 1, ColRule);
	ctx_stripe(c, x, y, h, RadiusCard, done > 0 ? ColAccent : ColRule);
	ctx_text_fitr(c, inner_x, y + pad, 30, idx, ColAccent, GfxFontSmall);
	cntw = role_w(GfxFontBold, cnt) + 4;
	ctx_text_fitr(c, inner_x + 30, y + pad, inner_w - 30 - cntw, co->title,
		ColInk, GfxFontBold);
	ctx_text_fitr(c, inner_x + inner_w - cntw, y + pad, cntw, cnt, ColMuted, GfxFontBold);
	ty = y + pad + bh + 10;
	ctx_round_fill(c, inner_x, ty, inner_w, barh, RadiusPill, ColRule);
	if(total > 0 && done > 0){
		ease = progress_eased(a);
		fw = (int)((long)inner_w * done * ease / ((long)total * 256));
		if(fw > 0 && fw < 1)
			fw = 1;
		if(fw > inner_w)
			fw = inner_w;
		if(fw > 0)
			ctx_round_fill(c, inner_x, ty, fw, barh, RadiusPill, barcol);
	}
	ctx_text_fitr(c, inner_x, ty + barh + 10, inner_w, sub, ColMuted, GfxFontSmall);
	ctx_hit(c, x, y, w, h, ActOpenCourse, ci);
	return h;
}

static void
view_dashboard(Ctx *c, int draw)
{
	App *a;
	Ui *u;
	int x, w, li, ci, target, have_last, gap, mh, h, h1, h2, y0;
	int leftw, rightw;

	a = c->a;
	u = c->u;
	x = 0;
	w = c->w;
	gap = u->G;
	(void)draw;

	view_header(c, "OVERVIEW", "Dashboard",
		"Native Plan 9 C, offline. Build commands, libraries, and interfaces for 9front one stage at a time.");

	mh = metrics_row(c, x, c->y, w);
	c->y += mh + gap + 4;

	have_last = 0;
	target = catalog_lesson_index(&a->cat, a->prog.last);
	if(target >= 0)
		have_last = 1;
	else{
		for(li = 0; li < a->cat.nlesson; li++){
			if(!a->cat.lessons[li].valid)
				continue;
			if(!progress_is_done(&a->prog, a->cat.lessons[li].id)){
				target = li;
				break;
			}
			if(target < 0)
				target = li;
		}
	}
	y0 = c->y;
	if(w >= 760){
		leftw = w * 58 / 100;
		if(leftw < 400)
			leftw = 400;
		if(w - leftw - 16 < 260)
			leftw = w - 16 - 260;
		rightw = w - leftw - 16;
		if(target >= 0)
			h1 = continue_hero(c, x, y0, leftw, target, have_last);
		else{
			h1 = 0;
		}
		h2 = activity_panel(c, x + leftw + 16, y0, rightw);
		if(target >= 0)
			h = h1 > h2 ? h1 : h2;
		else
			h = h2;
		c->y = y0 + h + gap + 4;
	}else{
		if(target >= 0){
			h1 = continue_hero(c, x, y0, w, target, have_last);
			c->y = y0 + h1 + gap;
			h2 = activity_panel(c, x, c->y, w);
			c->y += h2 + gap + 4;
		}else{
			c->y = y0;
			h2 = activity_panel(c, x, c->y, w);
			c->y += h2 + gap + 4;
		}
	}
	if(target < 0){
		render_text_panel(c, "NO INSTALLED LESSONS", nil,
			"No valid lessons were found in the content root. Check lessons/index and the lesson files, or use Settings to review paths.",
			ColAmberWash, ColAmber, ColAmber, ColAmber);
	}

	section_heading(c, "Stage progress", a->cat.ncourse > 0 ? "All curriculum stages" : nil);
	if(a->cat.ncourse == 0){
		render_text_panel(c, "NO INSTALLED COURSES", nil,
			"The local catalog has no courses. Add a course to lessons/index and restart with -c.",
			ColPanel, ColRule, ColAmber, ColAmber);
	}else{
		for(ci = 0; ci < a->cat.ncourse; ci++){
			h = stage_row(c, x, c->y, w, ci);
			c->y += h + imax(6, u->G - 2);
		}
	}
	c->y += gap / 2;
	{
		ButtonSpec btns[2];

		btns[0].label = "Browse courses";
		btns[0].primary = 0;
		btns[0].action = ActNavCourses;
		btns[0].arg = 0;
		btns[1].label = "Open Playground";
		btns[1].primary = 0;
		btns[1].action = ActNavPlayground;
		btns[1].arg = 0;
		c->y = ctx_button_pair(c, x, c->y, w, btns, 2) + gap;
	}
	if(draw){
		if(target >= 0){
			u->primary_action = ActOpenLesson;
			u->primary_arg = target;
		}else{
			u->primary_action = ActNone;
			u->primary_arg = 0;
		}
	}
}

/* ------------------------------------------------------------------ */
/* Course browser                                                      */

static int
course_next_lesson(App *a, int ci)
{
	Course *co;
	int i, li, first;

	if(ci < 0 || ci >= a->cat.ncourse)
		return -1;
	co = &a->cat.courses[ci];
	first = -1;
	for(i = 0; i < co->nlesson; i++){
		li = co->first_lesson + i;
		if(li < 0 || li >= a->cat.nlesson)
			continue;
		if(!a->cat.lessons[li].valid)
			continue;
		if(first < 0)
			first = li;
		if(!progress_is_done(&a->prog, a->cat.lessons[li].id))
			return li;
	}
	return first;
}

static int
course_select_card(Ctx *c, int x, int y, int w, int ci, int selected)
{
	App *a;
	Ui *u;
	Course *co;
	WrapList wt;
	char idup[P9_ID_MAX * 2];
	char meta[P9_TITLE_MAX + 32];
	char line[96];
	int pad, gap, inner_x, inner_w, lh, done, total, pct, h, ty;
	int amt, hov;
	GfxColor border, bar, cntcol;

	a = c->a;
	u = c->u;
	co = &a->cat.courses[ci];
	pad = imax(6, u->G);
	gap = imax(2, u->G / 2);
	inner_x = x + pad + 4;
	inner_w = w - 2 * pad - 4;
	if(inner_w < 24)
		inner_w = 24;
	lh = line_h(u);
	done = progress_course_done(&a->cat, &a->prog, ci);
	total = co->nlesson;
	pct = total > 0 ? done * 100 / total : 0;
	upcopy(idup, (int)sizeof idup, co->id);
	memset(&wt, 0, sizeof wt);
	wrap_text(co->title, inner_w, &wt);
	snprint(meta, sizeof meta, "%s", co->meta[0] != '\0' ? co->meta : "installed course");
	snprint(line, sizeof line, "%d/%d lesson%s complete (%d%%)", done, total,
		total == 1 ? "" : "s", pct);

	h = pad + u->U + gap + wt.n * lh + gap + u->U + gap / 2 + u->U + pad;
	hov = ctx_hover(c, x, y, w, h);
	amt = 0;
	if(c->draw)
		amt = anim_amount(c->a, anim_key(4, ci, (int)strhash(co->id)),
			selected ? 256 : (hov ? 128 : 0));
	border = mix_color(ColRule, ColAccent, amt);
	bar = mix_color(done > 0 ? ColMuted : ColRule, ColAccent, amt);
	cntcol = done > 0 ? ColAccent : ColMuted;

	ctx_round_fill(c, x, y, w, h, RadiusCard, mix_color(ColPanel, ColRaised, amt));
	ctx_round_frame(c, x, y, w, h, RadiusCard, 1, border);
	ctx_stripe(c, x, y, h, RadiusCard, bar);
	ctx_text_fit(c, inner_x, y + pad, inner_w - gfx_text_width("SELECTED") - gap,
		idup, ColAccent);
	if(selected)
		ctx_text_fit(c, inner_x + inner_w - gfx_text_width("SELECTED"),
			y + pad, gfx_text_width("SELECTED"), "SELECTED", ColAccent);
	ty = y + pad + u->U + gap;
	ty = ctx_draw_lines(c, &wt, inner_x, ty, ColInk);
	ty += gap;
	ctx_text_fit(c, inner_x, ty, inner_w, meta, ColMuted);
	ty += u->U + gap / 2;
	ctx_text_fit(c, inner_x, ty, inner_w, line, cntcol);
	ctx_hit(c, x, y, w, h, ActOpenCourse, ci);
	wrap_free(&wt);
	return h;
}

static int
course_lesson_row(Ctx *c, int x, int y, int w, int li, int current)
{
	App *a;
	Ui *u;
	LessonMeta *m;
	WrapList wt;
	char idup[P9_ID_MAX * 2];
	char num[16];
	char meta[P9_ID_MAX * 2 + P9_DIFFICULTY_MAX + P9_EFFORT_MAX + P9_PREREQ_MAX + 64];
	char state[P9_ERROR_MAX + 64];
	int pad, gap, inner_x, inner_w, lh, numw, h, ty, done, hov, amt;
	GfxColor bg, bar, stcol, bd;

	a = c->a;
	u = c->u;
	m = &a->cat.lessons[li];
	pad = imax(6, u->G);
	gap = imax(2, u->G / 2);
	inner_x = x + pad + 4;
	inner_w = w - 2 * pad - 4;
	if(inner_w < 24)
		inner_w = 24;
	lh = line_h(u);
	done = m->valid && progress_is_done(&a->prog, m->id);
	upcopy(idup, (int)sizeof idup, m->id);
	snprint(num, sizeof num, "L%02d", m->order + 1);
	numw = gfx_text_width(num) + u->G;
	if(numw > inner_w / 2)
		numw = 0;

	/* Title wraps below the compact heading line on narrow widths. */
	memset(&wt, 0, sizeof wt);
	if(inner_w - numw < 120)
		wrap_text(m->title, inner_w, &wt);
	else
		wrap_text(m->title, inner_w - numw, &wt);
	snprint(meta, sizeof meta, "%s  -  %s  -  %s  -  Prereq: %s",
		idup, m->difficulty, m->effort,
		m->prereq[0] != '\0' ? m->prereq : "none");
	if(!m->valid)
		snprint(state, sizeof state, "Error  -  %s (near line %d)",
			m->error[0] != '\0' ? m->error : "invalid lesson metadata",
			m->error_line > 0 ? m->error_line : 0);
	else if(done)
		snprint(state, sizeof state, "Done  -  marked complete");
	else
		snprint(state, sizeof state, "Open  -  not completed yet");

	ty = y + pad;
	if(inner_w - numw < 120){
		/* Stacked title layout. */
		h = pad + lh + wt.n * lh + lh + lh + pad;
	}else{
		h = pad + wt.n * lh + lh + lh + pad;
	}
	hov = ctx_hover(c, x, y, w, h);
	amt = 0;
	if(c->draw)
		amt = anim_amount(c->a, anim_key(6, li, 0), hov ? 110 : 0);
	bg = !m->valid ? ColErrorWash :
		(current ? mix_color(ColRaised, ColBlueWash, amt / 3) :
		mix_color(ColPanel, ColRaised, amt));
	bd = !m->valid ? ColError :
		(current ? mix_color(ColRule, ColBlueBorder, amt / 2) :
		mix_color(ColRule, ColBlueBorder, amt));
	bar = !m->valid ? ColError : (done ? ColAccent : (current ? ColAccent : ColRule));
	stcol = !m->valid ? ColError : (done ? ColAccent : ColMuted);

	ctx_round_fill(c, x, y, w, h, RadiusCard, bg);
	ctx_round_frame(c, x, y, w, h, RadiusCard, 1, bd);
	ctx_stripe(c, x, y, h, RadiusCard, bar);

	if(inner_w - numw < 120){
		ctx_text_fit(c, inner_x, ty, inner_w, num, ColAccent);
		ty += lh;
		ty = ctx_draw_lines(c, &wt, inner_x, ty, ColInk);
	}else{
		ctx_text_fit(c, inner_x, ty, numw - gap, num, ColAccent);
		(void)ctx_draw_lines(c, &wt, inner_x + numw, ty, ColInk);
		ty += wt.n * lh;
	}
	ctx_text_fit(c, inner_x, ty, inner_w, meta, ColMuted);
	ty += lh;
	ctx_text_fit(c, inner_x, ty, inner_w, state, stcol);
	ctx_hit(c, x, y, w, h, ActOpenLesson, li);
	wrap_free(&wt);
	return h;
}

static int
course_detail_panel(Ctx *c, int x, int y, int w, int ci)
{
	App *a;
	Ui *u;
	Course *co;
	WrapList wt, ws;
	char idup[P9_ID_MAX * 2];
	char meta[P9_TITLE_MAX + 64];
	char cnt[P9_TITLE_MAX + 128];
	int pad, gap, inner_x, inner_w, lh, done, total, pct, h, ty, barh, barw, fillw, ease;
	const char *phase;
	GfxColor phasecol;

	a = c->a;
	u = c->u;
	co = &a->cat.courses[ci];
	pad = u->P;
	gap = imax(2, u->G / 2);
	inner_x = x + pad + 4;
	inner_w = w - 2 * pad - 4;
	if(inner_w < 24)
		inner_w = 24;
	lh = line_h(u);
	done = progress_course_done(&a->cat, &a->prog, ci);
	total = co->nlesson;
	pct = total > 0 ? done * 100 / total : 0;
	if(total == 0)
		phase = "No lessons installed";
	else if(done >= total)
		phase = "Complete";
	else if(done > 0)
		phase = "In progress";
	else
		phase = "Not started";
	phasecol = done >= total && total > 0 ? ColAccent : ColMuted;
	upcopy(idup, (int)sizeof idup, co->id);
	snprint(meta, sizeof meta, "%s  -  course difficulty / project: %s",
		idup, co->meta[0] != '\0' ? co->meta : "not specified");
	snprint(cnt, sizeof cnt, "%d of %d lessons complete (%d%%)  -  %s",
		done, total, pct, phase);
	memset(&wt, 0, sizeof wt);
	memset(&ws, 0, sizeof ws);
	wrap_text(co->title, inner_w, &wt);
	if(co->summary[0] != '\0')
		wrap_text(co->summary, inner_w, &ws);

	h = pad + u->U + gap + wt.n * lh + gap + u->U + gap;
	if(ws.n > 0)
		h += ws.n * lh + gap;
	h += u->U + gap + imax(4, u->G / 2) + pad;
	barh = imax(4, u->G / 2);

	ctx_round_fill(c, x, y, w, h, RadiusCard, ColPanel);
	ctx_round_frame(c, x, y, w, h, RadiusCard, 1, ColRule);
	ctx_stripe(c, x, y, h, RadiusCard, done > 0 ? ColAccent : ColRule);

	ty = y + pad;
	ctx_text_fit(c, inner_x, ty, inner_w, idup, ColAccent);
	ty += u->U + gap;
	ty = ctx_draw_lines(c, &wt, inner_x, ty, ColInk);
	ty += gap;
	ctx_text_fit(c, inner_x, ty, inner_w, meta, ColMuted);
	ty += u->U + gap;
	if(ws.n > 0){
		ty = ctx_draw_lines(c, &ws, inner_x, ty, ColInk);
		ty += gap;
	}
	ctx_text_fit(c, inner_x, ty, inner_w, cnt, phasecol);
	ty += u->U + gap;
	barw = inner_w;
	if(barw < 1)
		barw = 1;
	ctx_round_fill(c, inner_x, ty, barw, barh, RadiusPill, ColRule);
	if(total > 0 && done > 0){
		ease = progress_eased(a);
		fillw = (int)((long)barw * done * ease / ((long)total * 256));
		if(fillw > 0 && fillw < 1)
			fillw = 1;
		if(fillw > barw)
			fillw = barw;
		if(fillw > 0)
			ctx_round_fill(c, inner_x, ty, fillw, barh, RadiusPill, ColAccent);
	}
	wrap_free(&wt);
	wrap_free(&ws);
	return h;
}

static void
view_courses(Ctx *c, int draw)
{
	App *a;
	Ui *u;
	Course *co;
	ButtonSpec btns[2];
	char line[256];
	int x, w, gap, y0, yl, yr, yend, ci, sel, next, i, li, split;
	int leftw, right_x, right_w, nb, h, installed, totaldone;

	a = c->a;
	u = c->u;
	x = 0;
	w = c->w;
	gap = u->G;

	installed = catalog_valid_lesson_count(&a->cat);
	totaldone = progress_total_done(&a->cat, &a->prog);
	snprint(line, sizeof line, "%d installed course%s  -  %d valid lesson%s  -  %d complete",
		a->cat.ncourse, a->cat.ncourse == 1 ? "" : "s",
		installed, installed == 1 ? "" : "s", totaldone);
	view_header(c, "COURSE BROWSER", "Courses", line);
	ctx_rule(c, x, c->y, w, ColRule);
	c->y += 1 + gap;

	if(a->cat.ncourse == 0){
		render_text_panel(c, "NO INSTALLED COURSES", nil,
			"No courses are present in the local catalog. Add at least one @course with lessons to lessons/index, then choose Reload from a lesson error page or restart p9academy.",
			ColAmberWash, ColAmber, ColAmber, ColAmber);
		if(draw){
			u->primary_action = ActNone;
			u->primary_arg = 0;
		}
		return;
	}

	sel = u->selected_course;
	if(sel < 0 || sel >= a->cat.ncourse){
		sel = catalog_course_index(&a->cat, a->route.course_id);
		if(sel < 0)
			sel = 0;
	}
	u->selected_course = sel;
	if(a->route.type == RouteCourses && strcmp(a->route.course_id, a->cat.courses[sel].id) != 0)
		snprint(a->route.course_id, sizeof a->route.course_id, "%s", a->cat.courses[sel].id);
	next = course_next_lesson(a, sel);

	ctx_line(c, x, w, "INSTALLED COURSES", ColMuted, u->G / 2);
	y0 = c->y;
	split = !u->compact && w >= 680;
	if(split){
		leftw = w * 36 / 100;
		if(leftw < 240)
			leftw = 240;
		if(w - leftw - gap < 300)
			leftw = w - gap - 300;
		if(leftw < 200)
			leftw = 200;
		right_x = x + leftw + gap;
		right_w = w - leftw - gap;
		yl = y0;
		for(ci = 0; ci < a->cat.ncourse; ci++){
			h = course_select_card(c, x, yl, leftw, ci, ci == sel);
			yl += h + gap / 2;
		}
		yr = y0;
		h = course_detail_panel(c, right_x, yr, right_w, sel);
		yr += h + gap;
		co = &a->cat.courses[sel];
		ctx_text_fit(c, right_x, yr, right_w, "LESSONS IN THIS COURSE", ColMuted);
		yr += u->U + gap / 2;
		for(i = 0; i < co->nlesson; i++){
			li = co->first_lesson + i;
			if(li < 0 || li >= a->cat.nlesson)
				continue;
			h = course_lesson_row(c, right_x, yr, right_w, li, 0);
			yr += h + gap / 2;
		}
		if(co->nlesson == 0){
			ctx_para(c, "This course has no installed lessons.", right_x, right_w, ColMuted, gap);
			yr += 0;
		}
		yend = yl > yr ? yl : yr;
		c->y = yend + gap / 2;
	}else{
		yl = y0;
		for(ci = 0; ci < a->cat.ncourse; ci++){
			h = course_select_card(c, x, yl, w, ci, ci == sel);
			yl += h + gap / 2;
		}
		yl += gap / 2;
		h = course_detail_panel(c, x, yl, w, sel);
		yl += h + gap;
		co = &a->cat.courses[sel];
		ctx_text_fit(c, x, yl, w, "LESSONS IN THIS COURSE", ColMuted);
		yl += u->U + gap / 2;
		for(i = 0; i < co->nlesson; i++){
			li = co->first_lesson + i;
			if(li < 0 || li >= a->cat.nlesson)
				continue;
			h = course_lesson_row(c, x, yl, w, li, 0);
			yl += h + gap / 2;
		}
		if(co->nlesson == 0)
			ctx_para(c, "This course has no installed lessons.", x, w, ColMuted, gap);
		c->y = yl;
	}

	ctx_rule(c, x, c->y, w, ColRule);
	c->y += 1 + gap;

	if(next >= 0){
		snprint(line, sizeof line, "Next in %s: %s - %s",
			a->cat.courses[sel].id, a->cat.lessons[next].id,
			a->cat.lessons[next].title);
		ctx_text_fit(c, x, c->y, w, line, ColMuted);
		c->y += u->U + gap / 2;
	}

	nb = 0;
	if(a->nhist > 0){
		btns[nb].label = "Back";
		btns[nb].primary = 0;
		btns[nb].action = ActBack;
		btns[nb].arg = 0;
		nb++;
	}
	if(next >= 0){
		btns[nb].label = "Open next lesson";
		btns[nb].primary = 1;
		btns[nb].action = ActOpenLesson;
		btns[nb].arg = next;
		nb++;
	}
	if(nb > 0)
		c->y = ctx_button_pair(c, x, c->y, w, btns, nb) + gap;

	if(draw){
		if(next >= 0){
			u->primary_action = ActOpenLesson;
			u->primary_arg = next;
		}else{
			u->primary_action = ActNone;
			u->primary_arg = 0;
		}
	}
}

/* ------------------------------------------------------------------ */
/* Shared form controls for the desktop views                          */

static int
pill_h(Ui *u)
{
	(void)u;
	return role_h(GfxFontBold) + 14;
}

static int
pill_w(Ui *u, const char *label)
{
	(void)u;
	return role_w(GfxFontBold, label) + 26;
}

static void
ctx_pill(Ctx *c, int x, int y, int w, int h, const char *label, int selected,
	int action, int arg)
{
	GfxColor bg, border, ink;
	int ty, hov, amt;

	hov = ctx_hover(c, x, y, w, h);
	amt = 0;
	if(c->draw)
		amt = anim_amount(c->a,
			anim_key(3, action, arg ^ (int)strhash(label)),
			selected ? 256 : (hov ? 128 : 0));
	bg = mix_color(ColPanel, ColBlueWash, amt);
	border = mix_color(ColRule, ColBlueBorder, amt);
	ink = mix_color(ColInk, ColBlueBorder, amt);
	ctx_round_fill(c, x, y, w, h, RadiusPill, bg);
	ctx_round_frame(c, x, y, w, h, RadiusPill, 1, border);
	ty = y + (h - role_h(GfxFontBold)) / 2;
	ctx_text_fitr(c, x + 10, ty, w - 20, label, ink, GfxFontBold);
	if(action != ActNone)
		ctx_hit(c, x, y, w, h, action, arg);
}

/* ------------------------------------------------------------------ */
/* Code Playground: editor, selection, compiler and output panes       */

static int
pg_line_count_buf(const char *s, int len)
{
	int i, n;

	n = 1;
	for(i = 0; i < len; i++)
		if(s[i] == '\n')
			n++;
	return n;
}

static void
pg_line_bounds(const char *s, int len, int line, int *start, int *end)
{
	int i, ln, a;

	ln = 0;
	a = 0;
	for(i = 0; i <= len; i++){
		if(i == len || s[i] == '\n'){
			if(ln == line){
				*start = a;
				*end = i;
				return;
			}
			ln++;
			a = i + 1;
		}
	}
	*start = len;
	*end = len;
}

static int
pg_pos_line_col(const Playground *pg, int pos, int *line, int *col)
{
	int i, ln, a;

	if(pos < 0)
		pos = 0;
	if(pos > pg->len)
		pos = pg->len;
	ln = 0;
	a = 0;
	for(i = 0; i < pos; i++){
		if(pg->code[i] == '\n'){
			ln++;
			a = i + 1;
		}
	}
	*line = ln;
	*col = pos - a;
	return pos;
}

static int
pg_disp_col(const char *line, int rawlen, int rawpos)
{
	int i, w;

	if(rawpos > rawlen)
		rawpos = rawlen;
	w = 0;
	for(i = 0; i < rawpos; i++){
		if(line[i] == '\t')
			w += 4;
		else
			w++;
	}
	return w;
}

static int
pg_col_to_raw(const char *line, int rawlen, int wantcol)
{
	int i, w, nw;

	if(wantcol <= 0)
		return 0;
	w = 0;
	for(i = 0; i < rawlen; i++){
		nw = w + (line[i] == '\t' ? 4 : 1);
		if(wantcol < nw)
			return (wantcol - w) * 2 >= (nw - w) ? i + 1 : i;
		w = nw;
	}
	return rawlen;
}

static void
pg_sel_range(const Playground *pg, int *s0, int *s1)
{
	if(!pg->has_sel || pg->anchor == pg->cursor){
		*s0 = pg->cursor;
		*s1 = pg->cursor;
		return;
	}
	if(pg->anchor < pg->cursor){
		*s0 = pg->anchor;
		*s1 = pg->cursor;
	}else{
		*s0 = pg->cursor;
		*s1 = pg->anchor;
	}
}

static void
pg_delete_range(Playground *pg, int s0, int s1)
{
	int n;

	if(s0 < 0)
		s0 = 0;
	if(s1 > pg->len)
		s1 = pg->len;
	if(s1 <= s0)
		return;
	n = pg->len - s1;
	if(n > 0)
		memmove(pg->code + s0, pg->code + s1, (unsigned long)n);
	pg->len -= s1 - s0;
	pg->code[pg->len] = '\0';
	pg->cursor = s0;
	pg->anchor = s0;
	pg->has_sel = 0;
}

static void
pg_replace_selection(Playground *pg, const char *text, int n)
{
	int s0, s1, room, k;

	pg_sel_range(pg, &s0, &s1);
	if(s1 > s0)
		pg_delete_range(pg, s0, s1);
	if(n < 0)
		n = 0;
	room = (int)sizeof pg->code - 1 - pg->len;
	if(n > room)
		n = room;
	if(n > 0){
		memmove(pg->code + pg->cursor + n, pg->code + pg->cursor,
			(unsigned long)(pg->len - pg->cursor));
		for(k = 0; k < n; k++)
			pg->code[pg->cursor + k] = text[k];
		pg->len += n;
		pg->cursor += n;
		pg->code[pg->len] = '\0';
	}
	pg->anchor = pg->cursor;
	pg->has_sel = 0;
}

static void
pg_keep_visible(App *a)
{
	Playground *pg;
	Ui *u;
	int line, col, vis, nlines;

	pg = &a->pg;
	u = &a->ui;
	vis = u->pg_visible > 0 ? u->pg_visible : 16;
	pg_pos_line_col(pg, pg->cursor, &line, &col);
	nlines = pg_line_count_buf(pg->code, pg->len);
	if(line < pg->top)
		pg->top = line;
	if(line >= pg->top + vis)
		pg->top = line - vis + 1;
	if(pg->top < 0)
		pg->top = 0;
	if(pg->top > nlines - 1)
		pg->top = nlines - 1;
	if(pg->top < 0)
		pg->top = 0;
	if(nlines <= vis)
		pg->top = 0;
}

static void
pg_move_cursor(App *a, int newpos, int extend)
{
	Playground *pg;
	int line, col, nlines, pos;

	pg = &a->pg;
	if(newpos < 0)
		newpos = 0;
	if(newpos > pg->len)
		newpos = pg->len;
	if(extend){
		if(!pg->has_sel)
			pg->anchor = pg->cursor;
		pg->cursor = newpos;
		pg->has_sel = pg->cursor != pg->anchor;
	}else{
		pg->cursor = newpos;
		pg->anchor = newpos;
		pg->has_sel = 0;
	}
	nlines = pg_line_count_buf(pg->code, pg->len);
	pg_pos_line_col(pg, pg->cursor, &line, &col);
	(void)nlines;
	(void)pos;
	pg_keep_visible(a);
}

static void
pg_move_vertical(App *a, int dir, int extend)
{
	Playground *pg;
	int line, col, nlines, start, end, rawcol, newline;

	pg = &a->pg;
	pg_pos_line_col(pg, pg->cursor, &line, &col);
	pg_line_bounds(pg->code, pg->len, line, &start, &end);
	rawcol = pg_disp_col(pg->code + start, end - start, col);
	nlines = pg_line_count_buf(pg->code, pg->len);
	newline = line + dir;
	if(newline < 0)
		newline = 0;
	if(newline >= nlines)
		newline = nlines - 1;
	pg_line_bounds(pg->code, pg->len, newline, &start, &end);
	{
		int nraw;

		nraw = pg_col_to_raw(pg->code + start, end - start, rawcol);
		pg_move_cursor(a, start + nraw, extend);
	}
}

static void
pg_run_action(App *a)
{
	char err[P9_ERROR_MAX];
	int rc;
	long today;

	err[0] = '\0';
	rc = playground_run(&a->pg, err, (int)sizeof err);
	a->ui.editor_focus = 0;
	a->ui.editor_dragging = 0;
	today = p9today();
	if(progress_touch_day(&a->prog, today) == 1){
		a->progress_dirty = 1;
	}
	if(rc < 0)
		app_set_status(a, StatusError, "Playground: %s",
			a->pg.err[0] != '\0' ? a->pg.err : (err[0] != '\0' ? err : "run failed"));
	else if(a->pg.ok){
		app_set_status(a, StatusOk, "Compiled and ran with %s - exit %d",
			playground_toolchain_name(), a->pg.exitcode);
		(void)app_save_progress(a, 1);
	}else if(a->pg.exitcode > 0 && a->pg.compiler_out[0] != '\0' &&
		a->pg.out[0] == '\0' && a->pg.exitcode != 0){
		app_set_status(a, StatusError, "Build or run failed - see compiler and output panes");
		(void)app_save_progress(a, 1);
	}else{
		app_set_status(a, StatusWarn, "Program exited with status %d",
			a->pg.exitcode);
		(void)app_save_progress(a, 1);
	}
}

static void
render_mono_panel(Ctx *c, const char *label, const char *text, GfxColor barcol,
	GfxColor ink, int placeholder)
{
	Ui *u;
	int x, y0, w, pad, inner_x, inner_w, clh, mono_h, sh, maxlines, nlines;
	int y, i, start, end, elen, shown;
	long pos;
	char num[32];
	char ebuf[2048];
	const char *src;
	long srclen;

	u = c->u;
	x = 0;
	w = c->w;
	y0 = c->y;
	pad = c->u->P;
	inner_x = x + pad + 4;
	inner_w = w - 2 * pad - 4;
	if(inner_w < 24)
		inner_w = 24;
	mono_h = role_h(GfxFontMono);
	clh = mono_h + (u->dense ? 2 : imax(3, u->G / 3));
	sh = role_h(GfxFontSmall);
	src = text != nil ? text : "";
	srclen = text != nil ? (long)strlen(text) : 0;
	maxlines = 10;
	if(placeholder || srclen <= 0){
		nlines = 1;
		shown = 1;
	}else{
		nlines = code_line_count(src, srclen);
		shown = nlines > maxlines ? maxlines : nlines;
	}
	{
		int h;

		h = pad + sh + imax(4, u->G / 2) + shown * clh;
		if(nlines > shown)
			h += clh;
		h += pad;
		ctx_round_fill(c, x, y0, w, h, RadiusCard, ColCodePaper);
		ctx_round_frame(c, x, y0, w, h, RadiusCard, 1, ColRule);
		ctx_stripe(c, x, y0, h, RadiusCard, barcol);
		ctx_text_fitr(c, inner_x, y0 + pad, inner_w, label,
			placeholder ? ColCodeMuted : barcol, GfxFontSmall);
		y = y0 + pad + sh + imax(4, u->G / 2);
		if(placeholder || srclen <= 0){
			ctx_text_fitr(c, inner_x, y, inner_w, src, ColCodeMuted, GfxFontMono);
			y += clh;
		}else{
			pos = 0;
			for(i = 0; i < shown; i++){
				start = (int)pos;
				while(pos < srclen && src[pos] != '\n')
					pos++;
				end = (int)pos;
				if(end > start && src[end - 1] == '\r')
					end--;
				if(pos < srclen && src[pos] == '\n')
					pos++;
				snprint(num, sizeof num, "%d", i + 1);
				ctx_text_fitr(c, inner_x, y, 3 * role_w(GfxFontMono, "0") + 6,
					num, ColCodeMuted, GfxFontMono);
				elen = expand_tabs_line(src + start, end - start, ebuf,
					(int)sizeof ebuf);
				if(elen > 0)
					ctx_text_fit_nr(c, inner_x + 4 * role_w(GfxFontMono, "0") + 8,
						y, inner_w - 4 * role_w(GfxFontMono, "0") - 8,
						ebuf, elen, ink, GfxFontMono);
				y += clh;
			}
			if(nlines > shown){
				snprint(num, sizeof num, "... %d more line%s", nlines - shown,
					nlines - shown == 1 ? "" : "s");
				ctx_text_fitr(c, inner_x, y, inner_w, num, ColCodeMuted, GfxFontMono);
				y += clh;
			}
		}
		c->y = y0 + h + u->G;
	}
}

static int
pg_number_digits(int n)
{
	int d;

	d = 1;
	while(n >= 10){
		n /= 10;
		d++;
	}
	return d;
}

static void
view_playground(Ctx *c, int draw)
{
	App *a;
	Ui *u;
	Playground *pg;
	char header[P9_TITLE_MAX + 96];
	char status[160];
	GfxColor frame;
	int x, w, pad, inner_x, inner_w, clh, mono_h, sh;
	int nlines, digits, charw, gutter_w, text_x, text_w, numw;
	int visible, code_y, box_y, box_h, rows, row, line, start, end;
	int i, elen, s0, s1, curcol, curx, ty;
	int cursor_line, cursor_col;
	long pos;
	char ebuf[2048];
	char label[128];
	char num[32];
	const char *s;
	const char *tc;

	a = c->a;
	u = c->u;
	pg = &a->pg;
	tc = playground_toolchain_name();
	x = 0;
	w = c->w;
	pad = u->P;
	inner_x = x + pad;
	inner_w = w - 2 * pad;
	if(inner_w < 40)
		inner_w = 40;
	mono_h = role_h(GfxFontMono);
	clh = mono_h + (u->dense ? 2 : imax(3, u->G / 3));
	sh = role_h(GfxFontSmall);

	snprint(header, sizeof header, "Edit the buffer, run it with %s on this machine, and read compiler diagnostics and program output below.", tc);
	view_header(c, "INTERACTIVE WORKBENCH", "Code Playground", header);

	/* Toolbar */
	{
		ButtonSpec btns[3];
		int nb;

		nb = 0;
		btns[nb].label = "Run Code";
		btns[nb].primary = 1;
		btns[nb].action = ActRunCode;
		btns[nb].arg = 0;
		nb++;
		btns[nb].label = "Reset";
		btns[nb].primary = 0;
		btns[nb].action = ActResetCode;
		btns[nb].arg = 0;
		nb++;
		btns[nb].label = "Clear output";
		btns[nb].primary = 0;
		btns[nb].action = ActClearOutput;
		btns[nb].arg = 0;
		nb++;
		c->y = ctx_button_pair(c, x, c->y, w, btns, nb) + imax(4, u->G / 2);
	}
	snprint(status, sizeof status, "Toolchain: %s   -   %d bytes   -   %d line%s   -   %s",
		tc, pg->len, pg_line_count_buf(pg->code, pg->len),
		pg_line_count_buf(pg->code, pg->len) == 1 ? "" : "s",
		u->editor_focus ? "editing (Esc releases focus)" : "click the editor to type");
	ctx_text_fitr(c, x, c->y, w, status, ColMuted, GfxFontSmall);
	c->y += sh + u->G / 2;

	/* Editor panel */
	nlines = pg_line_count_buf(pg->code, pg->len);
	visible = 16;
	digits = pg_number_digits(nlines);
	charw = role_w(GfxFontMono, "0");
	if(charw < 1)
		charw = 1;
	gutter_w = digits * charw + 14;
	pad = 10;
	box_y = c->y;
	box_h = 42 + visible * clh + pad;
	frame = u->editor_focus ? ColBlueBorder : ColRule;
	ctx_round_fill(c, x, box_y, w, box_h, RadiusCard, ColCodePaper);
	ctx_round_fill(c, x + 1, box_y + 1, w - 2, 38, RadiusCard - 1, ColPanel);
	ctx_fill(c, x + 1, box_y + 20, w - 2, 19, ColPanel);
	ctx_fill(c, x + 2, box_y + 39, w - 4, 1, ColRule);
	ctx_round_frame(c, x, box_y, w, box_h, RadiusCard, u->editor_focus ? 2 : 1, frame);
	ctx_text_fitr(c, x + pad + 2, box_y + 12, 140, "main.c", ColCodeInk, GfxFontBold);
	ctx_text_fitr(c, x + pad + 80, box_y + 13, w - 2 * pad - 80,
		u->editor_focus ? "FOCUSED  -  typing edits the buffer  -  Esc releases" :
		"Click to edit  -  drag to select  -  Ctrl+A selects all",
		u->editor_focus ? ColBlueBorder : ColCodeMuted, GfxFontSmall);

	code_y = box_y + 42;
	text_x = inner_x + gutter_w;
	text_w = x + w - pad - text_x;
	if(text_w < 24){
		text_x = inner_x;
		text_w = x + w - pad - text_x;
	}
	/* gutter tint */
	ctx_fill(c, x + 1, code_y, gutter_w + pad - 2, visible * clh, ColCodePaper);
	ctx_fill(c, x + gutter_w + pad, code_y, 1, visible * clh, ColRule);
	if(draw){
		u->pg_editor_rect.x = c->sx + x;
		u->pg_editor_rect.y = ctx_sy(c, box_y);
		u->pg_editor_rect.w = w;
		u->pg_editor_rect.h = box_h;
		u->pg_text_x = c->sx + text_x;
		u->pg_text_y = ctx_sy(c, code_y);
		u->pg_clh = clh;
		u->pg_visible = visible;
	}
	pg_sel_range(pg, &s0, &s1);
	pg_pos_line_col(pg, pg->cursor, &cursor_line, &cursor_col);
	curcol = cursor_col;

	if(pg->top < 0)
		pg->top = 0;
	rows = nlines - pg->top;
	if(rows > visible)
		rows = visible;

	pos = 0;
	for(i = 0; i < pg->top; i++){
		while(pos < pg->len && pg->code[pos] != '\n')
			pos++;
		if(pos < pg->len)
			pos++;
	}
	for(row = 0; row < rows; row++){
		line = pg->top + row;
		start = (int)pos;
		while(pos < pg->len && pg->code[pos] != '\n')
			pos++;
		end = (int)pos;
		if(pos < pg->len)
			pos++;
		ty = code_y + row * clh;
		snprint(num, sizeof num, "%d", line + 1);
		numw = digits * charw;
		ctx_text_fitr(c, inner_x + numw - role_w(GfxFontMono, num) + 2, ty,
			role_w(GfxFontMono, num) + 2, num,
			line == cursor_line ? ColCodeInk : ColCodeMuted, GfxFontMono);

		/* Selection highlight behind the line text. */
		if(s1 > s0 && end >= start){
			int line_end_sel, raw_a, raw_b, ca, cb;

			raw_a = s0 > start ? s0 : start;
			raw_b = s1 < end ? s1 : end;
			line_end_sel = 0;
			if(s1 > end && end < pg->len && pg->code[end] == '\n' &&
				s0 <= end)
				line_end_sel = 1;
			if(raw_b > raw_a || line_end_sel){
				int la, lb;

				la = raw_a - start;
				lb = raw_b - start;
				ca = pg_disp_col(pg->code + start, end - start, la);
				cb = line_end_sel ? pg_disp_col(pg->code + start, end - start, end - start) :
					pg_disp_col(pg->code + start, end - start, lb);
				if(cb <= ca && line_end_sel)
					cb = ca + 1;
				ctx_fill(c, text_x + ca * charw, ty, (cb - ca) * charw, clh,
					ColBlueWash);
			}
		}
		elen = expand_tabs_line(pg->code + start, end - start, ebuf,
			(int)sizeof ebuf);
		if(elen > 0)
			ctx_text_fit_nr(c, text_x, ty, text_w, ebuf, elen,
				ColCodeInk, GfxFontMono);
		if(line == cursor_line && u->editor_focus){
			curx = pg_disp_col(pg->code + start, end - start, curcol);
			if(curx * charw <= text_w + 8)
				ctx_fill(c, text_x + curx * charw, ty - 1, 2, mono_h + 2,
					ColBlueBorder);
		}
	}
	if(nlines > visible){
		snprint(label, sizeof label, "lines %d-%d of %d  -  scroll editor with wheel or keys",
			pg->top + 1, pg->top + rows, nlines);
		ctx_text_fitr(c, inner_x, code_y + visible * clh + 2, inner_w, label,
			ColCodeMuted, GfxFontSmall);
	}
	c->y = box_y + box_h + u->G;

	/* Output panes */
	if(pg->err[0] != '\0')
		render_mono_panel(c, "RUNNER ERROR", pg->err, ColError, ColError, 0);
	if(!pg->ran){
		render_mono_panel(c, "OUTPUT", "Press Run Code (or Enter when the editor is not focused) to compile and run the buffer locally.", ColRule, ColCodeMuted, 1);
	}else{
		if(pg->compiler_out[0] != '\0')
			render_mono_panel(c, "COMPILER DIAGNOSTICS", pg->compiler_out,
				pg->ok ? ColAmber : ColError,
				pg->ok ? ColCodeInk : ColError, 0);
		if(pg->out[0] != '\0')
			render_mono_panel(c, "PROGRAM OUTPUT (stdout + stderr)", pg->out,
				pg->ok ? ColAccent : ColAmber, ColCodeInk, 0);
		else if(pg->ok)
			render_mono_panel(c, "PROGRAM OUTPUT (stdout + stderr)",
				"(program exited successfully and produced no output)", ColAccent,
				ColCodeMuted, 1);
		else if(pg->compiler_out[0] == '\0')
			render_mono_panel(c, "PROGRAM OUTPUT (stdout + stderr)",
				"(no output captured)", ColAmber, ColCodeMuted, 1);
	}
	s = nil;
	(void)s; (void)i;
	if(draw){
		u->primary_action = ActRunCode;
		u->primary_arg = 0;
	}
}

static int
pg_pos_at_screen(App *a, int mx, int my)
{
	Ui *u;
	Playground *pg;
	int row, line, nlines, start, end, raw, wantcol, charw;

	u = &a->ui;
	pg = &a->pg;
	if(u->pg_clh <= 0 || u->pg_editor_rect.h <= 0)
		return pg->cursor;
	charw = role_w(GfxFontMono, "0");
	if(charw < 1)
		charw = 1;
	row = (my - u->pg_text_y) / u->pg_clh;
	if(row < 0)
		row = 0;
	line = pg->top + row;
	nlines = pg_line_count_buf(pg->code, pg->len);
	if(line >= nlines)
		line = nlines - 1;
	if(line < 0)
		line = 0;
	pg_line_bounds(pg->code, pg->len, line, &start, &end);
	if(mx <= u->pg_text_x)
		wantcol = 0;
	else
		wantcol = (mx - u->pg_text_x) / charw;
	raw = pg_col_to_raw(pg->code + start, end - start, wantcol);
	return start + raw;
}

static int
pg_point_in_editor(Ui *u, int x, int y)
{
	if(u->pg_editor_rect.w <= 0 || u->pg_editor_rect.h <= 0)
		return 0;
	return rect_contains(u->pg_editor_rect, x, y);
}

static void
pg_key(App *a, GfxEvent *ev)
{
	Ui *u;
	Playground *pg;
	int s0, s1, cursor, line, col, start, end, mods;
	int handled;
	char ch[2];

	u = &a->ui;
	pg = &a->pg;
	mods = ev->mods;
	handled = 0;

	if((mods & GfxModCtrl) && (ev->key == GKeyEnter || ev->key == 'r' || ev->key == 'R')){
		pg_run_action(a);
		pg_keep_visible(a);
		return;
	}
	if(ev->key == GKeyEscape){
		u->editor_focus = 0;
		u->editor_dragging = 0;
		app_set_status(a, StatusInfo, "Playground editor released - Enter runs code");
		return;
	}
	if((mods & GfxModCtrl) && (ev->key == 'a' || ev->key == 'A')){
		pg->anchor = 0;
		pg->cursor = pg->len;
		pg->has_sel = pg->len > 0;
		pg_keep_visible(a);
		return;
	}
	if((mods & GfxModCtrl) && (ev->key == 'q' || ev->key == 'Q')){
		a->quit = 1;
		return;
	}
	if((mods & GfxModCtrl) && (ev->key == 'c' || ev->key == 'C')){
		u->editor_focus = 0;
		u->editor_dragging = 0;
		app_set_status(a, StatusInfo, "Editor released - selection kept");
		return;
	}

	pg_sel_range(pg, &s0, &s1);
	cursor = pg->cursor;
	if(ev->key == GKeyLeft || ev->key == GKeyRight ||
		ev->key == GKeyUp || ev->key == GKeyDown ||
		ev->key == GKeyHome || ev->key == GKeyEnd ||
		ev->key == GKeyPageUp || ev->key == GKeyPageDown){
		int extend, np, nlines, vis;

		extend = (mods & GfxModShift) != 0;
		vis = u->pg_visible > 0 ? u->pg_visible : 16;
		np = cursor;
		pg_pos_line_col(pg, cursor, &line, &col);
		if(ev->key == GKeyLeft){
			if(!extend && pg->has_sel)
				np = s0;
			else if(cursor > 0)
				np = cursor - 1;
		}else if(ev->key == GKeyRight){
			if(!extend && pg->has_sel)
				np = s1;
			else if(cursor < pg->len)
				np = cursor + 1;
		}else if(ev->key == GKeyUp){
			pg_move_vertical(a, -1, extend);
			return;
		}else if(ev->key == GKeyDown){
			pg_move_vertical(a, 1, extend);
			return;
		}else if(ev->key == GKeyHome){
			pg_line_bounds(pg->code, pg->len, line, &start, &end);
			np = start;
		}else if(ev->key == GKeyEnd){
			pg_line_bounds(pg->code, pg->len, line, &start, &end);
			np = end;
		}else if(ev->key == GKeyPageUp){
			nlines = line - vis;
			if(nlines < 0)
				nlines = 0;
			pg_line_bounds(pg->code, pg->len, nlines, &start, &end);
			np = start;
		}else{
			nlines = line + vis;
			pg_line_bounds(pg->code, pg->len, nlines, &start, &end);
			np = end;
		}
		pg_move_cursor(a, np, extend);
		return;
	}
	if(ev->key == GKeyBackspace){
		if(s1 > s0)
			pg_delete_range(pg, s0, s1);
		else if(cursor > 0){
			pg_delete_range(pg, cursor - 1, cursor);
		}
		pg_keep_visible(a);
		return;
	}
	if(ev->key == GKeyDelete){
		if(s1 > s0)
			pg_delete_range(pg, s0, s1);
		else if(cursor < pg->len)
			pg_delete_range(pg, cursor, cursor + 1);
		pg_keep_visible(a);
		return;
	}
	if(ev->key == GKeyEnter){
		pg_replace_selection(pg, "\n", 1);
		pg_keep_visible(a);
		return;
	}
	if(ev->key == GKeyTab){
		pg_replace_selection(pg, "    ", 4);
		pg_keep_visible(a);
		return;
	}
	if(ev->key >= 32 && ev->key < 127 && !(mods & GfxModCtrl)){
		ch[0] = (char)ev->key;
		ch[1] = '\0';
		pg_replace_selection(pg, ch, 1);
		pg_keep_visible(a);
		handled = 1;
	}
	(void)handled;
	if(!handled)
		u->editor_focus = 0;
}

/* ------------------------------------------------------------------ */
/* Visual Lab: interactive namespace bind tree and 9P message flow     */

typedef struct LabNode LabNode;
struct LabNode {
	const char *label;
	const char *tag;
	const char *detail;
	int depth;
	int parent;
	GfxColor tone;
};

typedef struct LabStep LabStep;
struct LabStep {
	const char *msg;
	int dir;	/* 0 client to server, 1 server to client */
	const char *fields;
	const char *note;
};

static const LabStep lab_steps[] = {
	{ "Tversion", 0, "tag NOTAG  msize 8192  version \"9P2000\"",
	  "The client opens a session by proposing a maximum message size and a protocol version. NOTAG is reserved for version negotiation." },
	{ "Rversion", 1, "tag NOTAG  msize 8192  version \"9P2000\"",
	  "The server accepts the version and may lower the negotiated msize. Both sides must not exceed it for the rest of the session." },
	{ "Tattach", 0, "tag 1  fid 0  afid NOFID  uname glenda  aname \"\"",
	  "The client attaches fid 0 to the root of the served file tree. NOFID means no authentication fid is used in this local example." },
	{ "Rattach", 1, "tag 1  qid {type 0x80, vers 0, path 1}",
	  "The server answers with the root Qid. A Qid names a file uniquely on the server: type, version, and path." },
	{ "Twalk", 0, "tag 2  fid 0  newfid 1  nwname 1  wname[0] \"doc.txt\"",
	  "Walking clones fid 0 into newfid 1 along the path component doc.txt. The original fid remains attached to the root." },
	{ "Rwalk", 1, "tag 2  nwqid 1  wqid[0] {type 0x00, vers 0, path 2}",
	  "One Qid per successfully walked component is returned. A short nwqid is not an error; it identifies the deepest element reached." },
	{ "Topen", 0, "tag 3  fid 1  mode OREAD",
	  "The client opens the walked fid for reading. Open checks permissions and prepares the file for I/O at offset zero." },
	{ "Ropen", 1, "tag 3  qid {type 0x00, vers 0, path 2}  iounit 0",
	  "The server returns the file Qid and an advisory I/O unit. iounit 0 leaves the client free to choose its transfer size." },
	{ "Tread", 0, "tag 4  fid 1  offset 0  count 4096",
	  "A read request names a fid, a byte offset, and a maximum count. Each request is independent and stateless about position." },
	{ "Rread", 1, "tag 4  count 12  data \"hello, 9p!\\n\"",
	  "The reply carries count and data. A count smaller than requested does not mean EOF; zero count is the end-of-file signal." },
	{ "Tclunk", 0, "tag 5  fid 1",
	  "The client releases fid 1. Clunk forgets the fid on the server; unclosed fids would otherwise remain until the connection ends." },
	{ "Rclunk", 1, "tag 5",
	  "The server confirms the fid was released. Tags let replies match requests even when several requests are in flight." }
};

static int
lab_node_count(void)
{
	return (int)(sizeof lab_steps / sizeof lab_steps[0]);
}

static int
lab_build_nodes(VisualLab *lab, LabNode *n)
{
	int k;

	k = 0;
	n[k].label = "/";
	n[k].tag = "root";
	n[k].detail = "The process namespace root. Every pathname starts here, and bind or mount operations attach other file trees below it.";
	n[k].depth = 0;
	n[k].parent = -1;
	n[k].tone = ColBlueBorder;
	k++;
	n[k].label = "/bin";
	n[k].tag = "union base";
	n[k].detail = "Command lookup union: /rc/bin is followed by /$objtype/bin. Executables with the same name resolve to the first entry in the union.";
	n[k].depth = 1;
	n[k].parent = 0;
	n[k].tone = ColAccent;
	k++;
	n[k].label = "/rc/bin";
	n[k].tag = "base entry";
	n[k].detail = "Architecture-independent rc scripts and commands, mounted first in the standard /bin union.";
	n[k].depth = 2;
	n[k].parent = 1;
	n[k].tone = ColMuted;
	k++;
	n[k].label = "/$objtype/bin";
	n[k].tag = "base entry";
	n[k].detail = "Architecture-specific binaries for $objtype (for example amd64). These follow /rc/bin in the /bin union.";
	n[k].depth = 2;
	n[k].parent = 1;
	n[k].tone = ColMuted;
	k++;
	n[k].label = "/dev";
	n[k].tag = "device";
	n[k].detail = "Device files exposed by the kernel: cons, null, time, draw, and other drivers. A bind before or after changes which driver answers a name.";
	n[k].depth = 1;
	n[k].parent = 0;
	n[k].tone = ColAccent;
	k++;
	if(lab->bindmask & 1){
		n[k].label = "/srv";
		n[k].tag = "bind -c #s";
		n[k].detail = "Service registry mounted from device #s at /srv. Posting a file descriptor creates a named service that other processes can mount.";
		n[k].depth = 1;
		n[k].parent = 0;
		n[k].tone = ColBlueBorder;
		k++;
	}
	if(lab->bindmask & 2){
		n[k].label = "/proc";
		n[k].tag = "bind -c #p";
		n[k].detail = "Process file system mounted from device #p at /proc. Each PID directory exposes text files such as status, ctl, and ns.";
		n[k].depth = 1;
		n[k].parent = 0;
		n[k].tone = ColBlueBorder;
		k++;
	}
	n[k].label = "/lib";
	n[k].tag = "union base";
	n[k].detail = "Library files used by rc, compilers, and tools. Additional library trees can be appended to this union with bind -a.";
	n[k].depth = 1;
	n[k].parent = 0;
	n[k].tone = ColAccent;
	k++;
	if(lab->bindmask & 4){
		n[k].label = "/usr/glenda/lib";
		n[k].tag = "bind -a /lib";
		n[k].detail = "Appended after the base /lib union. Files missing from the base tree are found here; existing names in the base still win.";
		n[k].depth = 2;
		n[k].parent = 7;
		n[k].tone = ColBlueBorder;
		k++;
	}
	n[k].label = "/usr";
	n[k].tag = "directory";
	n[k].detail = "User home directories live under /usr, for example /usr/glenda. This is ordinary storage, not a mounted device.";
	n[k].depth = 1;
	n[k].parent = 0;
	n[k].tone = ColMuted;
	k++;
	if(lab->bindmask & 8){
		n[k].label = "/n/wsys -> /dev";
		n[k].tag = "bind -b /dev";
		n[k].detail = "A window system device served under /n/wsys is bound before the base /dev entries, so its names override matching device files.";
		n[k].depth = 2;
		n[k].parent = 4;
		n[k].tone = ColBlueBorder;
		k++;
	}
	if(lab->bindmask & 16){
		n[k].label = "$home/bin";
		n[k].tag = "bind -a /bin";
		n[k].detail = "Personal commands appended after the base /bin union. New names become visible; names already present earlier in the union stay first.";
		n[k].depth = 2;
		n[k].parent = 1;
		n[k].tone = ColBlueBorder;
		k++;
	}
	return k;
}

static const char *lab_bind_ops[5] = {
	"bind -c #s /srv",
	"bind -c #p /proc",
	"bind -a /usr/glenda/lib /lib",
	"bind -b /n/wsys /dev",
	"bind -a $home/bin /bin"
};

static const char *lab_bind_tags[5] = {
	"bind -c #s",
	"bind -c #p",
	"bind -a /lib",
	"bind -b /dev",
	"bind -a /bin"
};

static int
lab_node_from_bind(const char *tag, int bindidx)
{
	if(tag == nil || bindidx < 0 || bindidx >= 5)
		return 0;
	return strcmp(tag, lab_bind_tags[bindidx]) == 0;
}

static void
lab_draw_tabs(Ctx *c, int x, int y, int w)
{
	Ui *u;
	int ph, gap, tx, ty;

	u = c->u;
	ph = pill_h(u);
	gap = imax(6, u->G);
	tx = x;
	ty = y;
	ctx_pill(c, tx, ty, pill_w(u, "Namespace / bind tree"), ph,
		"Namespace / bind tree", c->a->lab.tab == 0, ActLabTab, 0);
	tx += pill_w(u, "Namespace / bind tree") + gap;
	if(tx + pill_w(u, "9P message flow") > x + w){
		tx = x;
		ty += ph + gap / 2;
	}
	ctx_pill(c, tx, ty, pill_w(u, "9P message flow"), ph,
		"9P message flow", c->a->lab.tab == 1, ActLabTab, 1);
	c->y = ty + ph + u->G;
}

static int
lab_view_namespace(Ctx *c)
{
	App *a;
	Ui *u;
	VisualLab *lab;
	LabNode nodes[16];
	int xs[16], ys[16], ws[16], hs[16], pars[16];
	int n, i, x, w, gap, bh, boxh, sh, lh, ystart, tx, p;
	int sel, row_h, ty, opw, onw, px, py;
	int pulse, npulse;
	char ebuf[P9_TITLE_MAX + 96];
	GfxColor bg, border, ink, rowbg, rowborder;
	WrapList wd;

	a = c->a;
	u = c->u;
	lab = &a->lab;
	x = 0;
	w = c->w;
	gap = u->G;
	sh = role_h(GfxFontSmall);
	lh = line_h(u);

	section_heading(c, "Bind operations", "Click to enable or disable; tree updates live");
	row_h = role_h(GfxFontBody) + 16;
	for(i = 0; i < 5; i++){
		ty = c->y;
		p = (lab->bindmask >> i) & 1;
		pulse = 0;
		if(c->draw)
			pulse = pulse_amount(a, 2, i);
		rowbg = p ? ColBlueWash : ColPanel;
		rowborder = p ? ColBlueBorder : ColRule;
		if(pulse > 0){
			rowbg = mix_color(rowbg, ColAccentWash, pulse / 2);
			rowborder = mix_color(rowborder, ColAccent, pulse);
		}
		ctx_round_fill(c, x, ty, w, row_h, RadiusCard, rowbg);
		ctx_round_frame(c, x, ty, w, row_h, RadiusCard, pulse > 150 ? 2 : 1, rowborder);
		ctx_text_fitr(c, x + 12, ty + (row_h - role_h(GfxFontMono)) / 2,
			w - 110, lab_bind_ops[i], p ? ColCodeInk : ColMuted, GfxFontMono);
		onw = pill_w(u, p ? "ON" : "OFF");
		ctx_pill(c, x + w - onw - 10, ty + (row_h - pill_h(u)) / 2,
			onw, pill_h(u), p ? "ON" : "OFF", p, ActLabToggleBind, i);
		ctx_hit(c, x, ty, w, row_h, ActLabToggleBind, i);
		c->y += row_h + imax(4, gap / 2);
	}
	(void)opw; (void)px; (void)py;
	c->y += gap / 2;

	section_heading(c, "Namespace tree", "Bind changes the union seen by this process");
	n = lab_build_nodes(lab, nodes);
	sel = lab->node;
	if(sel < 0 || sel >= n)
		sel = 0;
	boxh = role_h(GfxFontBold) + sh + 16;
	ystart = c->y;
	for(i = 0; i < n; i++){
		xs[i] = nodes[i].depth * 28;
		hs[i] = boxh;
		ys[i] = ystart + i * (boxh + 8);
		ws[i] = w - xs[i];
		if(ws[i] > 520)
			ws[i] = 520;
		if(ws[i] < 120)
			ws[i] = w - xs[i] > 60 ? w - xs[i] : 60;
		pars[i] = nodes[i].parent;
	}
	/* Connectors first, then boxes on top. */
	for(i = 0; i < n; i++){
		if(pars[i] < 0 || pars[i] >= i)
			continue;
		p = pars[i];
		tx = xs[p] + 14;
		ctx_seg(c, tx, ys[p] + hs[p], tx, ys[i] + hs[i] / 2, ColRule);
		ctx_seg(c, tx, ys[i] + hs[i] / 2, xs[i], ys[i] + hs[i] / 2, ColRule);
	}
	for(i = 0; i < n; i++){
		npulse = 0;
		if(c->draw && u->pulse_bind >= 0 && u->pulse_bind < 5 &&
			(lab->bindmask & (1 << u->pulse_bind)) &&
			lab_node_from_bind(nodes[i].tag, u->pulse_bind))
			npulse = pulse_amount(a, 2, u->pulse_bind);
		bg = i == sel ? ColRaised : ColPanel;
		border = i == sel ? ColBlueBorder : ColRule;
		ink = i == sel ? ColInk : ColMuted;
		if(npulse > 0){
			bg = mix_color(bg, ColAccentWash, npulse / 2);
			border = mix_color(border, ColAccent, npulse);
		}
		ctx_round_fill(c, xs[i], ys[i], ws[i], hs[i], RadiusCard, bg);
		ctx_round_frame(c, xs[i], ys[i], ws[i], hs[i], 8,
			(i == sel || npulse > 150) ? 2 : 1, border);
		ctx_stripe(c, xs[i], ys[i], hs[i], RadiusCard, nodes[i].tone);
		ctx_text_fitr(c, xs[i] + 14, ys[i] + 7, ws[i] - 28, nodes[i].label,
			i == sel ? ColInk : ColCodeInk, GfxFontBold);
		ctx_text_fitr(c, xs[i] + 14, ys[i] + 7 + role_h(GfxFontBold) + 2,
			ws[i] - 28, nodes[i].tag, nodes[i].tone, GfxFontSmall);
		ctx_hit(c, xs[i], ys[i], ws[i], hs[i], ActLabSelectNode, i);
	}
	bh = 8;
	(void)bh;
	c->y = ystart + n * (boxh + 8) + gap;

	/* Selected node detail */
	section_heading(c, "Selected node", nil);
	memset(&wd, 0, sizeof wd);
	wrap_text_role(nodes[sel].detail, w - 32, &wd, GfxFontBody);
	{
		int h;

		h = 16 + role_h(GfxFontBold) + 8 + wd.n * lh + 16;
		ctx_round_fill(c, x, c->y, w, h, RadiusCard, ColPanel);
		ctx_round_frame(c, x, c->y, w, h, RadiusCard, 1, ColRule);
		ctx_stripe(c, x, c->y, h, RadiusCard, ColBlueBorder);
		ctx_text_fitr(c, x + 16, c->y + 16, w - 32, nodes[sel].label,
			ColInk, GfxFontBold);
		ty = ctx_draw_lines_role(c, &wd, x + 16, c->y + 16 + role_h(GfxFontBold) + 8,
			ColInk, GfxFontBody, lh);
		(void)ty; (void)ebuf; (void)ink;
		c->y += h + gap;
	}
	wrap_free(&wd);
	return 0;
}

static int
lab_view_flow(Ctx *c)
{
	App *a;
	Ui *u;
	VisualLab *lab;
	WrapList wnote;
	int nsteps, step, x, w, gap, lh, sh, bh, boxw, boxh, by, diag_y;
	int midx, labelw, ty, h, i, pad, inner_w;
	char line[256];
	char fieldsc[P9_SUMMARY_MAX];
	const LabStep *st;
	GfxColor arrowcol, boxborder;
	ButtonSpec btns[3];

	a = c->a;
	u = c->u;
	lab = &a->lab;
	x = 0;
	w = c->w;
	gap = u->G;
	lh = line_h(u);
	sh = role_h(GfxFontSmall);
	bh = button_height(u);
	nsteps = lab_node_count();
	step = lab->step;
	if(step < 0)
		step = 0;
	if(step >= nsteps)
		step = nsteps - 1;
	lab->step = step;
	st = &lab_steps[step];

	snprint(line, sizeof line, "Step %d of %d  -  tag 1 to 5  -  every reply matches its request tag",
		step + 1, nsteps);
	section_heading(c, "9P2000 exchange", line);
	(void)line;

	/* Client/server diagram */
	pad = imax(14, u->P);
	boxw = (w - 2 * pad - 56) / 2;
	if(boxw < 90)
		boxw = 90;
	boxh = 78;
	by = c->y;
	boxborder = ColRule;
	arrowcol = st->dir == 0 ? ColBlueBorder : ColAccent;
	ctx_round_fill(c, x, by, boxw, boxh, RadiusCard, ColPanel);
	ctx_round_frame(c, x, by, boxw, boxh, RadiusCard, 1, boxborder);
	ctx_stripe(c, x, by, boxh, RadiusCard, ColBlueBorder);
	ctx_text_fitr(c, x + 14, by + 12, boxw - 24, "CLIENT", ColBlueBorder, GfxFontSmall);
	ctx_text_fitr(c, x + 14, by + 12 + sh + 6, boxw - 24, "lib9p / kernel", ColInk, GfxFontBold);
	ctx_text_fitr(c, x + 14, by + 12 + sh + 6 + role_h(GfxFontBold) + 5,
		boxw - 24, "fid table, tags", ColMuted, GfxFontSmall);

	{
		int sx;

		sx = x + w - boxw;
		ctx_round_fill(c, sx, by, boxw, boxh, RadiusCard, ColPanel);
		ctx_round_frame(c, sx, by, boxw, boxh, RadiusCard, 1, boxborder);
		ctx_stripe(c, sx, by, boxh, RadiusCard, ColAccent);
		ctx_text_fitr(c, sx + 14, by + 12, boxw - 24, "SERVER", ColAccent, GfxFontSmall);
		ctx_text_fitr(c, sx + 14, by + 12 + sh + 6, boxw - 24, "file server", ColInk, GfxFontBold);
		ctx_text_fitr(c, sx + 14, by + 12 + sh + 6 + role_h(GfxFontBold) + 5,
			boxw - 24, "fid tree, qids", ColMuted, GfxFontSmall);
	}

	/* Arrow between boxes */
	midx = x + boxw + 28;
	diag_y = by + boxh / 2;
	ctx_seg(c, x + boxw, diag_y, x + w - boxw, diag_y, arrowcol);
	if(st->dir == 0){
		ctx_seg(c, x + w - boxw, diag_y, x + w - boxw - 8, diag_y - 5, arrowcol);
		ctx_seg(c, x + w - boxw, diag_y, x + w - boxw - 8, diag_y + 5, arrowcol);
		ctx_text_fitr(c, x + boxw + 4, diag_y - role_h(GfxFontBold) - 4,
			w - 2 * boxw - 8, st->msg, arrowcol, GfxFontBold);
	}else{
		ctx_seg(c, x + boxw, diag_y, x + boxw + 8, diag_y - 5, arrowcol);
		ctx_seg(c, x + boxw, diag_y, x + boxw + 8, diag_y + 5, arrowcol);
		ctx_text_fitr(c, x + boxw + 4, diag_y - role_h(GfxFontBold) - 4,
			w - 2 * boxw - 8, st->msg, arrowcol, GfxFontBold);
	}
	if(c->draw){
		int pkt, k, dir, x0, x1, px;
		long sm;

		pkt = pulse_unit(a, 1, 0);
		if(pkt >= 0){
			sm = ((long)pkt * pkt * (3 * 256 - 2 * pkt)) / (256L * 256L);
			if(st->dir == 0){
				x0 = x + boxw;
				x1 = x + w - boxw;
				dir = 1;
			}else{
				x0 = x + w - boxw;
				x1 = x + boxw;
				dir = -1;
			}
			px = x0 + (int)((x1 - x0) * sm / 256);
			for(k = 3; k >= 1; k--){
				int tx, sz, rr;

				tx = px - dir * k * 9;
				sz = 8 - k * 2;
				rr = sz / 2;
				ctx_round_fill(c, tx - sz / 2, diag_y - sz / 2, sz, sz, rr,
					mix_color(arrowcol, ColPaper, 80 + k * 45));
			}
			ctx_round_fill(c, px - 6, diag_y - 6, 12, 12, 6,
				mix_color(arrowcol, ColPaper, 110));
			ctx_round_fill(c, px - 4, diag_y - 4, RadiusCard, 8, 4, arrowcol);
			ctx_round_fill(c, px - 2, diag_y - 2, 4, 4, 2, ColWhite);
		}
	}
	ctx_text_fitr(c, x, by + boxh + 8, w, st->dir == 0 ?
		"Request flows from client to server." :
		"Reply flows from server back to client.", ColMuted, GfxFontSmall);
	c->y = by + boxh + 8 + sh + gap;
	(void)midx; (void)labelw;

	/* Current message fields */
	section_heading(c, "Message fields", st->msg);
	snprint(fieldsc, sizeof fieldsc, "%s", st->fields);
	{
		int elen;
		char fbuf[P9_SUMMARY_MAX + 64];

		elen = expand_tabs_line(fieldsc, (int)strlen(fieldsc), fbuf, (int)sizeof fbuf);
		pad = imax(14, u->P);
		h = pad * 2 + role_h(GfxFontBold) + 8 + role_h(GfxFontMono);
		ctx_round_fill(c, x, c->y, w, h, RadiusCard, ColCodePaper);
		ctx_round_frame(c, x, c->y, w, h, RadiusCard, 1, ColRule);
		ctx_stripe(c, x, c->y, h, RadiusCard, arrowcol);
		ctx_text_fitr(c, x + pad, c->y + pad, w - 2 * pad, st->msg,
			arrowcol, GfxFontBold);
		ctx_text_fit_nr(c, x + pad, c->y + pad + role_h(GfxFontBold) + 8,
			w - 2 * pad, fbuf, elen, ColCodeInk, GfxFontMono);
		c->y += h + gap;
	}

	section_heading(c, "What this message means", nil);
	inner_w = w - 32;
	if(inner_w < 40)
		inner_w = 40;
	memset(&wnote, 0, sizeof wnote);
	wrap_text_role(st->note, inner_w, &wnote, GfxFontBody);
	h = 16 + wnote.n * lh + 16;
	ctx_round_fill(c, x, c->y, w, h, RadiusCard, ColPanel);
	ctx_round_frame(c, x, c->y, w, h, RadiusCard, 1, ColRule);
	ctx_stripe(c, x, c->y, h, RadiusCard, ColBlueBorder);
	ty = ctx_draw_lines_role(c, &wnote, x + 16, c->y + 16, ColInk,
		GfxFontBody, lh);
	(void)ty;
	c->y += h + gap;
	wrap_free(&wnote);

	/* Step timeline */
	section_heading(c, "Conversation timeline", "Click a message to jump to it");
	{
		int ph, tx, ty2, bw2, rw;

		ph = role_h(GfxFontSmall) + 12;
		tx = x;
		ty2 = c->y;
		for(i = 0; i < nsteps; i++){
			bw2 = pill_w(u, lab_steps[i].msg);
			if(bw2 < 40)
				bw2 = 40;
			if(tx > x && tx + bw2 > x + w){
				tx = x;
				ty2 += ph + 6;
			}
			ctx_pill(c, tx, ty2, bw2, ph, lab_steps[i].msg, i == step,
				ActNone, 0);
			ctx_hit(c, tx, ty2, bw2, ph, ActLabStep, i);
			tx += bw2 + 6;
		}
		c->y = ty2 + ph + gap;
		rw = 0;
		(void)rw;
	}

	btns[0].label = "Previous";
	btns[0].primary = 0;
	btns[0].action = ActLabPrev;
	btns[0].arg = 0;
	btns[1].label = step + 1 >= nsteps ? "Restart flow" : "Next message";
	btns[1].primary = 1;
	btns[1].action = ActLabNext;
	btns[1].arg = 0;
	btns[2].label = "Reset";
	btns[2].primary = 0;
	btns[2].action = ActLabReset;
	btns[2].arg = 0;
	c->y = ctx_button_pair(c, x, c->y, w, btns, 3) + gap;
	(void)bh;
	return 0;
}

static void
view_visual_lab(Ctx *c, int draw)
{
	App *a;
	Ui *u;
	int x, w;

	a = c->a;
	u = c->u;
	x = 0;
	w = c->w;
	(void)draw;
	view_header(c, "INTERACTIVE MODELS", "Visual Lab",
		"Explore the two Plan 9 ideas that shape every program here: a private per-process namespace assembled with bind, and the 9P2000 request/reply protocol.");
	lab_draw_tabs(c, x, c->y, w);
	ctx_rule(c, x, c->y, w, ColRule);
	c->y += 1 + u->G;
	if(a->lab.tab == 1)
		(void)lab_view_flow(c);
	else
		(void)lab_view_namespace(c);
	if(draw){
		u->primary_action = a->lab.tab == 1 ? ActLabNext : ActNone;
		u->primary_arg = 0;
	}
}

/* ------------------------------------------------------------------ */
/* Exercises view                                                      */

static int
ex_matches_filter(App *a, int ei)
{
	int solved;

	solved = progress_is_solved(&a->prog, a->exercises[ei].id);
	if(a->ui.ex_filter == 1)
		return !solved;
	if(a->ui.ex_filter == 2)
		return solved;
	if(a->ui.ex_filter == 3)
		return a->exercises[ei].is_project;
	return 1;
}

static int
exercise_card(Ctx *c, int x, int y, int w, int ei)
{
	App *a;
	Ui *u;
	ExerciseItem *ex;
	WrapList wt, wp;
	char meta[P9_TITLE_MAX + 64];
	int pad, inner_x, inner_w, lh, gap, bh, sh, h, ty, solved;
	int bw1, bw2, btn_y, hov, amt;
	const char *btnlabel;
	GfxColor tone, border, bg;

	a = c->a;
	u = c->u;
	ex = &a->exercises[ei];
	pad = imax(14, u->P);
	inner_x = x + pad;
	inner_w = w - 2 * pad;
	if(inner_w < 40)
		inner_w = 40;
	lh = line_h(u);
	gap = imax(4, u->G / 2);
	sh = role_h(GfxFontSmall);
	bh = button_height(u);
	solved = progress_is_solved(&a->prog, ex->id);
	tone = solved ? ColAccent : (ex->is_project ? ColAmber : ColBlueBorder);

	memset(&wt, 0, sizeof wt);
	memset(&wp, 0, sizeof wp);
	wrap_text_role(ex->title, inner_w, &wt, GfxFontBold);
	wrap_text_role(ex->prompt, inner_w, &wp, GfxFontBody);
	/* Keep cards readable: show at most 8 wrapped prompt lines. */
	if(wp.n > 8)
		wp.n = 8;
	h = pad + role_h(GfxFontSmall) + 8 + wt.n * (role_h(GfxFontBold) + 4) + 8 +
		wp.n * lh + 10 + bh + pad;
	btn_y = y + h - pad - bh;

	hov = ctx_hover(c, x, y, w, h);
	amt = 0;
	if(c->draw)
		amt = anim_amount(c->a, anim_key(5, ei, 0), hov ? 128 : 0);
	bg = solved ? mix_color(ColAccentWash, ColRaised, amt / 2) :
		mix_color(ColPanel, ColRaised, amt);
	border = solved ? ColAccent : mix_color(ColRule, ColBlueBorder, amt);
	ctx_round_fill(c, x, y, w, h, RadiusCard, bg);
	ctx_round_frame(c, x, y, w, h, RadiusCard, 1, border);
	ctx_stripe(c, x, y, h, RadiusCard, tone);
	{
		int cx, cw, cy;
		char idbuf[P9_ID_MAX + 16];
		char typebuf[P9_ID_MAX + 8];

		cy = y + pad;
		snprint(typebuf, sizeof typebuf, "%s", ex->type);
		ctx_chip(c, inner_x, cy, typebuf, ColRaised, ColRule, tone);
		cx = inner_x + chip_width(u, typebuf) + 6;
		snprint(idbuf, sizeof idbuf, "%s", ex->id);
		if(cx + chip_width(u, idbuf) <= x + w - pad)
			ctx_chip(c, cx, cy, idbuf, ColRaised, ColRule, ColMuted);
		if(solved){
			GfxColor sbg, sbd, sin;

			sbg = ColAccentWash;
			sbd = ColAccent;
			sin = ColAccent;
			cw = chip_width(u, "SOLVED");
			if(x + w - pad - cw >= cx + chip_width(u, idbuf) + 16)
				ctx_chip(c, x + w - pad - cw, cy, "SOLVED", sbg, sbd, sin);
		}
	}
	ty = y + pad + role_h(GfxFontSmall) + 8;
	ty = ctx_draw_lines_role(c, &wt, inner_x, ty, ColInk, GfxFontBold,
		role_h(GfxFontBold) + 4);
	ty += 8;
	ty = ctx_draw_lines_role(c, &wp, inner_x, ty, ColMuted, GfxFontBody, lh);
	if(wp.n >= 8){
		ctx_text_fitr(c, inner_x, ty, inner_w, "(continue in the lesson)", ColMuted,
			GfxFontSmall);
	}
	(void)meta; (void)sh;

	bw1 = button_width(u, "Open lesson", 0);
	if(bw1 > inner_w)
		bw1 = inner_w;
	btnlabel = solved ? "Solved - mark open" : "Mark solved";
	bw2 = button_width(u, btnlabel, solved ? 0 : 1);
	if(bw2 > inner_w)
		bw2 = inner_w;
	if(bw1 + gap + bw2 <= inner_w){
		ctx_button(c, inner_x, btn_y, bw1, "Open lesson", 0, ActOpenLesson,
			ex->lesson_idx);
		ctx_button(c, inner_x + bw1 + gap, btn_y, bw2, btnlabel,
			solved ? 0 : 1, ActToggleExercise, ei);
	}else{
		ctx_button(c, inner_x, btn_y, bw1, "Open lesson", 0, ActOpenLesson,
			ex->lesson_idx);
		/* On very narrow cards the toggle sits beside the link when possible. */
		ctx_button(c, inner_x + bw1 + gap, btn_y, bw2, btnlabel,
			solved ? 0 : 1, ActToggleExercise, ei);
	}
	wrap_free(&wt);
	wrap_free(&wp);
	return h;
}

static void
view_exercises(Ctx *c, int draw)
{
	static const char *flabels[4] = { "All", "Open", "Solved", "Projects" };
	App *a;
	Ui *u;
	int x, w, gap, i, n, ei, h, tx, ty, ph, solved, total, open;
	int idx[P9_MAX_EXERCISES];
	char line[192];

	a = c->a;
	u = c->u;
	x = 0;
	w = c->w;
	gap = u->G;
	(void)draw;
	solved = 0;
	total = a->nexercises;
	for(i = 0; i < total; i++)
		if(progress_is_solved(&a->prog, a->exercises[i].id))
			solved++;
	open = total - solved;
	snprint(line, sizeof line, "%d exercise%s  -  %d solved  -  %d open  -  check, edit, predict, trace, build, and project tasks from all installed lessons.",
		total, total == 1 ? "" : "s", solved, open);
	view_header(c, "PRACTICE", "Exercises", line);

	ph = pill_h(u);
	tx = x;
	ty = c->y;
	for(i = 0; i < 4; i++){
		int bw;

		bw = pill_w(u, flabels[i]);
		if(tx > x && tx + bw > x + w){
			tx = x;
			ty += ph + 6;
		}
		ctx_pill(c, tx, ty, bw, ph, flabels[i], a->ui.ex_filter == i,
			ActExerciseFilter, i);
		tx += bw + imax(6, gap / 2);
	}
	c->y = ty + ph + gap;
	ctx_rule(c, x, c->y, w, ColRule);
	c->y += 1 + gap;

	snprint(line, sizeof line, "Showing %s", flabels[a->ui.ex_filter < 0 || a->ui.ex_filter > 3 ? 0 : a->ui.ex_filter]);
	ctx_text_fitr(c, x, c->y, w, line, ColMuted, GfxFontSmall);
	c->y += role_h(GfxFontSmall) + gap;

	if(a->nexercises == 0){
		render_text_panel(c, "NO EXERCISES LOADED", nil,
			"No @exercise blocks were found in the installed lessons. Check the catalog and lesson files, or use Reload lesson from a lesson error page.",
			ColAmberWash, ColAmber, ColAmber, ColAmber);
	}else{
		n = 0;
		for(ei = 0; ei < a->nexercises; ei++)
			if(ex_matches_filter(a, ei) && n < P9_MAX_EXERCISES)
				idx[n++] = ei;
		if(n == 0){
			render_text_panel(c, "NOTHING MATCHES THIS FILTER", nil,
				"No exercises match the selected filter. Choose All, or solve/open an exercise to move it between the Open and Solved lists.",
				ColPanel, ColRule, ColBlueBorder, ColBlueBorder);
		}else{
			for(i = 0; i < n; i++){
				h = exercise_card(c, x, c->y, w, idx[i]);
				c->y += h + gap;
			}
		}
	}
	if(draw){
		u->primary_action = ActNone;
		u->primary_arg = 0;
	}
}

/* ------------------------------------------------------------------ */
/* Progress view                                                       */

static void
view_progress(Ctx *c, int draw)
{
	App *a;
	Ui *u;
	char line[160];
	char ptext[PORT_PATH_MAX + 128];
	long today;
	int x, w, gap, i, h, active, streak;
	ButtonSpec btns[2];
	WrapList wl;
	int lh, ty;

	a = c->a;
	u = c->u;
	x = 0;
	w = c->w;
	gap = u->G;
	(void)draw;
	today = p9today();
	streak = progress_streak(&a->prog, today);
	active = progress_active_days(&a->prog);

	view_header(c, "LOCAL RECORD", "Progress",
		"Everything here is computed from your local progress file. Unknown lesson and exercise IDs are preserved, and edits are saved only after deliberate actions.");

	h = metrics_row(c, x, c->y, w);
	c->y += h + gap + 4;

	snprint(line, sizeof line, "Study streak: %d day%s  -  %d active day%s recorded  -  today %ld",
		streak, streak == 1 ? "" : "s", active, active == 1 ? "" : "s", today);
	ctx_text_fitr(c, x, c->y, w, line, ColInk, GfxFontBold);
	c->y += role_h(GfxFontBold) + gap / 2;
	snprint(ptext, sizeof ptext, "Progress file: %s%s", a->state_path,
		a->progress_unsaved ? "  (unsaved changes - save failed)" : "  (saved after each change)");
	ctx_text_fitr(c, x, c->y, w, ptext,
		a->progress_unsaved ? ColError : ColMuted, GfxFontSmall);
	c->y += role_h(GfxFontSmall) + gap;

	section_heading(c, "Course progress", "All installed stages");
	if(a->cat.ncourse == 0){
		render_text_panel(c, "NO INSTALLED COURSES", nil,
			"No courses are installed in the local catalog.", ColPanel, ColRule,
			ColAmber, ColAmber);
	}else{
		for(i = 0; i < a->cat.ncourse; i++){
			h = stage_row(c, x, c->y, w, i);
			c->y += h + imax(6, gap - 2);
		}
	}
	c->y += gap / 2;

	section_heading(c, "Recent activity", "Newest first, derived from this state file");
	h = activity_panel(c, x, c->y, w);
	c->y += h + gap;

	section_heading(c, "Active days", "UTC days with lessons, exercises, or playground runs");
	if(a->prog.ndays == 0){
		memset(&wl, 0, sizeof wl);
		wrap_text_role("No active days recorded yet. Open a lesson or run code in the Playground to record today.", w - 32, &wl, GfxFontBody);
		lh = line_h(u);
		h = 16 + wl.n * lh + 16;
		ctx_round_fill(c, x, c->y, w, h, RadiusCard, ColPanel);
		ctx_round_frame(c, x, c->y, w, h, RadiusCard, 1, ColRule);
		ctx_stripe(c, x, c->y, h, RadiusCard, ColRule);
		ty = ctx_draw_lines_role(c, &wl, x + 16, c->y + 16, ColMuted, GfxFontBody, lh);
		(void)ty;
		c->y += h + gap;
		wrap_free(&wl);
	}else{
		char date[64];
		int nshow;

		nshow = a->prog.ndays > 8 ? 8 : a->prog.ndays;
		h = 16 + nshow * (role_h(GfxFontSmall) + 8) + 16;
		ctx_round_fill(c, x, c->y, w, h, RadiusCard, ColPanel);
		ctx_round_frame(c, x, c->y, w, h, RadiusCard, 1, ColRule);
		ctx_stripe(c, x, c->y, h, RadiusCard, ColAccent);
		ty = c->y + 16;
		for(i = a->prog.ndays - 1; i >= a->prog.ndays - nshow; i--){
			int k;

			format_day(a->prog.days[i], date, (int)sizeof date);
			snprint(line, sizeof line, "%s%s", date,
				a->prog.days[i] == today ? "  -  today" : "");
			ctx_fill(c, x + 18, ty + 4, 6, 6, a->prog.days[i] == today ? ColBlue : ColAccent);
			ctx_text_fitr(c, x + 34, ty, w - 50, line, ColInk, GfxFontSmall);
			ty += role_h(GfxFontSmall) + 8;
			k = 0;
			(void)k;
		}
		c->y += h + gap;
	}

	btns[0].label = "Browse courses";
	btns[0].primary = 0;
	btns[0].action = ActNavCourses;
	btns[0].arg = 0;
	btns[1].label = "Open Exercises";
	btns[1].primary = 1;
	btns[1].action = ActNavExercises;
	btns[1].arg = 0;
	c->y = ctx_button_pair(c, x, c->y, w, btns, 2) + gap;
	(void)lh; (void)ty;
}

/* ------------------------------------------------------------------ */
/* Settings view                                                       */

static int
pref_row(Ctx *c, int x, int y, int w, const char *title, const char *desc,
	const char *btn, int on, int action, int arg)
{
	Ui *u;
	WrapList wd;
	int pad, inner_x, inner_w, lh, sh, bh, h, btnw, ty;

	u = c->u;
	pad = imax(14, u->P);
	inner_x = x + pad;
	inner_w = w - 2 * pad;
	if(inner_w < 40)
		inner_w = 40;
	lh = line_h(u);
	sh = role_h(GfxFontSmall);
	bh = button_height(u);
	btnw = button_width(u, btn, on ? 1 : 0);
	if(btnw > inner_w)
		btnw = inner_w;
	memset(&wd, 0, sizeof wd);
	wrap_text_role(desc, inner_w - (inner_w > btnw + 30 ? btnw + 16 : 0), &wd,
		GfxFontBody);
	h = pad + role_h(GfxFontBold) + 6 + wd.n * lh + pad;
	if(h < pad + bh + pad)
		h = pad + bh + pad;
	ctx_round_fill(c, x, y, w, h, RadiusCard, ColPanel);
	ctx_round_frame(c, x, y, w, h, RadiusCard, 1, ColRule);
	ctx_stripe(c, x, y, h, RadiusCard, on ? ColAccent : ColRule);
	ctx_text_fitr(c, inner_x, y + pad, inner_w, title, ColInk, GfxFontBold);
	ty = y + pad + role_h(GfxFontBold) + 6;
	(void)ctx_draw_lines_role(c, &wd, inner_x, ty, ColMuted, GfxFontBody, lh);
	ctx_button(c, x + w - pad - btnw, y + (h - bh) / 2, btnw, btn,
		on ? 1 : 0, action, arg);
	wrap_free(&wd);
	(void)sh;
	return h;
}

static void
view_settings(Ctx *c, int draw)
{
	App *a;
	Ui *u;
	char paths[PORT_PATH_MAX * 2 + 256];
	char line[P9_TITLE_MAX + 128];
	int x, w, gap, h, ty, lh;
	WrapList wl;
	const char *tc;

	a = c->a;
	u = c->u;
	x = 0;
	w = c->w;
	gap = u->G;
	(void)draw;
	tc = playground_toolchain_name();
	view_header(c, "PREFERENCES", "Settings",
		"Local appearance and progress controls. Preferences apply immediately; progress lives only in the state file shown below.");

	section_heading(c, "Display and guidance", nil);
	snprint(line, sizeof line, "%s density",
		u->dense ? "Dense" : "Comfortable");
	h = pref_row(c, x, c->y, w, "Compact line spacing",
		u->dense ? "Dense spacing is on: more lines fit on screen and scrolling gaps are tighter." :
		"Comfortable spacing is on: matching the default reading rhythm of lesson pages.",
		u->dense ? "Dense is ON" : "Comfortable", u->dense, ActSetDensity, -1);
	c->y += h + gap / 2;
	h = pref_row(c, x, c->y, w, "Show keyboard hints in the status bar",
		a->set_hints ? "Shortcut hints are shown at the right side of the status bar when there is room." :
		"Shortcut hints are hidden; the status message keeps the full width.",
		a->set_hints ? "Hints ON" : "Hints OFF", a->set_hints, ActSetHints, -1);
	c->y += h + gap;

	section_heading(c, "Toolchain and paths", "Read-only");
	snprint(paths, sizeof paths, "Content root: %s\nState file: %s\nNative toolchain: %s\nVersion: P9 Academy %s",
		a->root, a->state_path, tc, P9_VERSION);
	render_text_panel(c, "LOCAL ENVIRONMENT", nil, paths,
		ColPanel, ColRule, ColBlueBorder, ColBlueBorder);

	section_heading(c, "Reset progress", "Requires confirmation");
	if(!a->reset_armed){
		h = pref_row(c, x, c->y, w, "Reset all local progress",
			"Clears completed lessons, solved exercises, active days, and the last viewed lesson. Installed lessons and settings are untouched. The state file is rewritten immediately.",
			"Reset progress...", 0, ActResetProgress, 1);
		c->y += h + gap;
	}else{
		memset(&wl, 0, sizeof wl);
		wrap_text_role("This will erase every completed lesson, solved exercise, and active day from the state file. This action cannot be undone. Choose Confirm reset to continue or Cancel to keep your progress.",
			w - 32, &wl, GfxFontBody);
		lh = line_h(u);
		{
			int inner_w;
			ButtonSpec btns[2];
			int bh, hh, pad, ty2;

			pad = imax(14, u->P);
			inner_w = w - 2 * pad;
			bh = button_height(u);
			hh = pad + role_h(GfxFontBold) + 8 + wl.n * lh + gap + bh + pad;
			ctx_round_fill(c, x, c->y, w, hh, RadiusCard, ColErrorWash);
			ctx_round_frame(c, x, c->y, w, hh, RadiusCard, 1, ColError);
			ctx_stripe(c, x, c->y, hh, RadiusCard, ColError);
			ctx_text_fitr(c, x + pad, c->y + pad, inner_w, "CONFIRM PROGRESS RESET",
				ColError, GfxFontBold);
			ty = ctx_draw_lines_role(c, &wl, x + pad, c->y + pad + role_h(GfxFontBold) + 8,
				ColInk, GfxFontBody, lh);
			btns[0].label = "Cancel";
			btns[0].primary = 0;
			btns[0].action = ActResetProgress;
			btns[0].arg = 0;
			btns[1].label = "Confirm reset";
			btns[1].primary = 2;
			btns[1].action = ActResetProgress;
			btns[1].arg = 2;
			ty2 = ctx_button_pair(c, x + pad, ty + gap, inner_w, btns, 2);
			(void)ty2;
			c->y += hh + gap;
		}
		wrap_free(&wl);
	}

	snprint(line, sizeof line, "State persistence: after each deliberate action the progress file is written with progress_save. If a write fails, the status bar reports the error and unsaved changes remain marked.");
	ctx_para(c, line, x, w, ColMuted, gap);
}

/* ------------------------------------------------------------------ */
/* Wide lesson outline column                                          */

static void
ui_add_hit_rect(Ui *u, GfxRect r, int action, int arg)
{
	if(action == ActNone || u->nhits >= P9_MAX_HITS || r.w <= 0 || r.h <= 0)
		return;
	u->hits[u->nhits].r = r;
	u->hits[u->nhits].action = action;
	u->hits[u->nhits].arg = arg;
	u->nhits++;
}

static const char *
block_outline_label(Block *b, char *buf, int buflen)
{
	switch(b->type){
	case BlockSection:
		return (b->title != nil && b->title[0] != '\0') ? b->title : "Section";
	case BlockNote:
		return "Note";
	case BlockWarning:
		return "Warning";
	case BlockCode:
		if(b->title != nil && b->title[0] != '\0'){
			snprint(buf, buflen, "Example: %s", b->title);
			return buf;
		}
		return "Example";
	case BlockExercise:
		if(b->title != nil && b->title[0] != '\0'){
			snprint(buf, buflen, "Exercise: %s", b->title);
			return buf;
		}
		return "Exercise";
	case BlockObjectives:
		return "Objectives";
	case BlockOutcomes:
		return "Expected outcomes";
	case BlockReferences:
		return "References";
	}
	return "Block";
}

static void
draw_sidebar(App *a)
{
	Ui *u;
	Lesson *l;
	Course *co;
	GfxRect r, hr;
	WrapList wt;
	char idup[P9_ID_MAX * 2];
	char buf[P9_TITLE_MAX + 64];
	char line[256];
	int x, w, y, lh, gap, inner_w, i, ty, hint_h, blocks_end;
	int done, total, cd, pct;
	const char *label;
	GfxColor c;

	u = &a->ui;
	if(u->outline_w <= 0 || a->route.type != RouteLesson)
		return;
	r = u->outline_rect;
	if(r.w <= 0 || r.h <= 0)
		return;
	lh = line_h(u);
	gap = imax(2, u->G / 2);
	x = r.x + u->P + 2;
	w = r.w - 2 * (u->P + 2);
	if(w < 20){
		x = r.x + 2;
		w = r.w - 4;
	}

	gfx_set_clip(r.x, r.y, r.w, r.h);
	gfx_fill(r.x, r.y, r.w, r.h, ColNav);
	gfx_fill(r.x, r.y, 1, r.h, ColRule);

	y = r.y + u->P;
	if(y + u->U < r.y + r.h){
		draw_fit_role(x, y, w, "LESSON OUTLINE", ColAccent, GfxFontSmall);
		y += u->U + gap;
	}
	gfx_fill(x, y, w, 1, ColRule);
	y += 1 + gap;

	if(!a->lesson_loaded){
		WrapList ew;

		memset(&ew, 0, sizeof ew);
		wrap_text("Lesson content could not be loaded. Use Reload lesson in the main view.", w, &ew);
		for(i = 0; i < ew.n && y + lh <= r.y + r.h - u->P; i++){
			gfx_textn(x, y, ew.v[i].s, ew.v[i].n, ColError);
			y += lh;
		}
		wrap_free(&ew);
		gfx_reset_clip();
		return;
	}
	l = &a->cur;
	done = progress_is_done(&a->prog, l->id);
	upcopy(idup, (int)sizeof idup, l->id);
	inner_w = w;
	memset(&wt, 0, sizeof wt);
	wrap_text(l->title, inner_w, &wt);
	ty = y;
	if(ty + u->U <= r.y + r.h - u->P){
		draw_fit(x, ty, w, idup, ColMuted);
		ty += u->U + gap / 2;
	}
	for(i = 0; i < wt.n; i++){
		if(ty + lh > r.y + r.h - u->P)
			break;
		gfx_textn(x, ty, wt.v[i].s, wt.v[i].n, ColInk);
		ty += lh;
	}
	wrap_free(&wt);
	ty += gap / 2;
	if(ty + u->U <= r.y + r.h - u->P){
		snprint(line, sizeof line, "%s  -  %s", done ? "Done" : "Open",
			a->progress_unsaved ? "Unsaved" : "Progress saved");
		draw_fit(x, ty, w, line, done ? ColAccent : ColMuted);
		ty += u->U + gap;
	}
	gfx_fill(x, ty, w, 1, ColRule);
	ty += 1 + gap;

	/* Reserve space at the bottom for course progress and key hints. */
	hint_h = u->U + gap + 1 + gap + 3 * lh + u->P;
	blocks_end = r.y + r.h - hint_h;
	if(ty + u->U <= blocks_end){
		draw_fit_role(x, ty, w, "ON THIS PAGE", ColMuted, GfxFontSmall);
		ty += u->U + gap / 2;
	}
	for(i = 0; i < u->nblock_y && i < l->nblocks; i++){
		if(ty + lh > blocks_end)
			break;
		label = block_outline_label(&l->blocks[i], buf, (int)sizeof buf);
		if(l->blocks[i].type == BlockSection){
			c = ColAccent;
			gfx_fill(x, ty + 3, 2, imax(2, u->U - 6), c);
			draw_fit(x + u->G, ty, w - u->G, label, ColInk);
		}else{
			gfx_fill(x, ty + 3, 2, imax(2, u->U - 6), ColRule);
			draw_fit(x + u->G, ty, w - u->G, label, ColMuted);
		}
		hr.x = r.x;
		hr.y = ty - 1;
		hr.w = r.w - 1;
		hr.h = lh;
		ui_add_hit_rect(u, hr, ActJumpBlock, i);
		ty += lh;
	}
	if(u->nblock_y > 0 && ty + lh <= blocks_end){
		draw_fit(x + u->G, ty, w - u->G, "...", ColMuted);
		ty += lh;
	}

	/* Bottom contextual block: course progress + hints. */
	ty = r.y + r.h - u->P - 3 * lh;
	if(ty < r.y + r.h - hint_h)
		ty = r.y + r.h - hint_h;
	if(ty > r.y + u->P){
		gfx_fill(x, ty - gap, w, 1, ColRule);
		co = nil;
		if(a->route.course_id[0] != '\0'){
			i = catalog_course_index(&a->cat, a->route.course_id);
			if(i >= 0)
				co = &a->cat.courses[i];
		}
		if(co != nil){
			total = co->nlesson;
			cd = progress_course_done(&a->cat, &a->prog, i);
			pct = total > 0 ? cd * 100 / total : 0;
			snprint(line, sizeof line, "%s: %d/%d complete (%d%%)",
				co->id, cd, total, pct);
		}else{
			snprint(line, sizeof line, "%s", "Course progress unavailable");
		}
		draw_fit(x, ty, w, line, ColAccent);
		ty += lh;
		draw_fit(x, ty, w, "M  toggle complete", ColMuted);
		ty += lh;
		draw_fit(x, ty, w, "Backspace  back    Del  quit", ColMuted);
	}
	gfx_reset_clip();
}

/* ------------------------------------------------------------------ */
/* Shell chrome: persistent sidebar, compact top nav, status strip     */

static int
active_course_index(App *a)
{
	int ci, li;

	if(a->route.type == RouteLesson){
		li = catalog_lesson_index(&a->cat, a->route.lesson_id);
		if(li >= 0 && a->cat.lessons[li].course_idx >= 0)
			return a->cat.lessons[li].course_idx;
	}
	if(a->route.type == RouteCourses){
		ci = catalog_course_index(&a->cat, a->route.course_id);
		if(ci >= 0)
			return ci;
	}
	if(a->prog.last[0] != '\0'){
		li = catalog_lesson_index(&a->cat, a->prog.last);
		if(li >= 0 && a->cat.lessons[li].course_idx >= 0)
			return a->cat.lessons[li].course_idx;
	}
	if(a->ui.selected_course >= 0 && a->ui.selected_course < a->cat.ncourse)
		return a->ui.selected_course;
	return a->cat.ncourse > 0 ? 0 : -1;
}

static void
nav_icon(int idx, int x, int y, GfxColor col)
{
	switch(idx){
	case 0:		/* dashboard: four tiles */
		gfx_fill(x, y, 7, 7, col);
		gfx_fill(x + 11, y, 7, 7, col);
		gfx_fill(x, y + 11, 7, 7, col);
		gfx_fill(x + 11, y + 11, 7, 7, col);
		break;
	case 1:		/* courses: stacked list */
		gfx_fill(x + 3, y + 2, 2, 2, col);
		gfx_fill(x + 3, y + 8, 2, 2, col);
		gfx_fill(x + 3, y + 14, 2, 2, col);
		gfx_fill(x + 8, y + 2, 10, 2, col);
		gfx_fill(x + 8, y + 8, 10, 2, col);
		gfx_fill(x + 8, y + 14, 10, 2, col);
		break;
	case 2:		/* playground: prompt */
		gfx_line(x + 2, y + 2, x + 9, y + 9, col);
		gfx_line(x + 9, y + 9, x + 2, y + 16, col);
		gfx_fill(x + 10, y + 15, 8, 2, col);
		break;
	case 3:		/* visual lab: connected nodes */
		gfx_frame(x, y + 1, 6, 6, col, 1);
		gfx_fill(x + 1, y + 2, 4, 4, col);
		gfx_frame(x + 12, y + 11, 6, 6, col, 1);
		gfx_fill(x + 13, y + 12, 4, 4, col);
		gfx_line(x + 6, y + 4, x + 12, y + 14, col);
		break;
	case 4:		/* exercises: checked box */
		gfx_frame(x + 2, y + 2, 14, 14, col, 1);
		gfx_line(x + 5, y + 9, x + 8, y + 12, col);
		gfx_line(x + 8, y + 12, x + 13, y + 6, col);
		break;
	case 5:		/* progress: bars */
		gfx_fill(x + 1, y + 12, 4, 6, col);
		gfx_fill(x + 7, y + 6, 4, 12, col);
		gfx_fill(x + 13, y + 1, 4, 17, col);
		break;
	case 6:		/* settings: sliders */
		gfx_fill(x + 1, y + 3, 16, 2, col);
		gfx_fill(x + 4, y + 1, 4, 6, col);
		gfx_fill(x + 1, y + 9, 16, 2, col);
		gfx_fill(x + 11, y + 7, 4, 6, col);
		gfx_fill(x + 1, y + 15, 16, 2, col);
		gfx_fill(x + 7, y + 13, 4, 6, col);
		break;
	}
}

static int
nav_route_active(App *a, int action)
{
	switch(action){
	case ActNavDashboard:
		return a->route.type == RouteDashboard;
	case ActNavCourses:
		return a->route.type == RouteCourses || a->route.type == RouteLesson;
	case ActNavPlayground:
		return a->route.type == RoutePlayground;
	case ActNavLab:
		return a->route.type == RouteVisualLab;
	case ActNavExercises:
		return a->route.type == RouteExercises;
	case ActNavProgress:
		return a->route.type == RouteProgress;
	case ActNavSettings:
		return a->route.type == RouteSettings;
	}
	return 0;
}

static void
draw_sidebar_nav(App *a)
{
	static const char *labels[7] = {
		"Dashboard", "Courses", "Code Playground", "Visual Lab",
		"Exercises", "Progress", "Settings"
	};
	static const int actions[7] = {
		ActNavDashboard, ActNavCourses, ActNavPlayground, ActNavLab,
		ActNavExercises, ActNavProgress, ActNavSettings
	};
	Ui *u;
	GfxRect r, ir;
	char line[P9_TITLE_MAX + 64];
	int i, x, y, item_h, gap, bh, sh, qbh, py, panel_h, ci, done, total, pct;
	int bw, fillw, tx, ty, tw, box, hov, active, amt, ease;
	GfxColor col, bg, bd, ink;
	Course *co;

	u = &a->ui;
	r = u->sidebar_rect;
	if(r.w <= 0 || r.h <= 0)
		return;
	gfx_set_clip(r.x, r.y, r.w, r.h);
	gfx_fill(r.x, r.y, r.w, r.h, ColNav);
	gfx_fill(r.x + r.w - 1, r.y, 1, r.h, ColRule);

	/* Brand badge. */
	box = 38;
	x = r.x + 16;
	y = r.y + 18;
	gfx_fill_round_rect(x, y, box, box, RadiusCard, ColAccentWash);
	gfx_stroke_round_rect(x, y, box, box, RadiusCard, 1, ColAccent);
	tw = role_w(GfxFontBold, "P9");
	tw = tw < 1 ? 1 : tw;
	gfx_text_role(x + (box - tw) / 2, y + (box - role_h(GfxFontBold)) / 2,
		"P9", ColAccent, GfxFontBold);
	gfx_text_role(x + box + 10, y + 2, "P9 Academy", ColInk, GfxFontBold);
	gfx_text_role(x + box + 10, y + 2 + role_h(GfxFontBold) + 3,
		"NATIVE PLAN 9 C", ColMuted, GfxFontSmall);
	y += box + 18;
	gfx_fill(r.x + 14, y, r.w - 28, 1, ColRule);
	y += 14;

	item_h = role_h(GfxFontBold) + 18;
	gap = 5;
	bh = role_h(GfxFontBold);
	sh = role_h(GfxFontSmall);
	qbh = bh + 14;

	/* Reserve fixed bottom area for course progress and Quit. */
	panel_h = 12 + sh + 6 + bh + 8 + 8 + 7 + sh + 12;
	py = r.y + r.h - 12 - qbh - 12 - panel_h;

	ir.x = r.x + 10;
	ir.w = r.w - 20;
	ir.h = item_h;
	for(i = 0; i < 7; i++){
		ir.y = y;
		if(y + item_h > py - 12)
			break;
		active = nav_route_active(a, actions[i]);
		hov = u->mouse_known && rect_contains(ir, u->mouse_x, u->mouse_y);
		amt = anim_amount(a, anim_key(2, actions[i], 0),
			active ? 256 : (hov ? 110 : 0));
		bg = mix_color(ColNav, ColRaised, amt);
		bd = mix_color(ColNav, ColRule, amt);
		ink = mix_color(ColMuted, active ? ColAccent : ColInk, amt);
		if(amt > 0){
			gfx_fill_round_rect(ir.x, ir.y, ir.w, ir.h, RadiusButton, bg);
			gfx_stroke_round_rect(ir.x, ir.y, ir.w, ir.h, RadiusButton, 1, bd);
		}
		if(active && amt > 60)
			gfx_fill_round_rect(ir.x + 1, ir.y + 7, 3, ir.h - 14, 1,
				mix_color(ColNav, ColAccent, amt));
		col = mix_color(ColMuted, active ? ColAccent : ColInk, amt);
		nav_icon(i, ir.x + 14, ir.y + (ir.h - 18) / 2, col);
		tx = ir.x + 42;
		ty = ir.y + (ir.h - bh) / 2;
		draw_fit_role(tx, ty, ir.w - 50, labels[i], ink,
			amt >= 128 ? GfxFontBold : GfxFontBody);
		ui_add_hit_rect(u, ir, actions[i], 0);
		y += item_h + gap;
	}

	/* Pinned course progress panel. */
	if(py > r.y + 60){
		GfxRect pr;

		pr.x = r.x + 12;
		pr.y = py;
		pr.w = r.w - 24;
		pr.h = panel_h;
		gfx_fill_round_rect(pr.x, pr.y, pr.w, pr.h, RadiusCard, ColPanel);
		gfx_stroke_round_rect(pr.x, pr.y, pr.w, pr.h, RadiusCard, 1, ColRule);
		gfx_fill_round_rect(pr.x + 1, pr.y + 14, 3, pr.h - 28, 1, ColAccent);
		tx = pr.x + 12;
		ty = pr.y + 12;
		gfx_text_role(tx, ty, "COURSE PROGRESS", ColAccent, GfxFontSmall);
		ty += sh + 6;
		ci = active_course_index(a);
		if(ci >= 0 && ci < a->cat.ncourse){
			co = &a->cat.courses[ci];
			done = progress_course_done(&a->cat, &a->prog, ci);
			total = co->nlesson;
			pct = total > 0 ? done * 100 / total : 0;
			draw_fit_role(tx, ty, pr.w - 24, co->title, ColInk, GfxFontBold);
			ty += bh + 8;
			bw = pr.w - 24;
			if(bw < 4)
				bw = 4;
			gfx_fill_round_rect(tx, ty, bw, 8, RadiusPill, ColRule);
			if(total > 0 && done > 0){
				ease = progress_eased(a);
				fillw = (int)((long)bw * done * ease / ((long)total * 256));
				if(fillw > 0 && fillw < 1)
					fillw = 1;
				if(fillw > bw)
					fillw = bw;
				if(fillw > 0)
					gfx_fill_round_rect(tx, ty, fillw, 8, RadiusPill, ColAccent);
			}
			ty += 8 + 7;
			snprint(line, sizeof line, "%d/%d lesson%s complete  -  %d%%",
				done, total, total == 1 ? "" : "s", pct);
			draw_fit_role(tx, ty, pr.w - 24, line, ColMuted, GfxFontSmall);
			ui_add_hit_rect(u, pr, ActOpenCourse, ci);
		}else{
			draw_fit_role(tx, ty, pr.w - 24, "No courses installed", ColMuted, GfxFontBody);
			ty += bh + 8;
			gfx_fill_round_rect(tx, ty, pr.w - 24, 8, RadiusPill, ColRule);
			ty += 8 + 7;
			draw_fit_role(tx, ty, pr.w - 24, "0 lessons", ColMuted, GfxFontSmall);
		}
	}

	/* Quit button under the progress panel. */
	ir.x = r.x + 12;
	ir.y = r.y + r.h - 12 - qbh;
	ir.w = r.w - 24;
	ir.h = qbh;
	hov = u->mouse_known && rect_contains(ir, u->mouse_x, u->mouse_y);
	amt = anim_amount(a, anim_key(2, ActQuit, 0), hov ? 128 : 0);
	gfx_fill_round_rect(ir.x, ir.y, ir.w, ir.h, RadiusButton, mix_color(ColPanel, ColRaised, amt));
	gfx_stroke_round_rect(ir.x, ir.y, ir.w, ir.h, RadiusButton, 1,
		mix_color(ColRule, ColBlueBorder, amt));
	tw = role_w(GfxFontBold, "Quit  (q)");
	tx = ir.x + (ir.w - tw) / 2;
	if(tx < ir.x + 6)
		tx = ir.x + 6;
	ty = ir.y + (ir.h - bh) / 2;
	draw_fit_role(tx, ty, ir.w - 12, "Quit  (q)", mix_color(ColMuted, ColInk, amt),
		GfxFontBold);
	ui_add_hit_rect(u, ir, ActQuit, 0);
	gfx_reset_clip();
}

/*
 * Compact top navigation for windows too small for the persistent sidebar.
 * It mirrors the same destinations and wraps into rows.
 */
typedef struct NavItem NavItem;
struct NavItem {
	const char *label;
	int action;
	int disabled;
	int active;
	int width;
};

static int
nav_pad(Ui *u)
{
	return imax(6, u->G);
}

static int
nav_row_h(Ui *u)
{
	return role_h(GfxFontBold) + imax(8, u->G + 2);
}

static int
nav_vtop(Ui *u)
{
	return imax(4, u->G / 2);
}

static int
nav_vgap(Ui *u)
{
	return imax(2, u->G / 4);
}

static int
nav_item_gap(Ui *u)
{
	return imax(4, u->G / 2);
}

static int
nav_build(Ui *u, App *a, NavItem *items)
{
	static const char *labels[7] = {
		"Dashboard", "Courses", "Playground", "Visual Lab",
		"Exercises", "Progress", "Settings"
	};
	static const int actions[7] = {
		ActNavDashboard, ActNavCourses, ActNavPlayground, ActNavLab,
		ActNavExercises, ActNavProgress, ActNavSettings
	};
	int padx, n, i;

	padx = nav_pad(u);
	n = 0;
	items[n].label = "P9 / ACADEMY";
	items[n].action = ActNone;
	items[n].disabled = 0;
	items[n].active = 0;
	items[n].width = role_w(GfxFontBold, items[n].label) + padx;
	n++;
	for(i = 0; i < 7; i++){
		items[n].label = labels[i];
		items[n].action = actions[i];
		items[n].disabled = 0;
		items[n].active = nav_route_active(a, actions[i]);
		items[n].width = role_w(GfxFontBold, items[n].label) + 2 * padx;
		n++;
	}
	items[n].label = "Back";
	items[n].action = ActBack;
	items[n].disabled = a->nhist <= 0;
	items[n].active = 0;
	items[n].width = role_w(GfxFontBold, items[n].label) + 2 * padx;
	n++;
	items[n].label = "Quit";
	items[n].action = ActQuit;
	items[n].disabled = 0;
	items[n].active = 0;
	items[n].width = role_w(GfxFontBold, items[n].label) + 2 * padx;
	n++;
	return n;
}

static int
nav_rows_for(Ui *u, NavItem *items, int n)
{
	int i, x, rows, margin, gap;

	margin = nav_pad(u) + u->G / 2;
	gap = nav_item_gap(u);
	x = margin;
	rows = 1;
	for(i = 0; i < n; i++){
		if(x > margin && x + items[i].width > u->W - margin){
			rows++;
			x = margin;
		}
		x += items[i].width + gap;
	}
	return rows;
}

static int
nav_total_h(Ui *u, App *a)
{
	NavItem items[12];
	int n, rows, top, rgap;

	n = nav_build(u, a, items);
	rows = nav_rows_for(u, items, n);
	top = nav_vtop(u);
	rgap = nav_vgap(u);
	return top + rows * nav_row_h(u) + (rows - 1) * rgap + top + 1;
}

static void
draw_nav(App *a)
{
	Ui *u;
	NavItem items[12];
	GfxRect r;
	char segbuf[64];
	int n, i, x, y, rh, margin, gap, top, rgap, padx, tx, ty;
	int hov, amt;
	GfxColor ink, bg, bd;

	u = &a->ui;
	if(u->sidebar_w > 0){
		draw_sidebar_nav(a);
		return;
	}
	n = nav_build(u, a, items);
	rh = nav_row_h(u);
	padx = nav_pad(u);
	margin = padx + u->G / 2;
	gap = nav_item_gap(u);
	top = nav_vtop(u);
	rgap = nav_vgap(u);

	gfx_fill(0, 0, u->W, u->nav_h, ColNav);
	gfx_fill(0, u->nav_h - 1, u->W, 1, ColRule);

	x = margin;
	y = top;
	for(i = 0; i < n; i++){
		if(x > margin && x + items[i].width > u->W - margin){
			x = margin;
			y += rh + rgap;
		}
		r.x = x;
		r.y = y;
		r.w = items[i].width;
		r.h = rh;
		ty = y + (rh - role_h(GfxFontBold)) / 2;
		if(items[i].action == ActNone){
			snprint(segbuf, sizeof segbuf, "%s", items[i].label);
			if(role_w(GfxFontBold, segbuf) <= r.w - u->G){
				tx = x + u->G / 2;
				gfx_text_role(tx, ty, "P9", ColAccent, GfxFontBold);
				tx += role_w(GfxFontBold, "P9");
				gfx_text_role(tx, ty, " / ", ColMuted, GfxFontBold);
				tx += role_w(GfxFontBold, " / ");
				gfx_text_role(tx, ty, "ACADEMY", ColInk, GfxFontBold);
			}else
				draw_fit_role(x + u->G / 2, ty, r.w - u->G, segbuf, ColInk, GfxFontBold);
		}else if(items[i].disabled){
			gfx_fill_round_rect(r.x, r.y, r.w, r.h, RadiusButton, ColNav);
			gfx_stroke_round_rect(r.x, r.y, r.w, r.h, RadiusButton, 1, ColRule);
			draw_fit_role(r.x + padx, ty, r.w - 2 * padx, items[i].label,
				ColMuted, GfxFontBold);
		}else{
			hov = u->mouse_known && rect_contains(r, u->mouse_x, u->mouse_y);
			amt = anim_amount(a, anim_key(2, items[i].action, 1),
				items[i].active ? 256 : (hov ? 110 : 0));
			if(items[i].active){
				bg = mix_color(ColPanel, ColAccentWash, amt);
				bd = mix_color(ColRule, ColAccent, amt);
				ink = mix_color(ColInk, ColAccent, amt);
			}else{
				bg = mix_color(ColPanel, ColRaised, amt);
				bd = mix_color(ColRule, ColBlueBorder, amt);
				ink = ColInk;
			}
			gfx_fill_round_rect(r.x, r.y, r.w, r.h, RadiusButton, bg);
			gfx_stroke_round_rect(r.x, r.y, r.w, r.h, RadiusButton, 1, bd);
			draw_fit_role(r.x + padx, ty, r.w - 2 * padx, items[i].label,
				ink, GfxFontBold);
			ui_add_hit_rect(u, r, items[i].action, 0);
		}
		x += items[i].width + gap;
	}
}

static int
status_bar_h(Ui *u)
{
	return role_h(GfxFontSmall) + imax(8, u->G + 2) + 2;
}

static void
draw_status(App *a)
{
	Ui *u;
	const char *prefix, *hint;
	GfxColor pcol, tcol;
	int y, padx, ty, prefixw, hintw, rightw, leftw, avail, sh;

	u = &a->ui;
	sh = role_h(GfxFontSmall);
	y = u->H - u->status_h;
	gfx_fill(0, y, u->W, u->status_h, ColNav);
	gfx_fill(0, y, u->W, 1, ColRule);
	padx = imax(10, u->G + 2);
	ty = y + 1 + (u->status_h - 1 - sh) / 2;

	switch(u->status_kind){
	case StatusError:
		prefix = "ERROR";
		pcol = ColError;
		tcol = ColInk;
		break;
	case StatusWarn:
		prefix = "WARNING";
		pcol = ColAmber;
		tcol = ColInk;
		break;
	case StatusOk:
		prefix = "OK";
		pcol = ColAccent;
		tcol = ColInk;
		break;
	default:
		prefix = "INFO";
		pcol = ColAccent;
		tcol = ColMuted;
		break;
	}

	if(a->route.type == RouteLesson)
		hint = "M complete   Backspace back   Up/Down scroll   Del quit";
	else if(a->route.type == RouteCourses)
		hint = "Enter open   Backspace back   Del quit";
	else if(a->route.type == RoutePlayground)
		hint = u->editor_focus ? "Esc release editor   Ctrl+Enter run   Tab 4 spaces" :
			"Enter run   Click editor to edit   Del quit";
	else if(a->route.type == RouteVisualLab)
		hint = "Click tabs and nodes   Up/Down scroll   Del quit";
	else
		hint = "1-7 navigate   Enter open   Backspace back   Del quit";
	hintw = role_w(GfxFontSmall, hint);
	rightw = hintw + padx * 2;
	leftw = u->W - padx * 2;
	if(a->set_hints && leftw - rightw >= 200){
		leftw -= rightw;
		draw_fit_role(u->W - padx - hintw, ty, hintw, hint, ColMuted, GfxFontSmall);
	}
	prefixw = role_w(GfxFontSmall, prefix);
	avail = leftw;
	if(avail <= 0)
		return;
	if(avail > prefixw + u->G){
		gfx_text_role(padx, ty, prefix, pcol, GfxFontSmall);
		draw_fit_n_role(padx + prefixw + u->G, ty, avail - prefixw - u->G,
			u->status, (int)strlen(u->status), tcol, GfxFontSmall);
	}else
		draw_fit_role(padx, ty, avail, u->status, tcol, GfxFontSmall);
}

static void
ui_scroll_geom(Ui *u, int scroll)
{
	int track_x, track_y, track_h, thumb_h, usable, ty;

	u->sb_rect.x = 0;
	u->sb_rect.y = 0;
	u->sb_rect.w = 0;
	u->sb_rect.h = 0;
	u->thumb_rect.x = 0;
	u->thumb_rect.y = 0;
	u->thumb_rect.w = 0;
	u->thumb_rect.h = 0;
	if(u->scroll_max <= 0 || u->view_rect.h <= 0 || u->content_h <= u->view_rect.h)
		return;
	track_x = u->view_rect.x + u->view_rect.w - u->sb_w - 2;
	track_y = u->view_rect.y + 2;
	track_h = u->view_rect.h - 4;
	if(track_h < 24 || u->sb_w < 4)
		return;
	u->sb_rect.x = track_x;
	u->sb_rect.y = track_y;
	u->sb_rect.w = u->sb_w;
	u->sb_rect.h = track_h;
	thumb_h = (int)((long)track_h * u->view_rect.h / u->content_h);
	if(thumb_h < u->U)
		thumb_h = u->U;
	if(thumb_h > track_h)
		thumb_h = track_h;
	usable = track_h - thumb_h;
	ty = track_y;
	if(usable > 0 && u->scroll_max > 0){
		ty += (int)((long)scroll * usable / u->scroll_max);
		if(ty > track_y + usable)
			ty = track_y + usable;
	}
	u->thumb_rect.x = track_x + 1;
	u->thumb_rect.y = ty;
	u->thumb_rect.w = u->sb_w - 2;
	u->thumb_rect.h = thumb_h;
	if(u->thumb_rect.w < 1)
		u->thumb_rect.w = 1;
}

static void
draw_scrollbar(App *a)
{
	Ui *u;
	GfxRect sb, th;

	u = &a->ui;
	ui_scroll_geom(u, a->route.scroll);
	sb = u->sb_rect;
	th = u->thumb_rect;
	if(sb.w <= 0 || sb.h <= 0)
		return;
	gfx_fill_round_rect(sb.x + 2, sb.y + 2, sb.w - 4, sb.h - 4, RadiusPill,
		ColPanel);
	if(th.w > 4 && th.h > 4)
		gfx_fill_round_rect(th.x + 2, th.y + 2, th.w - 4, th.h - 4, RadiusPill,
			u->dragging ? ColAccent : ColMuted);
}

/* ------------------------------------------------------------------ */
/* Frame layout and redraw                                             */

static void
ui_layout(App *a)
{
	Ui *u;
	int zw, sbw, padx, ow;

	u = &a->ui;
	u->W = gfx_width();
	u->H = gfx_height();
	if(u->W < 1)
		u->W = 1;
	if(u->H < 1)
		u->H = 1;
	u->U = role_h(GfxFontBody);
	u->dense = a->set_dense;
	if(gfx_width() < 600 || gfx_height() < 400){
		u->G = imax(6, u->U / 2);
		u->P = imax(10, 3 * u->U / 4);
	}else{
		u->G = imin(16, imax(12, 3 * u->U / 4));
		u->P = imin(20, imax(16, u->U));
	}
	zw = role_w(GfxFontBody, "0");
	if(zw < 1)
		zw = 1;
	u->wide = u->W >= 1120 && u->W >= 72 * zw;
	u->medium = !u->wide && u->W >= 820 && u->W >= 52 * zw;
	u->compact = !u->wide && !u->medium;
	u->narrow = u->compact && u->W < 600;
	u->tiny = u->W < 480 || u->H < 320;
	if(u->tiny && !u->tiny_notified){
		u->tiny_notified = 1;
		if(u->status_kind == StatusInfo || u->status_kind == StatusOk)
			app_set_status(a, StatusInfo, "More space improves this view.");
	}

	u->status_h = status_bar_h(u);
	u->sb_w = imax(10, u->G + 4);

	/* Persistent left sidebar; falls back to compact top navigation. */
	u->sidebar_w = 0;
	u->outline_w = 0;
	memset(&u->sidebar_rect, 0, sizeof u->sidebar_rect);
	memset(&u->outline_rect, 0, sizeof u->outline_rect);
	if(!u->tiny && u->W >= 820 && u->H >= 560){
		sbw = 220;
		if(u->W - sbw >= 560)
			u->sidebar_w = sbw;
	}
	if(u->sidebar_w > 0){
		u->sidebar_rect.x = 0;
		u->sidebar_rect.y = 0;
		u->sidebar_rect.w = u->sidebar_w;
		u->sidebar_rect.h = u->H - u->status_h;
		if(u->sidebar_rect.h < 0)
			u->sidebar_rect.h = 0;
		u->content_area.x = u->sidebar_w;
		u->content_area.y = 0;
		u->content_area.w = u->W - u->sidebar_w;
		u->content_area.h = u->H - u->status_h;
		u->nav_h = 0;
	}else{
		u->nav_h = nav_total_h(u, a);
		u->content_area.x = 0;
		u->content_area.y = u->nav_h;
		u->content_area.w = u->W;
		u->content_area.h = u->H - u->nav_h - u->status_h;
	}
	if(u->content_area.h < 0)
		u->content_area.h = 0;

	/* Optional lesson outline column only on very wide windows. */
	if(a->route.type == RouteLesson && u->content_area.w >= 1080 &&
		u->content_area.h >= 480){
		ow = 260;
		if(ow > u->content_area.w / 3)
			ow = u->content_area.w / 3;
		u->outline_w = ow;
		u->outline_rect.x = u->content_area.x + u->content_area.w - ow;
		u->outline_rect.y = u->content_area.y;
		u->outline_rect.w = ow;
		u->outline_rect.h = u->content_area.h;
	}

	u->view_rect.x = u->content_area.x;
	u->view_rect.y = u->content_area.y;
	u->view_rect.w = u->content_area.w - u->outline_w;
	u->view_rect.h = u->content_area.h;
	if(u->view_rect.w < 1)
		u->view_rect.w = 1;

	if(u->compact)
		padx = u->P;
	else if(u->medium)
		padx = u->P + u->G;
	else
		padx = 2 * u->P;
	if(u->sidebar_w > 0 && padx > u->P + u->G / 2)
		padx = u->P + u->G / 2;
	u->pad = padx;
	u->content_x = u->view_rect.x + padx;
	u->content_w = u->view_rect.w - u->sb_w - 4 - 2 * padx;
	if(u->content_w < 120){
		padx = 2;
		u->pad = padx;
		u->content_x = u->view_rect.x + padx;
		u->content_w = u->view_rect.w - u->sb_w - 4 - 2 * padx;
		if(u->content_w < 10)
			u->content_w = 10;
	}
}

static void
ui_route_draw(Ctx *c, int draw)
{
	switch(c->a->route.type){
	case RouteDashboard:
		view_dashboard(c, draw);
		break;
	case RouteCourses:
		view_courses(c, draw);
		break;
	case RouteLesson:
		view_lesson(c, draw);
		break;
	case RoutePlayground:
		view_playground(c, draw);
		break;
	case RouteVisualLab:
		view_visual_lab(c, draw);
		break;
	case RouteExercises:
		view_exercises(c, draw);
		break;
	case RouteProgress:
		view_progress(c, draw);
		break;
	case RouteSettings:
		view_settings(c, draw);
		break;
	default:
		view_dashboard(c, draw);
		break;
	}
}

static void
ui_redraw(App *a)
{
	Ui *u;
	Ctx c;
	int scroll;

	u = &a->ui;
	anim_begin_frame(a);
	ui_layout(a);
	gfx_clear(ColPaper);

	memset(&c, 0, sizeof c);
	c.a = a;
	c.u = u;
	c.sx = u->content_x;
	c.w = u->content_w;
	c.view = u->view_rect;
	c.view_y = u->view_rect.y;
	c.view_h = u->view_rect.h;

	/* Pass 1: measure document height without drawing or recording hits. */
	c.draw = 0;
	c.scroll = 0;
	c.y = 0;
	ui_route_draw(&c, 0);
	u->content_h = c.y;
	u->scroll_max = u->content_h > c.view_h ? u->content_h - c.view_h : 0;
	if(a->route.scroll < 0)
		a->route.scroll = 0;
	if(a->route.scroll > u->scroll_max)
		a->route.scroll = u->scroll_max;
	scroll = a->route.scroll;

	u->nhits = 0;
	u->primary_action = ActNone;
	u->primary_arg = 0;

	if(u->sidebar_w > 0)
		draw_sidebar(a);

	/* Pass 2: draw the visible viewport and record hit rectangles. */
	c.draw = 1;
	c.scroll = scroll;
	c.y = 0;
	gfx_set_clip(u->view_rect.x, u->view_rect.y, u->view_rect.w, u->view_rect.h);
	ui_route_draw(&c, 1);
	gfx_reset_clip();

	draw_scrollbar(a);
	draw_nav(a);
	draw_status(a);
	gfx_present();
	anim_finish_frame(a);
}

/* ------------------------------------------------------------------ */
/* Input dispatch                                                      */

static int
ui_hit_at(Ui *u, int x, int y, int *action, int *arg)
{
	int i;

	for(i = u->nhits - 1; i >= 0; i--){
		if(rect_contains(u->hits[i].r, x, y)){
			if(action != nil)
				*action = u->hits[i].action;
			if(arg != nil)
				*arg = u->hits[i].arg;
			return 1;
		}
	}
	return 0;
}

static int
ui_scroll_step(App *a, int delta)
{
	Ui *u;
	int v;

	u = &a->ui;
	v = a->route.scroll + delta;
	if(v < 0)
		v = 0;
	if(v > u->scroll_max)
		v = u->scroll_max;
	if(v != a->route.scroll){
		a->route.scroll = v;
		return 1;
	}
	return 0;
}

static void
ui_do_action(App *a, int action, int arg)
{
	Ui *u;
	int target, rc, i, bit, nsteps;
	long today;

	u = &a->ui;
	switch(action){
	case ActNone:
		break;
	case ActNavDashboard:
		app_go_dashboard(a);
		anim_start_bars(a);
		break;
	case ActNavCourses:
		app_go_courses(a);
		anim_start_bars(a);
		break;
	case ActBack:
		app_back(a);
		if(a->route.type == RouteVisualLab)
			anim_start_pulse(a, 1, 0);
		else
			anim_start_bars(a);
		break;
	case ActQuit:
		a->quit = 1;
		break;
	case ActOpenCourse:
		app_open_course(a, arg);
		anim_start_bars(a);
		break;
	case ActOpenLesson:
		app_open_lesson(a, arg);
		anim_start_bars(a);
		break;
	case ActToggleDone:
		app_toggle_done(a);
		anim_start_bars(a);
		break;
	case ActNextLesson:
		app_next_lesson(a);
		anim_start_bars(a);
		break;
	case ActReloadLesson:
		app_reload_lesson(a);
		anim_start_bars(a);
		break;
	case ActJumpBlock:
		if(a->route.type == RouteLesson && a->lesson_loaded &&
			arg >= 0 && arg < u->nblock_y){
			target = u->block_y[arg] - u->G;
			if(target < 0)
				target = 0;
			if(target > u->scroll_max)
				target = u->scroll_max;
			a->route.scroll = target;
		}
		break;
	case ActNavPlayground:
		app_go_page(a, RoutePlayground);
		u->editor_focus = 0;
		break;
	case ActNavLab:
		app_go_page(a, RouteVisualLab);
		anim_start_pulse(a, 1, 0);
		break;
	case ActNavExercises:
		app_go_page(a, RouteExercises);
		break;
	case ActNavProgress:
		app_go_page(a, RouteProgress);
		anim_start_bars(a);
		break;
	case ActNavSettings:
		app_go_page(a, RouteSettings);
		break;
	case ActRunCode:
		pg_run_action(a);
		break;
	case ActResetCode:
		playground_init(&a->pg);
		u->editor_focus = 0;
		u->editor_dragging = 0;
		app_set_status(a, StatusInfo, "Playground reset to the default %s example",
			playground_toolchain_name());
		break;
	case ActClearOutput:
		a->pg.ran = 0;
		a->pg.ok = 0;
		a->pg.exitcode = 0;
		a->pg.compiler_out[0] = '\0';
		a->pg.out[0] = '\0';
		a->pg.err[0] = '\0';
		app_set_status(a, StatusInfo, "Playground output cleared");
		break;
	case ActLabTab:
		if(arg == 0 || arg == 1){
			a->lab.tab = arg;
			if(arg == 1)
				anim_start_pulse(a, 1, 0);
		}
		break;
	case ActLabToggleBind:
		if(arg >= 0 && arg < 5){
			bit = 1 << arg;
			a->lab.bindmask ^= bit;
			a->lab.node = 0;
			anim_start_pulse(a, 2, arg);
			if(a->lab.bindmask & bit)
				app_set_status(a, StatusInfo, "Enabled %s", lab_bind_ops[arg]);
			else
				app_set_status(a, StatusInfo, "Disabled %s", lab_bind_ops[arg]);
		}
		break;
	case ActLabSelectNode:
		a->lab.node = arg;
		break;
	case ActLabStep:
		nsteps = lab_node_count();
		if(arg >= 0 && arg < nsteps){
			a->lab.step = arg;
			anim_start_pulse(a, 1, 0);
		}
		break;
	case ActLabNext:
		nsteps = lab_node_count();
		a->lab.step++;
		if(a->lab.step >= nsteps)
			a->lab.step = 0;
		anim_start_pulse(a, 1, 0);
		break;
	case ActLabPrev:
		nsteps = lab_node_count();
		a->lab.step--;
		if(a->lab.step < 0)
			a->lab.step = nsteps - 1;
		anim_start_pulse(a, 1, 0);
		break;
	case ActLabReset:
		a->lab.step = 0;
		anim_start_pulse(a, 1, 0);
		break;
	case ActExerciseFilter:
		if(arg >= 0 && arg <= 3)
			u->ex_filter = arg;
		break;
	case ActToggleExercise:
		if(arg >= 0 && arg < a->nexercises){
			rc = progress_toggle_solved(&a->prog, a->exercises[arg].id);
			if(rc < 0){
				app_set_status(a, StatusError, "Could not change exercise: %s",
					port_errstr());
				break;
			}
			today = p9today();
			(void)progress_touch_day(&a->prog, today);
			a->progress_dirty = 1;
			if(app_save_progress(a, 1) == 0){
				if(rc == 1)
					app_set_status(a, StatusOk, "Marked %s solved - progress saved",
						a->exercises[arg].id);
				else
					app_set_status(a, StatusOk, "Marked %s open - progress saved",
						a->exercises[arg].id);
			}
			anim_start_bars(a);
		}
		break;
	case ActSetDensity:
		if(arg == 1)
			a->set_dense = 1;
		else if(arg == 0)
			a->set_dense = 0;
		else
			a->set_dense = !a->set_dense;
		u->dense = a->set_dense;
		app_set_status(a, StatusInfo, "Line spacing: %s",
			a->set_dense ? "dense" : "comfortable");
		break;
	case ActSetHints:
		if(arg == 1)
			a->set_hints = 1;
		else if(arg == 0)
			a->set_hints = 0;
		else
			a->set_hints = !a->set_hints;
		app_set_status(a, StatusInfo, "Status bar keyboard hints %s",
			a->set_hints ? "shown" : "hidden");
		break;
	case ActResetProgress:
		if(arg == 1){
			a->reset_armed = 1;
			app_set_status(a, StatusWarn, "Reset requires confirmation below");
		}else if(arg == 2){
			progress_init(&a->prog);
			a->progress_dirty = 1;
			a->reset_armed = 0;
			if(app_save_progress(a, 1) == 0)
				app_set_status(a, StatusOk, "All local progress reset - state file rewritten");
			else
				app_set_status(a, StatusError, "Reset in memory but state save failed");
			anim_start_bars(a);
		}else{
			a->reset_armed = 0;
			app_set_status(a, StatusInfo, "Progress reset cancelled");
		}
		break;
	}
	for(i = 0; i < 0; i++)
		(void)i;
	u->press_active = 0;
}

static int
ui_key(App *a, GfxEvent *ev)
{
	Ui *u;
	unsigned int key;
	int action, arg, line, page, v;
	int hit, mods;

	u = &a->ui;
	key = ev->key;
	mods = ev->mods;
	if(a->route.type == RoutePlayground && u->editor_focus){
		pg_key(a, ev);
		return 1;
	}
	if((mods & GfxModCtrl) && (key == 'q' || key == 'Q')){
		a->quit = 1;
		return 0;
	}
	line = line_h(u);
	page = u->view_rect.h * 85 / 100;
	if(page < line)
		page = line;

	if(key == GKeyDelete || key == 'q' || key == 'Q'){
		a->quit = 1;
		return 0;
	}
	if(key >= '1' && key <= '7'){
		static const int navacts[7] = {
			ActNavDashboard, ActNavCourses, ActNavPlayground, ActNavLab,
			ActNavExercises, ActNavProgress, ActNavSettings
		};

		ui_do_action(a, navacts[key - '1'], 0);
		return 1;
	}
	if(key == GKeyBackspace || key == GKeyEscape){
		if(a->nhist > 0)
			ui_do_action(a, ActBack, 0);
		return 1;
	}
	if(key == 'm' || key == 'M'){
		if(a->route.type == RouteLesson)
			ui_do_action(a, ActToggleDone, 0);
		return 1;
	}
	if(key == GKeyEnter){
		hit = 0;
		action = ActNone;
		arg = 0;
		if(u->mouse_known)
			hit = ui_hit_at(u, u->mouse_x, u->mouse_y, &action, &arg);
		if(!hit){
			action = u->primary_action;
			arg = u->primary_arg;
		}
		ui_do_action(a, action, arg);
		return 1;
	}
	v = a->route.scroll;
	if(key == GKeyUp)
		v -= line;
	else if(key == GKeyDown)
		v += line;
	else if(key == GKeyPageUp)
		v -= page;
	else if(key == GKeyPageDown || key == ' ')
		v += page;
	else if(key == GKeyHome)
		v = 0;
	else if(key == GKeyEnd)
		v = u->scroll_max;
	else
		return 0;
	if(v < 0)
		v = 0;
	if(v > u->scroll_max)
		v = u->scroll_max;
	a->route.scroll = v;
	return 1;
}

static int
ui_mouse_down(App *a, GfxEvent *ev)
{
	Ui *u;
	int action, arg, page;

	u = &a->ui;
	u->mouse_x = ev->x;
	u->mouse_y = ev->y;
	u->mouse_known = 1;
	if(ev->button != 1)
		return 0;
	u->press_active = 0;
	if(a->route.type == RoutePlayground){
		if(pg_point_in_editor(u, ev->x, ev->y)){
			u->editor_focus = 1;
			u->press_active = 0;
			u->editor_dragging = 1;
			a->pg.cursor = pg_pos_at_screen(a, ev->x, ev->y);
			a->pg.anchor = a->pg.cursor;
			a->pg.has_sel = 0;
			return 1;
		}
		u->editor_focus = 0;
		u->editor_dragging = 0;
	}
	if(u->sb_rect.w > 0 && rect_contains(u->sb_rect, ev->x, ev->y)){
		if(rect_contains(u->thumb_rect, ev->x, ev->y)){
			u->dragging = 1;
			u->drag_off = ev->y - u->thumb_rect.y;
		}else{
			page = u->view_rect.h * 85 / 100;
			if(page < line_h(u))
				page = line_h(u);
			if(ev->y < u->thumb_rect.y)
				page = -page;
			(void)ui_scroll_step(a, page);
		}
		return 1;
	}
	if(ui_hit_at(u, ev->x, ev->y, &action, &arg)){
		u->press_active = 1;
		u->press_action = action;
		u->press_arg = arg;
	}
	return 0;
}

static int
ui_mouse_up(App *a, GfxEvent *ev)
{
	Ui *u;
	int action, arg;

	u = &a->ui;
	u->mouse_x = ev->x;
	u->mouse_y = ev->y;
	u->mouse_known = 1;
	if(ev->button != 1)
		return 0;
	if(u->editor_dragging){
		u->editor_dragging = 0;
		if(a->route.type == RoutePlayground){
			a->pg.cursor = pg_pos_at_screen(a, ev->x, ev->y);
			a->pg.has_sel = a->pg.cursor != a->pg.anchor;
		}
		return 1;
	}
	if(u->dragging){
		u->dragging = 0;
		return 1;
	}
	if(u->press_active){
		u->press_active = 0;
		if(ui_hit_at(u, ev->x, ev->y, &action, &arg) &&
			action == u->press_action && arg == u->press_arg){
			ui_do_action(a, action, arg);
			return 1;
		}
	}
	return 0;
}

static int
ui_mouse_move(App *a, GfxEvent *ev)
{
	Ui *u;
	int usable, ny, v, moved;

	u = &a->ui;
	moved = !u->mouse_known || u->mouse_x != ev->x || u->mouse_y != ev->y;
	u->mouse_x = ev->x;
	u->mouse_y = ev->y;
	u->mouse_known = 1;
	if(u->editor_dragging && a->route.type == RoutePlayground){
		if(!(ev->buttons & 1)){
			u->editor_dragging = 0;
			return moved;
		}
		a->pg.cursor = pg_pos_at_screen(a, ev->x, ev->y);
		a->pg.has_sel = a->pg.cursor != a->pg.anchor;
		return 1;
	}
	if(!u->dragging || !(ev->buttons & 1))
		return moved;
	if(u->sb_rect.h <= 0 || u->thumb_rect.h <= 0 || u->scroll_max <= 0)
		return moved;
	usable = u->sb_rect.h - u->thumb_rect.h;
	if(usable <= 0)
		return moved;
	ny = ev->y - u->drag_off - u->sb_rect.y;
	if(ny < 0)
		ny = 0;
	if(ny > usable)
		ny = usable;
	v = (int)((long)ny * u->scroll_max / usable);
	if(v != a->route.scroll){
		a->route.scroll = v;
		return 1;
	}
	return moved;
}

static int
ui_wheel(App *a, int delta)
{
	Ui *u;
	Playground *pg;
	int nlines, vis, max, nt;

	u = &a->ui;
	if(delta == 0)
		return 0;
	if(a->route.type == RoutePlayground && u->mouse_known &&
		pg_point_in_editor(u, u->mouse_x, u->mouse_y)){
		pg = &a->pg;
		nlines = pg_line_count_buf(pg->code, pg->len);
		vis = u->pg_visible > 0 ? u->pg_visible : 16;
		max = nlines - vis;
		if(max > 0){
			nt = pg->top + delta * 3;
			if(nt < 0)
				nt = 0;
			if(nt > max)
				nt = max;
			if(nt != pg->top){
				pg->top = nt;
				return 1;
			}
			return 0;
		}
	}
	return ui_scroll_step(a, delta * line_h(u) * 3);
}

void
ui_run(App *a)
{
	GfxEvent ev;
	int need, got;

	anim_start_bars(a);
	ui_redraw(a);
	while(!a->quit){
		memset(&ev, 0, sizeof ev);
		if(a->ui.animating){
			got = gfx_wait_event_timeout(&ev, 16);
			if(!got){
				ui_redraw(a);
				continue;
			}
		}else
			gfx_wait_event(&ev);
		need = 0;
		switch(ev.type){
		case GfxEvQuit:
			a->quit = 1;
			break;
		case GfxEvExpose:
		case GfxEvResize:
			need = 1;
			break;
		case GfxEvWheel:
			need = ui_wheel(a, ev.delta);
			break;
		case GfxEvKey:
			need = ui_key(a, &ev);
			break;
		case GfxEvMouseDown:
			need = ui_mouse_down(a, &ev);
			break;
		case GfxEvMouseUp:
			need = ui_mouse_up(a, &ev);
			break;
		case GfxEvMouseMove:
			need = ui_mouse_move(a, &ev);
			break;
		default:
			break;
		}
		if(a->quit)
			break;
		if(need)
			ui_redraw(a);
	}
}





