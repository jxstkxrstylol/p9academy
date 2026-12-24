/*
 * dat.h - shared models and application state for P9 Academy.
 *
 * These structures are identical for the native 9front build and the
 * native X11 Linux build.  Only gfx.h hides platform drawing details.
 */
#ifndef P9_DAT_H
#define P9_DAT_H

#include "port.h"
#include "gfx.h"

#define P9_VERSION "0.1"

enum {
	P9_ID_MAX = 32,
	P9_PATH_MAX = 512,
	P9_TITLE_MAX = 200,
	P9_SUMMARY_MAX = 1024,
	P9_PREREQ_MAX = 160,
	P9_EFFORT_MAX = 48,
	P9_DIFFICULTY_MAX = 24,
	P9_ERROR_MAX = 256,
	P9_STATUS_MAX = 512,

	P9_MAX_COURSES = 16,
	P9_MAX_LESSONS = 128,
	P9_MAX_BLOCKS = 256,
	P9_MAX_ITEMS = 32,
	P9_MAX_DONE = 256,
	P9_MAX_SOLVED = 256,
	P9_MAX_DAYS = 180,
	P9_MAX_EXERCISES = 256,
	P9_MAX_HISTORY = 32,
	P9_MAX_HITS = 512,
	P9_MAX_STATE_BYTES = 262144,
	P9_ANIM_SLOTS = 256,
	P9_ANIM_MS = 120,
	P9_BAR_MS = 450,
	P9_PULSE_MS = 650,
	P9_MAX_SOURCE_BYTES = 2 * 1024 * 1024,
	P9_MAX_LESSON_BYTES = 512 * 1024,
	P9_MAX_LINE = 65536,
	P9_CODE_MAX = 16384,
	P9_OUT_MAX = 8192
};

/* Lesson body block types emitted by lesson.c. */
enum {
	BlockSection = 1,
	BlockNote,
	BlockWarning,
	BlockCode,
	BlockExercise,
	BlockObjectives,
	BlockOutcomes,
	BlockReferences
};

typedef struct Block Block;
struct Block {
	int type;
	char *title;	/* section heading, code title, exercise title */
	char *text;	/* paragraph text, note/warning body, description */
	char *meta;	/* code language or exercise type */
	char *path;	/* code example path relative to content root */

	char **items;	/* objectives, outcomes, references */
	int nitems;

	/* Code examples are loaded after parsing; failures stay local. */
	char *src;
	long srclen;
	int srcloaded;
	int srcerr;
	char srcerrmsg[P9_ERROR_MAX];
};

typedef struct Lesson Lesson;
struct Lesson {
	char id[P9_ID_MAX];
	char course[P9_ID_MAX];
	char course_title[P9_TITLE_MAX];
	char title[P9_TITLE_MAX];
	char difficulty[P9_DIFFICULTY_MAX];
	char effort[P9_EFFORT_MAX];
	char prereq[P9_PREREQ_MAX];
	char summary[P9_SUMMARY_MAX];

	Block *blocks;
	int nblocks;
	int ncapacity;
};

typedef struct LessonMeta LessonMeta;
struct LessonMeta {
	char id[P9_ID_MAX];
	char course[P9_ID_MAX];
	char path[P9_PATH_MAX];	/* relative to content root */
	char title[P9_TITLE_MAX];
	char difficulty[P9_DIFFICULTY_MAX];
	char effort[P9_EFFORT_MAX];
	char prereq[P9_PREREQ_MAX];
	char summary[P9_SUMMARY_MAX];

	int course_idx;
	int order;		/* zero-based within the course */
	int valid;		/* metadata and prerequisite checks passed */
	char error[P9_ERROR_MAX];
	int error_line;
};

typedef struct Course Course;
struct Course {
	char id[P9_ID_MAX];
	char title[P9_TITLE_MAX];
	char summary[P9_SUMMARY_MAX];
	char meta[P9_TITLE_MAX];

	int first_lesson;
	int nlesson;
};

typedef struct Catalog Catalog;
struct Catalog {
	Course courses[P9_MAX_COURSES];
	int ncourse;
	LessonMeta lessons[P9_MAX_LESSONS];
	int nlesson;
};

typedef struct Progress Progress;
struct Progress {
	char last[P9_ID_MAX];
	char done[P9_MAX_DONE][P9_ID_MAX];
	int ndone;
	char solved[P9_MAX_SOLVED][P9_ID_MAX];
	int nsolved;
	long days[P9_MAX_DAYS];	/* ascending UTC day numbers with activity */
	int ndays;
};

typedef struct ExerciseItem ExerciseItem;
struct ExerciseItem {
	char id[P9_ID_MAX];
	char type[P9_ID_MAX];
	char title[P9_TITLE_MAX];
	char lesson_id[P9_ID_MAX];
	int lesson_idx;
	int is_project;
	char prompt[P9_SUMMARY_MAX];
};

typedef struct Playground Playground;
struct Playground {
	char code[P9_CODE_MAX];
	int len;
	int cursor;
	int anchor;
	int has_sel;
	int top;		/* first visible editor line */
	int ran;
	int ok;
	int exitcode;
	char compiler_out[P9_OUT_MAX];
	char out[P9_OUT_MAX];
	char err[P9_ERROR_MAX];
};

