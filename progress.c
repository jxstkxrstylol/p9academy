/*
 * progress.c - local completion state in $home/lib/p9academy/p9academy.state.
 *
 * File grammar (UTF-8, newline terminated):
 *   P9ACADEMY STATE 1
 *   last <lesson-id>
 *   done <lesson-id>
 *   solved <exercise-id>
 *   day <utc-day-number>
 *
 * Unknown IDs are retained on save so temporarily removed content does
 * not erase a learner's completion history.  Every write error is
 * reported to the caller; no failure is silently treated as saved.
 */
#include "fns.h"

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

static int
valid_id(const char *s)
{
	int i, n;
	char c;

	if(s == nil)
		return 0;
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

void
progress_init(Progress *p)
{
	memset(p, 0, sizeof *p);
}

int
progress_is_done(const Progress *p, const char *id)
{
	int i;

	if(id == nil)
		return 0;
	for(i = 0; i < p->ndone; i++)
		if(strcmp(p->done[i], id) == 0)
			return 1;
	return 0;
}

int
progress_is_solved(const Progress *p, const char *id)
{
	int i;

	if(id == nil)
		return 0;
	for(i = 0; i < p->nsolved; i++)
		if(strcmp(p->solved[i], id) == 0)
			return 1;
	return 0;
}

int
progress_toggle_solved(Progress *p, const char *id)
{
	int i, j;

	if(!valid_id(id)){
		port_seterr("invalid exercise id");
		return -1;
	}
	for(i = 0; i < p->nsolved; i++){
		if(strcmp(p->solved[i], id) == 0){
			for(j = i + 1; j < p->nsolved; j++)
				memcpy(p->solved[j - 1], p->solved[j], P9_ID_MAX);
			p->nsolved--;
			return 0;
		}
	}
	if(p->nsolved >= P9_MAX_SOLVED){
		port_seterr("too many solved exercises in state");
		return -1;
	}
	memcpy(p->solved[p->nsolved], id, strlen(id) + 1);
	p->nsolved++;
	return 1;
}

int
progress_total_solved(const Progress *p)
{
	return p->nsolved;
}

int
progress_touch_day(Progress *p, long day)
{
	int i, j;

	if(day <= 0)
		return 0;
	for(i = 0; i < p->ndays; i++){
		if(p->days[i] == day)
			return 0;
		if(p->days[i] > day)
			break;
	}
	if(p->ndays >= P9_MAX_DAYS){
		for(j = 1; j < P9_MAX_DAYS; j++)
			p->days[j - 1] = p->days[j];
		p->ndays = P9_MAX_DAYS - 1;
		i = p->ndays;
		while(i > 0 && p->days[i - 1] > day)
			i--;
	}
	for(j = p->ndays; j > i; j--)
		p->days[j] = p->days[j - 1];
	p->days[i] = day;
	p->ndays++;
	return 1;
}

int
progress_active_days(const Progress *p)
{
	return p->ndays;
}

int
progress_streak(const Progress *p, long today)
{
	int i, streak;

	if(today <= 0 || p->ndays <= 0)
		return 0;
	i = p->ndays - 1;
	while(i >= 0 && p->days[i] > today)
		i--;
	if(i < 0)
		return 0;
	if(today - p->days[i] > 1)
		return 0;
	streak = 1;
	i--;
	while(i >= 0 && p->days[i + 1] - p->days[i] == 1){
		streak++;
		i--;
	}
	return streak;
}

int
progress_toggle(Progress *p, const char *id)
{
	int i, j;

	if(!valid_id(id)){
		port_seterr("invalid lesson id");
		return -1;
	}
	for(i = 0; i < p->ndone; i++){
		if(strcmp(p->done[i], id) == 0){
			for(j = i + 1; j < p->ndone; j++)
				memcpy(p->done[j - 1], p->done[j], P9_ID_MAX);
			p->ndone--;
			return 0;
		}
	}
	if(p->ndone >= P9_MAX_DONE){
		port_seterr("too many completed lessons in state");
		return -1;
	}
	memcpy(p->done[p->ndone], id, strlen(id) + 1);
	p->ndone++;
	return 1;
}

void
progress_set_last(Progress *p, const char *id)
{
	if(id == nil || !valid_id(id))
		return;
	memcpy(p->last, id, strlen(id) + 1);
}

int
progress_load(Progress *p, const char *path, int *missing, char *err, int errlen)
{
	PFile *f;
	char *line;
	long len;
	int lineno, header, havelast;
	int rc;

	progress_init(p);
	if(missing != nil)
		*missing = 0;
	if(err != nil && errlen > 0)
		err[0] = '\0';
	if(!p9exists(path)){
		if(missing != nil)
			*missing = 1;
		return 0;
	}
	f = pfopen_read(path);
	if(f == nil){
		seterr(err, errlen, "%s", port_errstr());
		return -1;
	}
	header = 0;
	havelast = 0;
	lineno = 0;
	rc = 0;
	for(;;){
		line = pfreadline(f, &len);
		if(line == nil)
			break;
		lineno++;
		if(len > P9_MAX_LINE){
			seterr(err, errlen, "line %d exceeds %d bytes", lineno, P9_MAX_LINE);
			free(line);
			rc = -1;
			break;
		}
		if(memchr(line, '\0', len) != nil){
			seterr(err, errlen, "line %d: NUL byte in state file", lineno);
			free(line);
			rc = -1;
			break;
		}
		if(line[0] == '\0'){
			free(line);
			continue;
		}
		if(!header){
			if(strcmp(line, "P9ACADEMY STATE 1") != 0){
				seterr(err, errlen, "line %d: expected 'P9ACADEMY STATE 1'", lineno);
				free(line);
				rc = -1;
				break;
			}
			header = 1;
			free(line);
			continue;
		}
		if(strncmp(line, "last ", 5) == 0){
			if(havelast){
				seterr(err, errlen, "line %d: duplicate last record", lineno);
				free(line);
				rc = -1;
				break;
			}
			if(!valid_id(line + 5)){
				seterr(err, errlen, "line %d: invalid lesson id in last record", lineno);
				free(line);
				rc = -1;
				break;
			}
			memcpy(p->last, line + 5, strlen(line + 5) + 1);
			havelast = 1;
		}else if(strncmp(line, "done ", 5) == 0){
			if(!valid_id(line + 5)){
				seterr(err, errlen, "line %d: invalid lesson id in done record", lineno);
				free(line);
				rc = -1;
				break;
			}
			if(progress_is_done(p, line + 5)){
				seterr(err, errlen, "line %d: duplicate done record", lineno);
				free(line);
				rc = -1;
				break;
			}
			if(p->ndone >= P9_MAX_DONE){
				seterr(err, errlen, "line %d: too many done records (limit %d)",
					lineno, P9_MAX_DONE);
				free(line);
				rc = -1;
				break;
			}
			memcpy(p->done[p->ndone], line + 5, strlen(line + 5) + 1);
			p->ndone++;
		}else if(strncmp(line, "solved ", 7) == 0){
			if(!valid_id(line + 7)){
				seterr(err, errlen, "line %d: invalid exercise id in solved record", lineno);
				free(line);
				rc = -1;
				break;
			}
			if(progress_is_solved(p, line + 7)){
				seterr(err, errlen, "line %d: duplicate solved record", lineno);
				free(line);
				rc = -1;
				break;
			}
			if(p->nsolved >= P9_MAX_SOLVED){
				seterr(err, errlen, "line %d: too many solved records (limit %d)",
					lineno, P9_MAX_SOLVED);
				free(line);
				rc = -1;
				break;
			}
			memcpy(p->solved[p->nsolved], line + 7, strlen(line + 7) + 1);
			p->nsolved++;
		}else if(strncmp(line, "day ", 4) == 0){
			char *d;
			long v;

			d = line + 4;
			v = 0;
			if(*d == '\0'){
				seterr(err, errlen, "line %d: empty day record", lineno);
				free(line);
				rc = -1;
				break;
			}
			for(; *d != '\0'; d++){
				if(*d < '0' || *d > '9' || v > 100000000L){
					v = -1;
					break;
				}
				v = v * 10 + (*d - '0');
			}
			if(v <= 0){
				seterr(err, errlen, "line %d: invalid day number", lineno);
				free(line);
				rc = -1;
				break;
			}
			if(p->ndays >= P9_MAX_DAYS){
				seterr(err, errlen, "line %d: too many day records (limit %d)",
					lineno, P9_MAX_DAYS);
				free(line);
				rc = -1;
				break;
			}
			if(p->ndays > 0 && v <= p->days[p->ndays - 1]){
				seterr(err, errlen, "line %d: day records must be strictly increasing", lineno);
				free(line);
				rc = -1;
				break;
			}
			p->days[p->ndays++] = v;
		}else{
			seterr(err, errlen, "line %d: unknown state record", lineno);
			free(line);
			rc = -1;
			break;
		}
		free(line);
	}
	if(rc == 0 && pferror(f)){
		seterr(err, errlen, "%s", port_errstr());
		rc = -1;
	}
	if(rc == 0 && !header){
		seterr(err, errlen, "missing 'P9ACADEMY STATE 1' header");
		rc = -1;
	}
	pfclose(f);
	if(rc < 0){
		progress_init(p);
		return -1;
	}
	return 0;
}

static int
append_state(char *buf, int cap, int *pos, const char *fmt, ...)
{
	va_list ap;
	int n, rem;

	rem = cap - *pos;
	if(rem <= 1){
		port_seterr("state file would exceed %d bytes", P9_MAX_STATE_BYTES);
		return -1;
	}
	va_start(ap, fmt);
#ifdef PLAN9
	n = vsnprint(buf + *pos, rem, (char *)fmt, ap);
#else
	n = vsnprintf(buf + *pos, rem, fmt, ap);
#endif
	va_end(ap);
	if(n < 0 || n >= rem - 1){
		port_seterr("state file would exceed %d bytes", P9_MAX_STATE_BYTES);
		return -1;
	}
	*pos += n;
	return 0;
}

int
progress_save(Progress *p, const char *path, char *err, int errlen)
{
	char buf[P9_MAX_STATE_BYTES];
	int pos, i, rc;

	if(err != nil && errlen > 0)
		err[0] = '\0';
	pos = 0;
	rc = append_state(buf, (int)sizeof buf, &pos, "P9ACADEMY STATE 1\n");
	if(rc == 0 && p->last[0] != '\0')
		rc = append_state(buf, (int)sizeof buf, &pos, "last %s\n", p->last);
	for(i = 0; rc == 0 && i < p->ndone; i++)
		rc = append_state(buf, (int)sizeof buf, &pos, "done %s\n", p->done[i]);
	for(i = 0; rc == 0 && i < p->nsolved; i++)
		rc = append_state(buf, (int)sizeof buf, &pos, "solved %s\n", p->solved[i]);
	for(i = 0; rc == 0 && i < p->ndays; i++)
		rc = append_state(buf, (int)sizeof buf, &pos, "day %ld\n", p->days[i]);
	if(rc < 0){
		seterr(err, errlen, "%s", port_errstr());
		return -1;
	}
	if(p9mkdir_for_file(path) < 0){
		seterr(err, errlen, "%s", port_errstr());
		return -1;
	}
	if(p9writefile(path, buf, pos) < 0){
		seterr(err, errlen, "%s", port_errstr());
		return -1;
	}
	return 0;
}

int
progress_course_done(const Catalog *cat, const Progress *p, int course_idx)
{
	int i, li, n;
	const Course *c;

	if(course_idx < 0 || course_idx >= cat->ncourse)
		return 0;
	c = &cat->courses[course_idx];
	n = 0;
	for(i = 0; i < c->nlesson; i++){
		li = c->first_lesson + i;
		if(li >= 0 && li < cat->nlesson && progress_is_done(p, cat->lessons[li].id))
			n++;
	}
	return n;
}

int
progress_total_done(const Catalog *cat, const Progress *p)
{
	int i, n;

	n = 0;
	for(i = 0; i < cat->nlesson; i++)
		if(progress_is_done(p, cat->lessons[i].id))
			n++;
	return n;
}
