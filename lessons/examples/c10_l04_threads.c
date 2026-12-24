/*
 * c10.l04.threads - threadmain, producer procs, typed channels, and alt.
 */
#include <u.h>
#include <libc.h>
#include <thread.h>

enum {
	NWorker = 2,
	NJob = 6
};

typedef struct Job Job;
struct Job {
	int id;
	int value;
};

typedef struct Result Result;
struct Result {
	int worker;
	int id;
	int value;
};

typedef struct Worker Worker;
struct Worker {
	int id;
	Channel *jobs;
	Channel *results;
	Channel *finished;
};

static Worker workers[NWorker];

static void
worker(void *arg)
{
	Worker *w;
	Job j;
	Result r;
	int done;

	w = arg;
	threadsetname("worker%d", w->id);
	for(;;){
		recv(w->jobs, &j);
		if(j.value < 0){
			done = w->id;
			send(w->finished, &done);
			threadexits(nil);
		}
		r.worker = w->id;
		r.id = j.id;
		r.value = j.id * 10 + w->id;
		send(w->results, &r);
	}
}

void
threadmain(int argc, char **argv)
{
	Alt alts[4];
	Job job;
	Result res;
	Channel *results, *finished;
	int i, idx, next, stop[NWorker], outstanding;
	int completed, total, nfinished, who;

	(void)argc;
	(void)argv;
	results = chancreate(sizeof(Result), 0);
	finished = chancreate(sizeof(int), NWorker);
	if(results == nil || finished == nil)
		sysfatal("chancreate: %r");
	for(i = 0; i < NWorker; i++){
		workers[i].id = i;
		workers[i].jobs = chancreate(sizeof(Job), 0);
		workers[i].results = results;
		workers[i].finished = finished;
		if(workers[i].jobs == nil)
			sysfatal("chancreate jobs: %r");
	}
	for(i = 0; i < NWorker; i++)
		if(proccreate(worker, &workers[i], 8192) < 0)
			sysfatal("proccreate worker %d: %r", i);

	for(i = 0; i < nelem(alts); i++)
		memset(&alts[i], 0, sizeof alts[i]);
	alts[0].c = workers[0].jobs;
	alts[1].c = workers[1].jobs;
	alts[2].c = results;
	alts[3].op = CHANEND;

	next = 1;
	stop[0] = stop[1] = 0;
	outstanding = 0;
	completed = 0;
	total = 0;
	while(next <= NJob || !stop[0] || !stop[1] || outstanding > 0){
		if(next <= NJob){
			job.id = next;
			job.value = next;
		}else{
			job.id = 0;
			job.value = -1;
		}
		alts[0].v = &job;
		alts[0].op = stop[0] == 0 ? CHANSND : CHANNOP;
		alts[1].v = &job;
		alts[1].op = stop[1] == 0 ? CHANSND : CHANNOP;
		alts[2].v = &res;
		alts[2].op = outstanding > 0 ? CHANRCV : CHANNOP;
		idx = alt(alts);
		if(idx == 0 || idx == 1){
			if(next <= NJob){
				print("sent job %d to worker %d\n", job.id, idx);
				next++;
				outstanding++;
			}else{
				stop[idx] = 1;
				print("sent stop to worker %d\n", idx);
			}
		}else if(idx == 2){
			print("result worker=%d id=%d value=%d\n",
				res.worker, res.id, res.value);
			total += res.value;
			completed++;
			outstanding--;
		}else{
			sysfatal("alt returned %d: %r", idx);
		}
	}

	for(nfinished = 0; nfinished < NWorker; ){
		recv(finished, &who);
		print("worker %d finished\n", who);
		nfinished++;
	}
	print("completed=%d total=%d\n", completed, total);
	for(i = 0; i < NWorker; i++)
		chanfree(workers[i].jobs);
	chanfree(results);
	chanfree(finished);
	threadexits(nil);
}