typedef struct VisualLab VisualLab;
struct VisualLab {
	int tab;	/* 0 namespace bind tree, 1 9P flow */
	int bindmask;	/* enabled bind operations */
	int node;	/* selected namespace node */
	int step;	/* current 9P exchange */
};

/* Routes and actions.  History stores stable IDs, never model pointers. */
enum {
	RouteDashboard = 1,
	RouteCourses,
	RouteLesson,
	RoutePlayground,
	RouteVisualLab,
	RouteExercises,
	RouteProgress,
	RouteSettings
};

typedef struct Route Route;
struct Route {
	int type;
	char course_id[P9_ID_MAX];
	char lesson_id[P9_ID_MAX];
	int scroll;
};

enum {
	ActNone = 0,
	ActNavDashboard,
	ActNavCourses,
	ActBack,
	ActQuit,
	ActOpenCourse,
	ActOpenLesson,
	ActToggleDone,
	ActNextLesson,
	ActReloadLesson,
	ActJumpBlock,
	ActNavPlayground,
	ActNavLab,
	ActNavExercises,
	ActNavProgress,
	ActNavSettings,
	ActRunCode,
	ActResetCode,
	ActClearOutput,
	ActLabTab,
	ActLabToggleBind,
	ActLabSelectNode,
	ActLabStep,
	ActLabPrev,
	ActLabNext,
	ActLabReset,
	ActExerciseFilter,
	ActToggleExercise,
	ActSetDensity,
	ActSetHints,
	ActResetProgress
};

typedef struct Hit Hit;
struct Hit {
	GfxRect r;
	int action;
	int arg;
};

enum {
	StatusInfo = 0,
	StatusOk,
	StatusError,
	StatusWarn
};

typedef struct AnimSlot AnimSlot;
struct AnimSlot {
	int key;		/* stable hash of a visible control, 0 = free */
	int value;		/* current interpolation, 0..256 */
	int target;		/* desired interpolation, 0..256 */
	int seen;		/* frame stamp while drawn */
};

typedef struct Ui Ui;
struct Ui {
	int W;
	int H;
	int U;			/* font line height */
	int G;			/* standard gap */
	int P;			/* panel padding */
	int compact;
	int medium;
	int narrow;
	int wide;
	int tiny;
	int tiny_notified;	/* one-time small-window notice shown */

	int nav_h;
	int status_h;
	int sidebar_w;		/* persistent left navigation width, 220 or 0 */
	int dense;		/* compact line spacing preference */
	int editor_focus;	/* playground editor owns printable keys */
	int editor_dragging;	/* mouse selection drag in playground editor */
	int ex_filter;		/* Exercises view filter */
	GfxRect pg_editor_rect;	/* screen rect of playground editor body */
	int pg_text_x;
	int pg_text_y;
	int pg_clh;
	int pg_visible;
	int selected_course;	/* index into catalog courses, or -1 */
	GfxRect content_area;	/* between navigation and status bars */
	GfxRect view_rect;	/* scrollable viewport for current route */
	GfxRect sidebar_rect;	/* persistent left navigation column */
	GfxRect outline_rect;	/* lesson outline column in very wide layout */
	int outline_w;		/* lesson outline width, or 0 */
	int content_x;		/* screen x of content document origin */
	int content_w;		/* usable width for content blocks */
	int sb_w;		/* scrollbar track width */
	int pad;		/* content padding */

	int primary_action;	/* sensible Enter action when no hit is hovered */
	int primary_arg;

	int content_h;
	int scroll_max;
	GfxRect sb_rect;
	GfxRect thumb_rect;
	int dragging;
	int drag_off;

	/* Document y of each top-level lesson block, filled while measuring. */
	int block_y[P9_MAX_BLOCKS];
	int nblock_y;

	Hit hits[P9_MAX_HITS];
	int nhits;

	/* Click activation happens on release over the pressed control. */
	int press_active;
	int press_action;
	int press_arg;

	int mouse_x;
	int mouse_y;
	int mouse_known;

	/* Event-driven animations; the run loop only ticks while animating. */
	AnimSlot anim[P9_ANIM_SLOTS];
	int anim_seen;
	unsigned long anim_last_ms;
	int animating;
	unsigned long bar_start_ms;
	int bar_animating;
	unsigned long pulse_start_ms;
	int pulse_active;
	int pulse_kind;		/* 1 = 9P packet, 2 = bind highlight */
	int pulse_bind;

	char status[P9_STATUS_MAX];
	int status_kind;
};

typedef struct App App;
struct App {
	char root[PORT_PATH_MAX];
	char state_path[PORT_PATH_MAX];

	Catalog cat;
	Progress prog;
	int progress_dirty;
	int progress_unsaved;

	Route route;
	Route hist[P9_MAX_HISTORY];
	int nhist;

	Lesson cur;
	int lesson_loaded;
	int lesson_failed;
	int lesson_failed_idx;
	char lesson_error[P9_ERROR_MAX];
	int lesson_error_line;
	char lesson_error_path[P9_PATH_MAX];

	int quit;
	int exit_code;

	ExerciseItem exercises[P9_MAX_EXERCISES];
	int nexercises;
	int ex_loaded;

	Playground pg;
	VisualLab lab;

	int set_dense;
	int set_hints;
	int reset_armed;
	int inited;

	Ui ui;
};

#endif
