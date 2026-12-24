/*
 * gfx.h - the small platform boundary used by the P9 Academy UI.
 *
 * Shared code draws with window-local coordinates: (0,0) is the top-left
 * of the drawable area.  gfx_p9.c translates those coordinates into the
 * libdraw image coordinates supplied by rio.  gfx_x11.c translates them
 * to X11 drawables.  No libdraw, X11, or event type appears above this
 * header.
 */
#ifndef P9_GFX_H
#define P9_GFX_H

/* Palette: 0xRRGGBBAA, modern dark-slate desktop theme. */
#define ColPaper        0x0D1117FF
#define ColNav          0x111621FF
#define ColPanel        0x1A2230FF
#define ColRaised       0x263146FF
#define ColInk          0xF1F5FAFF
#define ColMuted        0x9AA8BCFF
#define ColRule         0x2B3547FF
#define ColAccent       0x4FD1B5FF
#define ColAccentWash   0x143A34FF
#define ColBlue         0x4F8EF7FF
#define ColBlueWash     0x1B2F52FF
#define ColBlueBorder   0x6CA8FFFF
#define ColAmber        0xF0B45CFF
#define ColAmberWash    0x3A2C16FF
#define ColError        0xF28B82FF
#define ColErrorWash    0x3D1F20FF
#define ColCodePaper    0x0A0E14FF
#define ColCodeInk      0xE6EDF3FF
#define ColCodeMuted    0x7D8DA1FF
#define ColWhite        0xFFFFFFFF
#define ColBlack        0x000000FF

/* Shared corner radii. */
#define RadiusCard	14
#define RadiusButton	9
#define RadiusPill	999

/* Typography roles.  Every backend provides readable metrics for each. */
enum {
	GfxFontBody = 0,
	GfxFontBold,
	GfxFontHeading,
	GfxFontSmall,
	GfxFontMono,
	GfxFontCount
};

/* Keyboard modifiers reported with key and mouse events. */
enum {
	GfxModShift = 1,
	GfxModCtrl = 2,
	GfxModAlt = 4
};

typedef unsigned int GfxColor;

typedef struct GfxRect GfxRect;
struct GfxRect {
	int x;
	int y;
	int w;
	int h;
};

/* Event kinds delivered by the backend. */
enum {
	GfxEvNone = 0,
	GfxEvMouseDown,
	GfxEvMouseUp,
	GfxEvMouseMove,
	GfxEvKey,
	GfxEvResize,
	GfxEvQuit,
	GfxEvWheel,
	GfxEvExpose
};

/* Abstract keys.  Printable ASCII keys use their ASCII value. */
enum {
	GKeyNone = 0,
	GKeyUp = 0x100,
	GKeyDown,
	GKeyLeft,
	GKeyRight,
	GKeyHome,
	GKeyEnd,
	GKeyPageUp,
	GKeyPageDown,
	GKeyDelete,
	GKeyEscape,
	GKeyEnter,
	GKeyBackspace,
	GKeyTab
};

typedef struct GfxEvent GfxEvent;
struct GfxEvent {
	int type;
	int x;
	int y;
	int button;	/* mouse button number, 1 is primary */
	int buttons;	/* bit mask: 1 left, 2 middle, 4 right */
	int delta;	/* wheel: negative is up, positive is down */
	unsigned int key;
	int mods;	/* GfxModShift / GfxModCtrl / GfxModAlt */
};

/*
 * Backend lifetime.  gfx_init returns 0 on success and -1 on failure,
 * writing a human-readable reason into errbuf.  gfx_shutdown releases
 * every backend resource and is safe after a successful init.
 */
int gfx_init(const char *title, int width, int height, char *errbuf, int errlen);
void gfx_shutdown(void);
int gfx_width(void);
int gfx_height(void);

/* Font metrics and measurement.  All heights include ascent and descent. */
int gfx_font_height(void);
int gfx_font_ascent(void);
int gfx_text_width(const char *s);
int gfx_text_nwidth(const char *s, int n);

/* Role-aware text metrics and drawing (body, bold, heading, small, mono). */
int gfx_font_height_role(int role);
int gfx_font_ascent_role(int role);
int gfx_text_width_role(int role, const char *s);
int gfx_text_nwidth_role(int role, const char *s, int n);
void gfx_text_role(int x, int y, const char *s, GfxColor color, int role);
void gfx_textn_role(int x, int y, const char *s, int n, GfxColor color,
	int role);

/* Drawing primitives.  Text coordinates are the top-left of the line box. */
void gfx_clear(GfxColor color);
void gfx_fill(int x, int y, int w, int h, GfxColor color);
void gfx_frame(int x, int y, int w, int h, GfxColor color, int thick);
/*
 * Rounded rectangles use corner radius r, clamped to half the box, so
 * RadiusPill always gives a capsule.  r <= 0 draws a plain rectangle.
 */
void gfx_fill_round_rect(int x, int y, int w, int h, int r, GfxColor color);
void gfx_stroke_round_rect(int x, int y, int w, int h, int r, int thick,
	GfxColor color);
void gfx_line(int x1, int y1, int x2, int y2, GfxColor color);
void gfx_text(int x, int y, const char *s, GfxColor color);
void gfx_textn(int x, int y, const char *s, int n, GfxColor color);

/*
 * Clipping is strict: drawing outside the requested rectangle has no
 * effect until gfx_reset_clip is called.  The UI always pairs set/reset.
 */
void gfx_set_clip(int x, int y, int w, int h);
void gfx_reset_clip(void);
void gfx_present(void);

/*
 * Monotonic millisecond clock used to drive short UI animations.  The
 * value may wrap; callers compare unsigned differences over short spans.
 */
unsigned long gfx_now_ms(void);

/*
 * gfx_wait_event blocks until the next event with no periodic wakeups.
 * gfx_wait_event_timeout waits up to timeout_ms milliseconds for an event
 * and returns 1 when ev was filled, or 0 on timeout (ev->type is GfxEvNone).
 * timeout_ms <= 0 performs a non-blocking poll.  The backends only arm a
 * periodic tick while the caller is actively animating; once the UI settles
 * it calls gfx_wait_event again so idle CPU use returns to zero.
 * Expose events request a redraw.
 */
void gfx_wait_event(GfxEvent *ev);
int gfx_wait_event_timeout(GfxEvent *ev, int timeout_ms);

#endif
