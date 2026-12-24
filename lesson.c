/*
 * lesson.c - strict offline lesson parser, example source loader, and
 * catalog index loader.
 *
 * The grammar is intentionally small.  Every failure reports a 1-based
 * line number whenever the file was readable.  The same code runs on
 * 9front and Linux; p9readfile uses bio(2) through the native port layer
 * on 9front.
 */
#include "fns.h"

enum {
	HId = 0,
	HTitle,
	HCourse,
	HCourseTitle,
	HDifficulty,
	HEffort,
	HPrereq,
	HSummary,
	HCount
};

typedef struct Lines Lines;
struct Lines {
	char *buf;
	long len;
	long pos;
	int lineno;
	int err;
	int errline;
	char errmsg[P9_ERROR_MAX];
};

typedef struct LessonRef LessonRef;
struct LessonRef {
	char path[P9_PATH_MAX];
	char id[P9_ID_MAX];
};

static const char *headernames[HCount] = {
	"id", "title", "course", "course_title",
	"difficulty", "effort", "prereq", "summary"
};

static void
seterr(char *err, int errlen, const char *fmt, ...)
{
	va_list ap;

	if(err == nil || errlen <= 0)
		return;
	va_start(ap, fmt);
#ifdef PLAN9
	vsnprint(err, errlen, (char *)fmt, ap);
#else
	vsnprintf(err, errlen, fmt, ap);
#endif
	va_end(ap);
	err[errlen - 1] = '\0';
}

