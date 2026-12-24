/*
 * fns.h - contracts shared by the portable application modules.
 */
#ifndef P9_FNS_H
#define P9_FNS_H

#include "port.h"
#include "gfx.h"
#include "dat.h"

/* lesson.c: strict, line-oriented lesson parser and example loader. */
void lesson_init(Lesson *l);
void lesson_free(Lesson *l);
int lesson_load(const char *fullpath, const char *display_path,
	const char *expected_id, const char *root, Lesson *out,
	char *err, int errlen, int *errline);
int lesson_load_examples(Lesson *l, const char *root);
const char *lesson_id_for_block(const Lesson *l, int blockidx,
	char *buf, int buflen);

/* progress.c: p9academy.state persistence and completion queries. */
void progress_init(Progress *p);
int progress_load(Progress *p, const char *path, int *missing,
	char *err, int errlen);
int progress_save(Progress *p, const char *path, char *err, int errlen);
int progress_is_done(const Progress *p, const char *id);
int progress_toggle(Progress *p, const char *id);
void progress_set_last(Progress *p, const char *id);
int progress_course_done(const Catalog *cat, const Progress *p, int course_idx);
int progress_total_done(const Catalog *cat, const Progress *p);
int progress_is_solved(const Progress *p, const char *id);
int progress_toggle_solved(Progress *p, const char *id);
int progress_total_solved(const Progress *p);
int progress_touch_day(Progress *p, long day);
int progress_streak(const Progress *p, long today);
int progress_active_days(const Progress *p);

/* catalog loading lives with the lesson parser in lesson.c. */
void catalog_init(Catalog *cat);
int catalog_load(Catalog *cat, const char *root, char *err, int errlen);
int catalog_course_index(const Catalog *cat, const char *id);
int catalog_lesson_index(const Catalog *cat, const char *id);
int catalog_lesson_index_in_course(const Catalog *cat, int course_idx, const char *id);
int catalog_valid_lesson_count(const Catalog *cat);

/* playground.c: editable native code buffer runner (gcc on Linux, cc/ld on 9front). */
void playground_init(Playground *pg);
const char *playground_default_code(void);
const char *playground_toolchain_name(void);
int playground_run(Playground *pg, char *err, int errlen);

/* ui.c: shared responsive interface, input mapping, and actions. */
int p9academy_main(int argc, char **argv);
void ui_run(App *a);
void ui_init_state(App *a);
int app_open_lesson(App *a, int lesson_idx);
void app_set_status(App *a, int kind, const char *fmt, ...);

#endif
