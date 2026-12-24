/*
 * c06.l03.list - owned singly linked list with checked invariants and cleanup.
 */
#include <u.h>
#include <libc.h>

typedef struct Node Node;
struct Node {
	int val;
	Node *next;
};

typedef struct IntList IntList;
struct IntList {
	Node *head;
	Node *tail;
	long count;
	long limit;
};

static int failalloc;

static Node*
nodealloc(void)
{
	if(failalloc){
		failalloc = 0;
		werrstr("simulated allocation failure");
		return nil;
	}
	return mallocz(sizeof(Node), 1);
}

static void
listinit(IntList *l, long limit)
{
	l->head = nil;
	l->tail = nil;
	l->count = 0;
	l->limit = limit;
}

static int
listcheck(IntList *l, char **why)
{
	Node *n, *last;
	long seen;

	if(l == nil){
		*why = "nil list";
		return 0;
	}
	if(l->count < 0 || l->count > l->limit){
		*why = "count out of range";
		return 0;
	}
	seen = 0;
	last = nil;
	for(n = l->head; n != nil; n = n->next){
		seen++;
		if(seen > l->count){
			*why = "cycle or extra node";
			return 0;
		}
		last = n;
	}
	if(seen != l->count){
		*why = "count does not match length";
		return 0;
	}
	if(l->count == 0){
		if(l->head != nil || l->tail != nil){
			*why = "empty list has head or tail";
			return 0;
		}
	}else{
		if(l->head == nil || l->tail == nil){
			*why = "nonempty list missing head or tail";
			return 0;
		}
		if(last != l->tail || l->tail->next != nil){
			*why = "tail is not the last node";
			return 0;
		}
	}
	*why = "ok";
	return 1;
}

static int
listpush(IntList *l, int v)
{
	Node *n;

	if(l == nil){
		werrstr("listpush: nil list");
		return -1;
	}
	if(l->count >= l->limit){
		werrstr("listpush: limit %ld reached", l->limit);
		return -1;
	}
	n = nodealloc();
	if(n == nil)
		return -1;	/* list is untouched on failure */
	n->val = v;
	n->next = nil;
	if(l->tail != nil)
		l->tail->next = n;
	else
		l->head = n;
	l->tail = n;
	l->count++;
	return 0;
}

static int
listpop(IntList *l, int *out)
{
	Node *n;
	int v;

	if(l == nil || out == nil || l->head == nil){
		werrstr("listpop: empty list");
		return -1;
	}
	n = l->head;
	v = n->val;
	l->head = n->next;
	if(l->head == nil)
		l->tail = nil;
	l->count--;
	free(n);
	*out = v;
	return 0;
}

static void
listdestroy(IntList *l)
{
	Node *n, *next;

	if(l == nil)
		return;
	for(n = l->head; n != nil; n = next){
		next = n->next;
		free(n);
	}
	l->head = nil;
	l->tail = nil;
	l->count = 0;
}

static void
listdump(IntList *l, char *label)
{
	Node *n;
	int first;

	print("%s[%ld]:", label, l->count);
	first = 1;
	for(n = l->head; n != nil; n = n->next){
		print("%s%d", first ? " " : ",", n->val);
		first = 0;
	}
	print("\n");
}

void
main(void)
{
	IntList l;
	char *why, *oldhead;
	int x, ok;
	long oldcount;

	listinit(&l, 5);
	if(listpush(&l, 10) < 0 || listpush(&l, 20) < 0 || listpush(&l, 30) < 0)
		sysfatal("push: %r");
	listdump(&l, "initial");
	ok = listcheck(&l, &why);
	print("check=%d (%s)\n", ok, why);

	if(listpop(&l, &x) < 0)
		sysfatal("pop: %r");
	print("popped=%d\n", x);
	ok = listcheck(&l, &why);
	print("check after pop=%d (%s)\n", ok, why);

	if(listpush(&l, 40) < 0 || listpush(&l, 50) < 0 || listpush(&l, 60) < 0)
		sysfatal("push2: %r");
	listdump(&l, "full");

	failalloc = 1;
	if(listpush(&l, 70) < 0)
		print("allocation failure rejected: %r\n");
	ok = listcheck(&l, &why);
	print("after failed alloc: check=%d (%s) count=%ld\n", ok, why, l.count);

	if(listpush(&l, 70) < 0)
		print("limit rejected: %r\n");
	oldhead = (char*)l.head;
	oldcount = l.count;
	ok = (char*)l.head == oldhead && l.count == oldcount && l.tail != nil &&
		l.tail->val == 60 && listcheck(&l, &why);
	print("full list unchanged=%d (%s)\n", ok, why);

	listdestroy(&l);
	ok = listcheck(&l, &why);
	print("after destroy: count=%ld head-nil=%d tail-nil=%d check=%d (%s)\n",
		l.count, l.head == nil, l.tail == nil, ok, why);
	if(listpop(&l, &x) < 0)
		print("pop on empty rejected: %r\n");
	exits(nil);
}