static char *
trim(char *s)
{
	char *e;

	while(*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')
		s++;
	e = s + strlen(s);
	while(e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n'))
		*--e = '\0';
	return s;
}

static int
copyfield(char *dst, int cap, const char *src)
{
	long n;

	n = (long)strlen(src);
	if(n >= cap)
		return -1;
	memcpy(dst, src, n + 1);
	return 0;
}

static char *
dupstr(const char *s)
{
	long n;
	char *p;

	n = (long)strlen(s);
	p = malloc((unsigned long)n + 1);
	if(p == nil)
		return nil;
	memcpy(p, s, n + 1);
	return p;
}

static int
valid_id(const char *s)
{
	int i, n;
	char c;

	n = (int)strlen(s);
	if(n <= 0 || n >= P9_ID_MAX)
		return 0;
	if(s[0] == '.' || s[n - 1] == '.')
		return 0;
	for(i = 0; i < n; i++){
		c = s[i];
		if(!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.'))
			return 0;
	}
	return 1;
}

static int
valid_difficulty(const char *s)
{
	return strcmp(s, "introductory") == 0 ||
		strcmp(s, "developing") == 0 ||
		strcmp(s, "intermediate") == 0 ||
		strcmp(s, "advanced") == 0 ||
		strcmp(s, "capstone") == 0;
}

static int
valid_exercise_type(const char *s)
{
	return strcmp(s, "check") == 0 ||
		strcmp(s, "edit") == 0 ||
		strcmp(s, "predict") == 0 ||
		strcmp(s, "trace") == 0 ||
		strcmp(s, "build") == 0 ||
		strcmp(s, "project") == 0;
}

static int
has_nonspace(const char *s)
{
	while(*s != '\0'){
		if(*s != ' ' && *s != '\t' && *s != '\r' && *s != '\n')
			return 1;
		s++;
	}
	return 0;
}

static void
lines_init(Lines *ls, char *buf, long len)
{
	memset(ls, 0, sizeof *ls);
	ls->buf = buf;
	ls->len = len;
}

static int
count_lines_to(const char *buf, long upto)
{
	long i;
	int n;

	n = 1;
	for(i = 0; i < upto; i++)
		if(buf[i] == '\n')
			n++;
	return n;
}

static int
lines_prepare(Lines *ls, char *err, int errlen, int *errline)
{
	char *nul;
	long off;
	int ln;

	nul = memchr(ls->buf, '\0', ls->len);
	if(nul != nil){
		off = nul - ls->buf;
		ln = count_lines_to(ls->buf, off);
		seterr(err, errlen, "NUL byte in text file");
		if(errline != nil)
			*errline = ln;
		return -1;
	}
	return 0;
}

/*
 * Return the next line with the newline (and an optional preceding CR)
 * removed.  Lines are validated for length and UTF-8.  On error, nil is
 * returned and ls->err is set; callers distinguish that from clean EOF.
 */
static char *
next_line(Lines *ls)
{
	char *start;
	long sp, end, n;

	if(ls->err || ls->pos >= ls->len)
		return nil;
	sp = ls->pos;
	start = ls->buf + sp;
	end = sp;
	while(end < ls->len && ls->buf[end] != '\n')
		end++;
	n = end - sp;
	if(end < ls->len){
		ls->buf[end] = '\0';
		ls->pos = end + 1;
	}else
		ls->pos = end;
	if(n > 0 && start[n - 1] == '\r'){
		start[n - 1] = '\0';
		n--;
	}
	ls->lineno++;
	if(n > P9_MAX_LINE){
		ls->err = 1;
		ls->errline = ls->lineno;
		seterr(ls->errmsg, (int)sizeof ls->errmsg, "line exceeds %d bytes", P9_MAX_LINE);
		return nil;
	}
	if(!p9valid_utf8(start, n)){
		ls->err = 1;
		ls->errline = ls->lineno;
		seterr(ls->errmsg, (int)sizeof ls->errmsg, "invalid UTF-8 text");
		return nil;
	}
	return start;
}

/* ------------------------------------------------------------------ */
/* Lesson model                                                        */

void
lesson_init(Lesson *l)
{
	memset(l, 0, sizeof *l);
}

static void
block_free(Block *b)
{
	int i;

	free(b->title);
	free(b->text);
	free(b->meta);
	free(b->path);
	free(b->src);
	if(b->items != nil){
		for(i = 0; i < b->nitems; i++)
			free(b->items[i]);
		free(b->items);
	}
	memset(b, 0, sizeof *b);
}

void
lesson_free(Lesson *l)
{
	int i;

	if(l == nil)
		return;
	if(l->blocks != nil){
		for(i = 0; i < l->nblocks; i++)
			block_free(&l->blocks[i]);
		free(l->blocks);
	}
	lesson_init(l);
}

static int
sb_add(char **buf, long *len, long *cap, const char *s)
{
	long sl, need, nc;
	char *nb;

	sl = (long)strlen(s);
	need = *len + sl + 2;
	if(need > *cap){
		nc = *cap > 0 ? *cap : 256;
		while(nc < need)
			nc *= 2;
		if(nc > P9_MAX_LESSON_BYTES + 2)
			return -1;
		nb = realloc(*buf, (unsigned long)nc);
		if(nb == nil)
			return -1;
		*buf = nb;
		*cap = nc;
	}
	if(*len > 0)
		(*buf)[(*len)++] = '\n';
	memcpy(*buf + *len, s, sl + 1);
	*len += sl;
	return 0;
}

static int
append_item(Block *b, char *line, char *err, int errlen, int *errline, int lineno)
{
	char *v, **ni;

	v = trim(line);
	if(*v == '\0')
		return 0;
	if((v[0] == '-' || v[0] == '*') && (v[1] == ' ' || v[1] == '\t')){
		v += 2;
		v = trim(v);
		if(*v == '\0')
			return 0;
	}
	if(b->nitems >= P9_MAX_ITEMS){
		seterr(err, errlen, "too many items in list block (limit %d)", P9_MAX_ITEMS);
		*errline = lineno;
		return -1;
	}
	ni = realloc(b->items, (unsigned long)(b->nitems + 1) * sizeof(char *));
	if(ni == nil){
		seterr(err, errlen, "out of memory");
		*errline = lineno;
		return -1;
	}
	b->items = ni;
	b->items[b->nitems] = dupstr(v);
	if(b->items[b->nitems] == nil){
		seterr(err, errlen, "out of memory");
		*errline = lineno;
		return -1;
	}
	b->nitems++;
	return 0;
}

static int
parse_kv(char *line, char **key, char **val)
{
	char *colon;

	colon = strchr(line, ':');
	if(colon == nil)
		return -1;
	*colon = '\0';
	*key = trim(line);
	*val = trim(colon + 1);
	if(**key == '\0' || **val == '\0')
		return -1;
	return 0;
}

static int
parse_lesson_header(Lesson *l, char *line, int lineno, int *seen, int *seenline,
	char *err, int errlen, int *errline)
{
	char *colon, *key, *val;
	int i, h;
	long n;

	colon = strchr(line, ':');
	if(colon == nil){
		seterr(err, errlen, "expected 'key: value' in lesson header");
		*errline = lineno;
		return -1;
	}
	*colon = '\0';
	key = trim(line);
	val = trim(colon + 1);
	if(*key == '\0'){
		seterr(err, errlen, "empty header key");
		*errline = lineno;
		return -1;
	}
	if(*val == '\0'){
		seterr(err, errlen, "empty value for header field '%s'", key);
		*errline = lineno;
		return -1;
	}
	h = -1;
	for(i = 0; i < HCount; i++){
		if(strcmp(key, headernames[i]) == 0){
			h = i;
			break;
		}
	}
	if(h < 0){
		seterr(err, errlen, "unknown lesson header field '%s'", key);
		*errline = lineno;
		return -1;
	}
	if(seen[h]){
		seterr(err, errlen, "duplicate header field '%s'", key);
		*errline = lineno;
		return -1;
	}
	seen[h] = 1;
	seenline[h] = lineno;
	n = (long)strlen(val);
	switch(h){
	case HId:
		if(!valid_id(val)){
			seterr(err, errlen, "invalid lesson id '%s'", val);
			*errline = lineno;
			return -1;
		}
		copyfield(l->id, (int)sizeof l->id, val);
		break;
	case HTitle:
		if(n >= (long)sizeof l->title){
			seterr(err, errlen, "title is too long");
			*errline = lineno;
			return -1;
		}
		copyfield(l->title, (int)sizeof l->title, val);
		break;
	case HCourse:
		if(!valid_id(val)){
			seterr(err, errlen, "invalid course id '%s'", val);
			*errline = lineno;
			return -1;
		}
		copyfield(l->course, (int)sizeof l->course, val);
		break;
	case HCourseTitle:
		if(n >= (long)sizeof l->course_title){
			seterr(err, errlen, "course_title is too long");
			*errline = lineno;
			return -1;
		}
		copyfield(l->course_title, (int)sizeof l->course_title, val);
		break;
	case HDifficulty:
		if(!valid_difficulty(val)){
			seterr(err, errlen, "unknown difficulty '%s'", val);
			*errline = lineno;
			return -1;
		}
		copyfield(l->difficulty, (int)sizeof l->difficulty, val);
		break;
	case HEffort:
		if(n >= (long)sizeof l->effort){
			seterr(err, errlen, "effort is too long");
			*errline = lineno;
			return -1;
		}
		copyfield(l->effort, (int)sizeof l->effort, val);
		break;
	case HPrereq:
		if(n >= (long)sizeof l->prereq){
			seterr(err, errlen, "prereq is too long");
			*errline = lineno;
			return -1;
		}
		copyfield(l->prereq, (int)sizeof l->prereq, val);
		break;
	case HSummary:
		if(n >= (long)sizeof l->summary){
			seterr(err, errlen, "summary is too long");
			*errline = lineno;
			return -1;
		}
		copyfield(l->summary, (int)sizeof l->summary, val);
		break;
	}
	return 0;
}

static int
parse_code_fields(Block *b, char *line, int lineno, int *seen, char *err, int errlen, int *errline)
{
	char *key, *val, *v;
	int which;

	if(parse_kv(line, &key, &val) < 0){
		seterr(err, errlen, "expected 'key: value' inside @code");
		*errline = lineno;
		return -1;
	}
	if(strcmp(key, "title") == 0)
		which = 0;
	else if(strcmp(key, "file") == 0)
		which = 1;
	else if(strcmp(key, "lang") == 0)
		which = 2;
	else if(strcmp(key, "desc") == 0)
		which = 3;
	else{
		seterr(err, errlen, "unknown @code field '%s'", key);
		*errline = lineno;
		return -1;
	}
	if(seen[which]){
		seterr(err, errlen, "duplicate @code field '%s'", key);
		*errline = lineno;
		return -1;
	}
	seen[which] = 1;
	v = dupstr(val);
	if(v == nil){
		seterr(err, errlen, "out of memory");
		*errline = lineno;
		return -1;
	}
	switch(which){
	case 0:
		b->title = v;
		break;
	case 1:
		if(!p9path_safe_relative(v) || strlen(v) >= P9_PATH_MAX){
			free(v);
			seterr(err, errlen, "example path must be a safe relative path");
			*errline = lineno;
			return -1;
		}
		b->path = v;
		break;
	case 2:
		b->meta = v;
		break;
	case 3:
		b->text = v;
		break;
	}
	return 0;
}

static int
parse_exercise_fields(Block *b, char *line, int lineno, int *seen, char *err, int errlen, int *errline)
{
	char *key, *val, *v;
	int which;

	if(parse_kv(line, &key, &val) < 0){
		seterr(err, errlen, "expected 'key: value' inside @exercise");
		*errline = lineno;
		return -1;
	}
	if(strcmp(key, "type") == 0)
		which = 0;
	else if(strcmp(key, "title") == 0)
		which = 1;
	else if(strcmp(key, "text") == 0)
		which = 2;
	else{
		seterr(err, errlen, "unknown @exercise field '%s'", key);
		*errline = lineno;
		return -1;
	}
	if(seen[which]){
		seterr(err, errlen, "duplicate @exercise field '%s'", key);
		*errline = lineno;
		return -1;
	}
	seen[which] = 1;
	v = dupstr(val);
	if(v == nil){
		seterr(err, errlen, "out of memory");
		*errline = lineno;
		return -1;
	}
	switch(which){
	case 0:
		if(!valid_exercise_type(v)){
			free(v);
			seterr(err, errlen, "unknown exercise type (use check, edit, predict, trace, build, or project)");
			*errline = lineno;
			return -1;
		}
		b->meta = v;
		break;
	case 1:
		b->title = v;
		break;
	case 2:
		b->text = v;
		break;
	}
	return 0;
}

static int
append_block(Lesson *l, Block *b, char *err, int errlen, int *errline, int lineno)
{
	Block *nb;
	int nc;

	if(l->nblocks >= P9_MAX_BLOCKS){
		seterr(err, errlen, "too many blocks (limit %d)", P9_MAX_BLOCKS);
		*errline = lineno;
		return -1;
	}
	if(l->nblocks == l->ncapacity){
		nc = l->ncapacity > 0 ? l->ncapacity * 2 : 16;
		if(nc > P9_MAX_BLOCKS)
			nc = P9_MAX_BLOCKS;
		nb = realloc(l->blocks, (unsigned long)nc * sizeof(Block));
		if(nb == nil){
			seterr(err, errlen, "out of memory");
			*errline = lineno;
			return -1;
		}
		l->blocks = nb;
		l->ncapacity = nc;
	}
	l->blocks[l->nblocks++] = *b;
	memset(b, 0, sizeof *b);
	return 0;
}

/*
 * Parse one lesson file.  fullpath is opened; display_path is diagnostic
 * only.  When expected_id is non-nil the header id must match it.
 * lesson_load_examples is separate so a missing sample never hides the
 * rest of a readable lesson.
 */
int
lesson_load(const char *fullpath, const char *display_path,
	const char *expected_id, const char *root, Lesson *out,
	char *err, int errlen, int *errline)
{
	char *buf, *line, *first, *d, *arg, *sp;
	char *textbuf;
	long len, textlen, textcap;
	int seen[HCount], seenline[HCount], h, i, havefirst, firstline;
	int blockline, lineno, flags, typ, rc;
	Block b;
	int cseen[4], eseen[3];
	Lines ls;

	(void)root;
	lesson_init(out);
	if(err != nil && errlen > 0)
		err[0] = '\0';
	if(errline != nil)
		*errline = 0;
	buf = p9readfile(fullpath, P9_MAX_LESSON_BYTES, &len);
	if(buf == nil){
		seterr(err, errlen, "%s", port_errstr());
		return -1;
	}
	lines_init(&ls, buf, len);
	if(lines_prepare(&ls, err, errlen, errline) < 0)
		goto fail;
	if(len == 0){
		seterr(err, errlen, "empty lesson file");
		if(errline != nil)
			*errline = 1;
		goto fail;
	}
	line = next_line(&ls);
	if(line == nil){
		if(ls.err){
			seterr(err, errlen, "%s", ls.errmsg);
			if(errline != nil)
				*errline = ls.errline;
		}else{
			seterr(err, errlen, "empty lesson file");
			if(errline != nil)
				*errline = 1;
		}
		goto fail;
	}
	if(strcmp(line, "P9ACADEMY LESSON 1") != 0){
		seterr(err, errlen, "expected 'P9ACADEMY LESSON 1' on line 1");
		if(errline != nil)
			*errline = 1;
		goto fail;
	}

	memset(seen, 0, sizeof seen);
	memset(seenline, 0, sizeof seenline);
	havefirst = 0;
	first = nil;
	firstline = 0;
	for(;;){
		line = next_line(&ls);
		if(line == nil){
			if(ls.err){
				seterr(err, errlen, "%s", ls.errmsg);
				if(errline != nil)
					*errline = ls.errline;
				goto fail;
			}
			break;
		}
		if(line[0] == '\0')
			continue;
		if(line[0] == '@'){
			havefirst = 1;
			first = line;
			firstline = ls.lineno;
			break;
		}
		if(parse_lesson_header(out, line, ls.lineno, seen, seenline, err, errlen, errline) < 0)
			goto fail;
	}
	for(h = 0; h < HCount; h++){
		if(!seen[h]){
			seterr(err, errlen, "missing required header field '%s'", headernames[h]);
			if(errline != nil)
				*errline = ls.lineno > 0 ? ls.lineno : 1;
			goto fail;
		}
	}
	if(expected_id != nil && strcmp(out->id, expected_id) != 0){
		seterr(err, errlen, "lesson id '%s' does not match index id '%s'",
			out->id, expected_id);
		if(errline != nil)
			*errline = seenline[HId];
		goto fail;
	}
	if(!havefirst){
		seterr(err, errlen, "lesson has no body blocks");
		if(errline != nil)
			*errline = ls.lineno > 0 ? ls.lineno : 1;
		goto fail;
	}

	flags = 0;
	line = first;
	blockline = firstline;
	for(;;){
		if(line[0] != '@'){
			seterr(err, errlen, "text outside a block (expected @directive)");
			if(errline != nil)
				*errline = blockline;
			goto fail;
		}
		memset(&b, 0, sizeof b);
		textbuf = nil;
		textlen = 0;
		textcap = 0;
		d = line + 1;
		sp = d;
		while(*sp != '\0' && *sp != ' ' && *sp != '\t')
			sp++;
		arg = "";
		if(*sp != '\0'){
			*sp = '\0';
			arg = trim(sp + 1);
		}
		typ = 0;
		if(strcmp(d, "section") == 0)
			typ = BlockSection;
		else if(strcmp(d, "note") == 0)
			typ = BlockNote;
		else if(strcmp(d, "warning") == 0)
			typ = BlockWarning;
		else if(strcmp(d, "objectives") == 0)
			typ = BlockObjectives;
		else if(strcmp(d, "outcomes") == 0)
			typ = BlockOutcomes;
		else if(strcmp(d, "references") == 0)
			typ = BlockReferences;
		else if(strcmp(d, "code") == 0)
			typ = BlockCode;
		else if(strcmp(d, "exercise") == 0)
			typ = BlockExercise;
		if(typ == 0){
			seterr(err, errlen, "unknown block directive '@%s'", d);
			if(errline != nil)
				*errline = blockline;
			goto fail;
		}
		if(typ == BlockSection){
			if(*arg == '\0'){
				seterr(err, errlen, "@section requires a title");
				if(errline != nil)
					*errline = blockline;
				goto fail;
			}
			b.title = dupstr(arg);
			if(b.title == nil){
				seterr(err, errlen, "out of memory");
				if(errline != nil)
					*errline = blockline;
				goto fail;
			}
		}else if(*arg != '\0'){
			seterr(err, errlen, "unexpected text after @%s", d);
			if(errline != nil)
				*errline = blockline;
			goto fail;
		}
		b.type = typ;
		memset(cseen, 0, sizeof cseen);
		memset(eseen, 0, sizeof eseen);
		for(;;){
			line = next_line(&ls);
			if(line == nil){
				if(ls.err){
					seterr(err, errlen, "%s", ls.errmsg);
					if(errline != nil)
						*errline = ls.errline;
				}else{
					seterr(err, errlen, "unterminated @%s block (missing @end; opened at line %d)",
						d, blockline);
					if(errline != nil)
						*errline = blockline;
				}
				block_free(&b);
				free(textbuf);
				goto fail;
			}
			lineno = ls.lineno;
			if(strcmp(line, "@end") == 0)
				break;
			rc = 0;
			switch(typ){
			case BlockSection:
			case BlockNote:
			case BlockWarning:
				if(sb_add(&textbuf, &textlen, &textcap, line) < 0){
					seterr(err, errlen, "out of memory");
					rc = -1;
				}
				break;
			case BlockObjectives:
			case BlockOutcomes:
			case BlockReferences:
				rc = append_item(&b, line, err, errlen, errline, lineno);
				break;
			case BlockCode:
				if(*line == '\0')
					break;
				rc = parse_code_fields(&b, line, lineno, cseen, err, errlen, errline);
				break;
			case BlockExercise:
				if(*line == '\0')
					break;
				rc = parse_exercise_fields(&b, line, lineno, eseen, err, errlen, errline);
				break;
			}
			if(rc < 0){
				block_free(&b);
				free(textbuf);
				goto fail;
			}
		}
		switch(typ){
		case BlockSection:
		case BlockNote:
		case BlockWarning:
			if(textbuf == nil || !has_nonspace(textbuf)){
				seterr(err, errlen, "empty @%s block", d);
				if(errline != nil)
					*errline = blockline;
				block_free(&b);
				free(textbuf);
				goto fail;
			}
			b.text = textbuf;
			textbuf = nil;
			break;
		case BlockObjectives:
		case BlockOutcomes:
		case BlockReferences:
			if(b.nitems == 0){
				seterr(err, errlen, "empty @%s block", d);
				if(errline != nil)
					*errline = blockline;
				block_free(&b);
				free(textbuf);
				goto fail;
			}
			break;
		case BlockCode:
			for(i = 0; i < 4; i++){
				if(!cseen[i]){
					seterr(err, errlen, "@code requires title, file, lang, and desc");
					if(errline != nil)
						*errline = blockline;
					block_free(&b);
					free(textbuf);
					goto fail;
				}
			}
			break;
		case BlockExercise:
			for(i = 0; i < 3; i++){
				if(!eseen[i]){
					seterr(err, errlen, "@exercise requires type, title, and text");
					if(errline != nil)
						*errline = blockline;
					block_free(&b);
					free(textbuf);
					goto fail;
				}
			}
			break;
		}
		if(typ == BlockObjectives)
			flags |= 1;
		else if(typ == BlockOutcomes)
			flags |= 2;
		else if(typ == BlockExercise)
			flags |= 4;
		else if(typ == BlockReferences)
			flags |= 8;
		if(append_block(out, &b, err, errlen, errline, blockline) < 0){
			block_free(&b);
			free(textbuf);
			goto fail;
		}
		free(textbuf);
		textbuf = nil;

		line = next_line(&ls);
		while(line != nil && line[0] == '\0')
			line = next_line(&ls);
		if(line == nil){
			if(ls.err){
				seterr(err, errlen, "%s", ls.errmsg);
				if(errline != nil)
					*errline = ls.errline;
				goto fail;
			}
			break;
		}
		if(line[0] != '@'){
			seterr(err, errlen, "text outside a block (expected @directive)");
			if(errline != nil)
				*errline = ls.lineno;
			goto fail;
		}
		blockline = ls.lineno;
	}
	if((flags & 1) == 0){
		seterr(err, errlen, "lesson is missing an @objectives block");
		if(errline != nil)
			*errline = ls.lineno > 0 ? ls.lineno : 1;
		goto fail;
	}
	if((flags & 2) == 0){
		seterr(err, errlen, "lesson is missing an @outcomes block");
		if(errline != nil)
			*errline = ls.lineno > 0 ? ls.lineno : 1;
		goto fail;
	}
	if((flags & 4) == 0){
		seterr(err, errlen, "lesson is missing an @exercise block");
		if(errline != nil)
			*errline = ls.lineno > 0 ? ls.lineno : 1;
		goto fail;
	}
	if((flags & 8) == 0){
		seterr(err, errlen, "lesson is missing a @references block");
		if(errline != nil)
			*errline = ls.lineno > 0 ? ls.lineno : 1;
		goto fail;
	}
	(void)display_path;
	free(buf);
	return 0;

fail:
	lesson_free(out);
	free(buf);
	return -1;
}

int
lesson_load_examples(Lesson *l, const char *root)
{
	int i, fails;
	long n;
	char *full, *src;
	Block *b;

	fails = 0;
	for(i = 0; i < l->nblocks; i++){
		b = &l->blocks[i];
		if(b->type != BlockCode)
			continue;
		free(b->src);
		b->src = nil;
		b->srclen = 0;
		b->srcloaded = 0;
		b->srcerr = 0;
		b->srcerrmsg[0] = '\0';
		if(b->path == nil)
			continue;
		full = p9path_join(root, b->path);
		if(full == nil){
			b->srcerr = 1;
			seterr(b->srcerrmsg, (int)sizeof b->srcerrmsg, "out of memory");
			fails++;
			continue;
		}
		src = p9readfile(full, P9_MAX_SOURCE_BYTES, &n);
		free(full);
		if(src == nil){
			b->srcerr = 1;
			seterr(b->srcerrmsg, (int)sizeof b->srcerrmsg, "%s", port_errstr());
			fails++;
			continue;
		}
		if(memchr(src, '\0', n) != nil){
			b->srcerr = 1;
			seterr(b->srcerrmsg, (int)sizeof b->srcerrmsg,
				"%s: source contains a NUL byte", b->path);
			free(src);
			fails++;
			continue;
		}
		if(!p9valid_utf8(src, n)){
			b->srcerr = 1;
			seterr(b->srcerrmsg, (int)sizeof b->srcerrmsg,
				"%s: source is not valid UTF-8", b->path);
			free(src);
			fails++;
			continue;
		}
		b->src = src;
		b->srclen = n;
		b->srcloaded = 1;
	}
	return fails == 0 ? 0 : -1;
}

/* ------------------------------------------------------------------ */
/* Catalog index                                                       */

void
catalog_init(Catalog *cat)
{
	memset(cat, 0, sizeof *cat);
}

int
catalog_course_index(const Catalog *cat, const char *id)
{
	int i;

	if(id == nil)
		return -1;
	for(i = 0; i < cat->ncourse; i++)
		if(strcmp(cat->courses[i].id, id) == 0)
			return i;
	return -1;
}

int
catalog_lesson_index(const Catalog *cat, const char *id)
{
	int i;

	if(id == nil)
		return -1;
	for(i = 0; i < cat->nlesson; i++)
		if(strcmp(cat->lessons[i].id, id) == 0)
			return i;
	return -1;
}

int
catalog_lesson_index_in_course(const Catalog *cat, int course_idx, const char *id)
{
	int i, li;
	const Course *c;

	if(id == nil || course_idx < 0 || course_idx >= cat->ncourse)
		return -1;
	c = &cat->courses[course_idx];
	for(i = 0; i < c->nlesson; i++){
		li = c->first_lesson + i;
		if(li >= 0 && li < cat->nlesson && strcmp(cat->lessons[li].id, id) == 0)
			return li;
	}
	return -1;
}

int
catalog_valid_lesson_count(const Catalog *cat)
{
	int i, n;

	n = 0;
	for(i = 0; i < cat->nlesson; i++)
		if(cat->lessons[i].valid)
			n++;
	return n;
}

static int
parse_ref(char *val, LessonRef *ref, char *err, int errlen, int *errline, int lineno)
{
	char *p, *start;
	long n;

	p = val;
	while(*p == ' ' || *p == '\t')
		p++;
	start = p;
	while(*p != '\0' && *p != ' ' && *p != '\t')
		p++;
	n = p - start;
	if(n <= 0 || n >= (long)sizeof ref->path){
		seterr(err, errlen, "lesson reference needs a safe path and an id");
		*errline = lineno;
		return -1;
	}
	memcpy(ref->path, start, n);
	ref->path[n] = '\0';
	if(!p9path_safe_relative(ref->path)){
		seterr(err, errlen, "unsafe lesson path '%s'", ref->path);
		*errline = lineno;
		return -1;
	}
	if(*p == '\0'){
		seterr(err, errlen, "lesson reference needs an id after the path");
		*errline = lineno;
		return -1;
	}
	while(*p == ' ' || *p == '\t')
		p++;
	start = p;
	while(*p != '\0' && *p != ' ' && *p != '\t')
		p++;
	n = p - start;
	if(n <= 0 || n >= (long)sizeof ref->id){
		seterr(err, errlen, "invalid lesson id in reference");
		*errline = lineno;
		return -1;
	}
	memcpy(ref->id, start, n);
	ref->id[n] = '\0';
	if(!valid_id(ref->id)){
		seterr(err, errlen, "invalid lesson id '%s' in reference", ref->id);
		*errline = lineno;
		return -1;
	}
	while(*p == ' ' || *p == '\t')
		p++;
	if(*p != '\0'){
		seterr(err, errlen, "unexpected text after lesson reference id");
		*errline = lineno;
		return -1;
	}
	return 0;
}

static int
parse_course_block(Catalog *cat, Lines *ls, const char *root, int startline,
	char *err, int errlen, int *errline)
{
	char cid[P9_ID_MAX], ctitle[P9_TITLE_MAX], csummary[P9_SUMMARY_MAX], cmeta[P9_TITLE_MAX];
	int haveid, havetitle, havesummary, havemeta;
	LessonRef refs[P9_MAX_LESSONS];
	int nref, closed, i, j, ci, li, rc, lerrline;
	char *line, *colon, *key, *val, *full, *relpath;
	Course c;
	Lesson tmpl;
	LessonMeta *m;
	char lerr[P9_ERROR_MAX];

	memset(cid, 0, sizeof cid);
	memset(ctitle, 0, sizeof ctitle);
	memset(csummary, 0, sizeof csummary);
	memset(cmeta, 0, sizeof cmeta);
	memset(refs, 0, sizeof refs);
	haveid = havetitle = havesummary = havemeta = 0;
	nref = 0;
	closed = 0;
	while((line = next_line(ls)) != nil){
		if(line[0] == '\0')
			continue;
		if(strcmp(line, "@end") == 0){
			closed = 1;
			break;
		}
		colon = strchr(line, ':');
		if(colon == nil){
			seterr(err, errlen, "expected 'key: value' or @end in @course");
			*errline = ls->lineno;
			return -1;
		}
		*colon = '\0';
		key = trim(line);
		val = trim(colon + 1);
		if(*key == '\0' || *val == '\0'){
			seterr(err, errlen, "empty key or value in @course");
			*errline = ls->lineno;
			return -1;
		}
		if(strcmp(key, "id") == 0){
			if(haveid){
				seterr(err, errlen, "duplicate @course field 'id'");
				*errline = ls->lineno;
				return -1;
			}
			if(!valid_id(val)){
				seterr(err, errlen, "invalid course id '%s'", val);
				*errline = ls->lineno;
				return -1;
			}
			if(catalog_course_index(cat, val) >= 0){
				seterr(err, errlen, "duplicate course id '%s'", val);
				*errline = ls->lineno;
				return -1;
			}
			copyfield(cid, (int)sizeof cid, val);
			haveid = 1;
		}else if(strcmp(key, "title") == 0){
			if(havetitle){
				seterr(err, errlen, "duplicate @course field 'title'");
				*errline = ls->lineno;
				return -1;
			}
			if(strlen(val) >= sizeof ctitle){
				seterr(err, errlen, "course title is too long");
				*errline = ls->lineno;
				return -1;
			}
			copyfield(ctitle, (int)sizeof ctitle, val);
			havetitle = 1;
		}else if(strcmp(key, "summary") == 0){
			if(havesummary){
				seterr(err, errlen, "duplicate @course field 'summary'");
				*errline = ls->lineno;
				return -1;
			}
			if(strlen(val) >= sizeof csummary){
				seterr(err, errlen, "course summary is too long");
				*errline = ls->lineno;
				return -1;
			}
			copyfield(csummary, (int)sizeof csummary, val);
			havesummary = 1;
		}else if(strcmp(key, "meta") == 0){
			if(havemeta){
				seterr(err, errlen, "duplicate @course field 'meta'");
				*errline = ls->lineno;
				return -1;
			}
			if(strlen(val) >= sizeof cmeta){
				seterr(err, errlen, "course meta is too long");
				*errline = ls->lineno;
				return -1;
			}
			copyfield(cmeta, (int)sizeof cmeta, val);
			havemeta = 1;
		}else if(strcmp(key, "lesson") == 0){
			if(nref >= P9_MAX_LESSONS){
				seterr(err, errlen, "too many lessons in course (limit %d)", P9_MAX_LESSONS);
				*errline = ls->lineno;
				return -1;
			}
			if(parse_ref(val, &refs[nref], err, errlen, errline, ls->lineno) < 0)
				return -1;
			for(i = 0; i < nref; i++){
				if(strcmp(refs[i].id, refs[nref].id) == 0){
					seterr(err, errlen, "duplicate lesson id '%s'", refs[nref].id);
					*errline = ls->lineno;
					return -1;
				}
			}
			if(catalog_lesson_index(cat, refs[nref].id) >= 0){
				seterr(err, errlen, "duplicate lesson id '%s'", refs[nref].id);
				*errline = ls->lineno;
				return -1;
			}
			nref++;
		}else{
			seterr(err, errlen, "unknown @course field '%s'", key);
			*errline = ls->lineno;
			return -1;
		}
	}
	if(line == nil && ls->err){
		seterr(err, errlen, "%s", ls->errmsg);
		*errline = ls->errline;
		return -1;
	}
	if(!closed){
		seterr(err, errlen, "unterminated @course block (missing @end; opened at line %d)", startline);
		*errline = startline;
		return -1;
	}
	if(!haveid || !havetitle || !havesummary || !havemeta){
		seterr(err, errlen, "@course requires id, title, summary, and meta");
		*errline = ls->lineno;
		return -1;
	}
	if(nref == 0){
		seterr(err, errlen, "course '%s' has no lessons", cid);
		*errline = ls->lineno;
		return -1;
	}
	if(cat->ncourse >= P9_MAX_COURSES){
		seterr(err, errlen, "too many courses (limit %d)", P9_MAX_COURSES);
		*errline = ls->lineno;
		return -1;
	}
	if(cat->nlesson + nref > P9_MAX_LESSONS){
		seterr(err, errlen, "too many lessons (limit %d)", P9_MAX_LESSONS);
		*errline = ls->lineno;
		return -1;
	}
	ci = cat->ncourse;
	memset(&c, 0, sizeof c);
	copyfield(c.id, (int)sizeof c.id, cid);
	copyfield(c.title, (int)sizeof c.title, ctitle);
	copyfield(c.summary, (int)sizeof c.summary, csummary);
	copyfield(c.meta, (int)sizeof c.meta, cmeta);
	c.first_lesson = cat->nlesson;
	c.nlesson = nref;
	cat->courses[ci] = c;
	cat->ncourse++;
	for(j = 0; j < nref; j++){
		relpath = nil;
		relpath = smprint("lessons/%s", refs[j].path);
		full = nil;
		if(relpath != nil)
			full = p9path_join(root, relpath);
		lesson_init(&tmpl);
		lerr[0] = '\0';
		lerrline = 0;
		rc = -1;
		if(relpath == nil || full == nil || strlen(relpath) >= P9_PATH_MAX){
			seterr(lerr, (int)sizeof lerr, "out of memory or path too long");
			lerrline = 0;
		}else{
			rc = lesson_load(full, relpath, refs[j].id, root, &tmpl, lerr, (int)sizeof lerr, &lerrline);
		}
		li = cat->nlesson++;
		m = &cat->lessons[li];
		memset(m, 0, sizeof *m);
		copyfield(m->id, (int)sizeof m->id, refs[j].id);
		copyfield(m->course, (int)sizeof m->course, c.id);
		if(relpath != nil && strlen(relpath) < sizeof m->path)
			copyfield(m->path, (int)sizeof m->path, relpath);
		m->course_idx = ci;
		m->order = j;
		if(rc == 0){
			if(strlen(tmpl.title) >= sizeof m->title) copyfield(m->title, (int)sizeof m->title, refs[j].id);
			else copyfield(m->title, (int)sizeof m->title, tmpl.title);
			copyfield(m->difficulty, (int)sizeof m->difficulty, tmpl.difficulty);
			copyfield(m->effort, (int)sizeof m->effort, tmpl.effort);
			copyfield(m->prereq, (int)sizeof m->prereq, tmpl.prereq);
			copyfield(m->summary, (int)sizeof m->summary, tmpl.summary);
			m->valid = 1;
			if(strcmp(tmpl.course, c.id) != 0){
				m->valid = 0;
				seterr(m->error, (int)sizeof m->error,
					"lesson course '%s' does not match index course '%s'",
					tmpl.course, c.id);
				m->error_line = 0;
			}else if(strcmp(tmpl.course_title, c.title) != 0){
				m->valid = 0;
				seterr(m->error, (int)sizeof m->error,
					"course_title does not match index course title");
				m->error_line = 0;
			}
			lesson_free(&tmpl);
		}else{
			m->valid = 0;
			copyfield(m->title, (int)sizeof m->title, refs[j].id);
			copyfield(m->difficulty, (int)sizeof m->difficulty, "unknown");
			copyfield(m->effort, (int)sizeof m->effort, "");
			copyfield(m->prereq, (int)sizeof m->prereq, "none");
			copyfield(m->summary, (int)sizeof m->summary,
				"Lesson content could not be parsed. Open this lesson to see the diagnostic.");
			seterr(m->error, (int)sizeof m->error, "%s", lerr);
			m->error_line = lerrline;
			lesson_free(&tmpl);
		}
		free(relpath);
		free(full);
	}
	return 0;
}

static int
validate_prereqs(Catalog *cat)
{
	int i;
	char buf[P9_PREREQ_MAX];
	char *p, *comma, *tok;
	LessonMeta *m;

	for(i = 0; i < cat->nlesson; i++){
		m = &cat->lessons[i];
		if(!m->valid)
			continue;
		if(m->prereq[0] == '\0' || strcmp(m->prereq, "none") == 0)
			continue;
		if(strlen(m->prereq) >= sizeof buf){
			m->valid = 0;
			seterr(m->error, (int)sizeof m->error, "prerequisite list is too long");
			m->error_line = 0;
			continue;
		}
		copyfield(buf, (int)sizeof buf, m->prereq);
		p = buf;
		for(;;){
			comma = strchr(p, ',');
			if(comma != nil)
				*comma = '\0';
			tok = trim(p);
			if(*tok == '\0' || !valid_id(tok)){
				m->valid = 0;
				seterr(m->error, (int)sizeof m->error,
					"invalid prerequisite '%s'", *tok ? tok : "(empty)");
				m->error_line = 0;
				break;
			}
			if(catalog_lesson_index(cat, tok) < 0){
				m->valid = 0;
				seterr(m->error, (int)sizeof m->error,
					"unknown prerequisite '%s'", tok);
				m->error_line = 0;
				break;
			}
			if(comma == nil)
				break;
			p = comma + 1;
		}
	}
	return 0;
}

int
catalog_load(Catalog *cat, const char *root, char *err, int errlen)
{
	char *indexpath, *buf, *line;
	char emsg[P9_ERROR_MAX];
	long len;
	int eline, rc, startline;
	Lines ls;

	catalog_init(cat);
	if(err != nil && errlen > 0)
		err[0] = '\0';
	indexpath = p9path_join(root, "lessons/index");
	if(indexpath == nil){
		seterr(err, errlen, "out of memory locating lessons/index");
		return -1;
	}
	buf = p9readfile(indexpath, P9_MAX_LESSON_BYTES, &len);
	if(buf == nil){
		seterr(err, errlen, "%s", port_errstr());
		free(indexpath);
		return -1;
	}
	lines_init(&ls, buf, len);
	if(lines_prepare(&ls, emsg, (int)sizeof emsg, &eline) < 0){
		seterr(err, errlen, "%s:%d: %s", indexpath, eline, emsg);
		goto fail;
	}
	line = next_line(&ls);
	if(line == nil){
		if(ls.err)
			seterr(err, errlen, "%s:%d: %s", indexpath, ls.errline, ls.errmsg);
		else
			seterr(err, errlen, "%s:1: empty catalog index", indexpath);
		goto fail;
	}
	if(strcmp(line, "P9ACADEMY INDEX 1") != 0){
		seterr(err, errlen, "%s:1: expected 'P9ACADEMY INDEX 1'", indexpath);
		goto fail;
	}
	for(;;){
		line = next_line(&ls);
		if(line == nil){
			if(ls.err){
				seterr(err, errlen, "%s:%d: %s", indexpath, ls.errline, ls.errmsg);
				goto fail;
			}
			break;
		}
		if(line[0] == '\0')
			continue;
		if(strcmp(line, "@course") != 0){
			seterr(err, errlen, "%s:%d: expected @course", indexpath, ls.lineno);
			goto fail;
		}
		startline = ls.lineno;
		eline = 0;
		rc = parse_course_block(cat, &ls, root, startline, emsg, (int)sizeof emsg, &eline);
		if(rc < 0){
			if(eline <= 0)
				eline = startline;
			seterr(err, errlen, "%s:%d: %s", indexpath, eline, emsg);
			goto fail;
		}
	}
	(void)validate_prereqs(cat);
	free(buf);
	free(indexpath);
	return 0;

fail:
	free(buf);
	free(indexpath);
	catalog_init(cat);
	return -1;
}
