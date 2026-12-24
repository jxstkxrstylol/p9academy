/*
 * c06.l01.record - an owned text record with explicit clone and destroy.
 */
#include <u.h>
#include <libc.h>

typedef struct Note Note;
struct Note {
	char *title;
	char *body;
	int id;
};

static Note *
notecreate(char *title, char *body, int id)
{
	Note *n;

	n = malloc(sizeof *n);
	if(n == nil)
		return nil;
	n->title = strdup(title);
	n->body = strdup(body);
	n->id = id;
	if(n->title == nil || n->body == nil){
		free(n->title);
		free(n->body);
		free(n);
		return nil;
	}
	return n;
}

static Note *
noteclone(Note *src)
{
	return notecreate(src->title, src->body, src->id);
}

static void
notedestroy(Note *n)
{
	if(n == nil)
		return;
	free(n->title);
	free(n->body);
	free(n);
}

void
main(void)
{
	Note *a, *b;

	a = notecreate("plan", "read manual pages", 1);
	if(a == nil)
		sysfatal("create: %r");
	b = noteclone(a);
	if(b == nil)
		sysfatal("clone: %r");
	b->body[0] = 'R';
	print("a: %s %s\n", a->title, a->body);
	print("b: %s %s\n", b->title, b->body);
	print("independent buffers: %d\n", a->body != b->body);
	notedestroy(b);
	notedestroy(a);
	exits(nil);
}
