/*
 * main.c - process entry, option handling, path selection, and lifetime.
 *
 * Both platform shells call p9academy_main: gfx_p9.c from threadmain on
 * 9front and gfx_x11.c from main on Linux.  The shared code parses the
 * catalog and progress before initialization so startup content errors
 * fail clearly with a nonempty status and no half-open window.
 */
#include "fns.h"

static const char usage_text[] =
	"usage: p9academy [-c content-root] [-s state-file]\n"
	"\n"
	"  -c root   read lessons/index and lessons from root\n"
	"  -s file   read and write progress in file\n"
	"  -h        show this help\n"
	"\n"
	"Without -c, /sys/lib/p9academy is preferred, then the current\n"
	"directory when lessons/index exists there.  Without -s, progress\n"
	"lives at $home/lib/p9academy/p9academy.state.\n";

static void
show_usage(void)
{
#ifdef PLAN9
	print("%s", (char *)usage_text);
#else
	fputs(usage_text, stdout);
#endif
}

static int
has_file(const char *root, const char *rel)
{
	char *path;
	int ok;

	path = p9path_join(root, rel);
	if(path == nil)
		return 0;
	ok = p9exists(path);
	free(path);
	return ok;
}

static int
copy_path(char *dst, int cap, const char *src, const char *what)
{
	int n;

	if(src == nil || src[0] == '\0'){
		port_warn("p9academy: empty %s path", what);
		return -1;
	}
	n = (int)strlen(src);
	if(n >= cap){
		port_warn("p9academy: %s path is too long (limit %d bytes)", what, cap - 1);
		return -1;
	}
	memcpy(dst, src, n + 1);
	return 0;
}

static int
resolve_state_path(char *dst, int cap, const char *override)
{
	char *home, *dir, *file;
	int rc;

	if(override != nil)
		return copy_path(dst, cap, override, "state");
	home = getenv("home");
	if(home == nil || home[0] == '\0')
		home = getenv("HOME");
	if(home == nil || home[0] == '\0')
		home = ".";
	dir = p9path_join(home, "lib/p9academy");
	if(dir == nil){
		port_warn("p9academy: out of memory building state path");
		return -1;
	}
	file = p9path_join(dir, "p9academy.state");
	free(dir);
	if(file == nil){
		port_warn("p9academy: out of memory building state path");
		return -1;
	}
	rc = copy_path(dst, cap, file, "state");
	free(file);
	return rc;
}

int
p9academy_main(int argc, char **argv)
{
	App *a;
	char gfxerr[PORT_ERR_MAX];
	char perr[P9_ERROR_MAX];
	char cerr[P9_ERROR_MAX];
	const char *croot, *sfile;
	int i, missing, rc, done, installed;

	croot = nil;
	sfile = nil;
	for(i = 1; i < argc; i++){
		if(strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "-?") == 0){
			show_usage();
			return 0;
		}
		if(strcmp(argv[i], "-c") == 0){
			if(i + 1 >= argc || croot != nil){
				port_warn("p9academy: -c needs exactly one argument");
				return 2;
			}
			croot = argv[++i];
			continue;
		}
		if(strcmp(argv[i], "-s") == 0){
			if(i + 1 >= argc || sfile != nil){
				port_warn("p9academy: -s needs exactly one argument");
				return 2;
			}
			sfile = argv[++i];
			continue;
		}
		port_warn("p9academy: unknown argument '%s' (try -h)", argv[i]);
		return 2;
	}

	a = malloc(sizeof *a);
	if(a == nil){
		port_warn("p9academy: out of memory allocating application state");
		return 1;
	}
	memset(a, 0, sizeof *a);
	a->ui.selected_course = -1;
	port_clearerr();
	catalog_init(&a->cat);
	progress_init(&a->prog);

	if(croot != nil){
		if(copy_path(a->root, (int)sizeof a->root, croot, "content") < 0){
			free(a);
			return 1;
		}
	}else if(has_file("/sys/lib/p9academy", "lessons/index"))
		copy_path(a->root, (int)sizeof a->root, "/sys/lib/p9academy", "content");
	else if(has_file(".", "lessons/index"))
		copy_path(a->root, (int)sizeof a->root, ".", "content");
	else
		copy_path(a->root, (int)sizeof a->root, "/sys/lib/p9academy", "content");

	if(resolve_state_path(a->state_path, (int)sizeof a->state_path, sfile) < 0){
		free(a);
		return 1;
	}

	cerr[0] = '\0';
	if(catalog_load(&a->cat, a->root, cerr, (int)sizeof cerr) < 0){
		port_warn("p9academy: content catalog: %s", cerr[0] != '\0' ? cerr : "load failed");
		free(a);
		return 1;
	}

	missing = 0;
	perr[0] = '\0';
	rc = progress_load(&a->prog, a->state_path, &missing, perr, (int)sizeof perr);
	if(rc < 0){
		port_warn("p9academy: state warning: %s: %s (using empty progress)",
			a->state_path, perr[0] != '\0' ? perr : "unreadable");
		a->progress_unsaved = 1;
		app_set_status(a, StatusWarn, "State warning: %s (using empty progress)",
			perr[0] != '\0' ? perr : "unreadable");
	}else{
		installed = catalog_valid_lesson_count(&a->cat);
		done = progress_total_done(&a->cat, &a->prog);
		if(missing){
			app_set_status(a, StatusInfo,
				"%d lessons in %d %s - local content - progress will save to %s",
				installed, a->cat.ncourse, a->cat.ncourse == 1 ? "course" : "courses",
				a->state_path);
		}else{
			app_set_status(a, StatusInfo,
				"%d lessons in %d %s - local content - %d completed",
				installed, a->cat.ncourse, a->cat.ncourse == 1 ? "course" : "courses",
				done);
		}
	}

	ui_init_state(a);

	gfxerr[0] = '\0';
	if(gfx_init("P9 Academy", 1100, 720, gfxerr, (int)sizeof gfxerr) < 0){
		port_warn("p9academy: graphics: %s", gfxerr[0] != '\0' ? gfxerr : "initialization failed");
		lesson_free(&a->cur);
		free(a);
		return 1;
	}

	ui_run(a);

	if(a->progress_dirty || a->progress_unsaved){
		perr[0] = '\0';
		if(progress_save(&a->prog, a->state_path, perr, (int)sizeof perr) < 0){
			port_warn("p9academy: could not save progress to %s: %s",
				a->state_path, perr[0] != '\0' ? perr : "write failed");
			if(a->exit_code == 0)
				a->exit_code = 1;
		}else{
			a->progress_dirty = 0;
			a->progress_unsaved = 0;
		}
	}

	gfx_shutdown();
	rc = a->exit_code != 0 ? 1 : 0;
	lesson_free(&a->cur);
	free(a);
	return rc;
}
