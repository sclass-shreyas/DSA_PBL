#include "concurrency.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { IDLE, WAITING, ACTIVE, DONE, STOPPED };
enum { THINKING, HUNGRY, EATING };

/* These excerpts mirror the synchronization operations instrumented below. */
static const char *rw_code[] = {
    "void rw_start(Participant p) {",
    "  enqueue(waitingQueue, p);                 // WAIT",
    "}",
    "void grant_readers(void) {",
    "  readerMutex.acquire();                    // MUTEX_ACQUIRE",
    "  activeReaders++;",
    "  readerMutex.release();                    // MUTEX_RELEASE",
    "  readLock.acquire_shared();                // LOCK_ACQUIRE",
    "  read_section();                           // CRITICAL_SECTION",
    "}",
    "void grant_writer(void) {",
    "  writeLock.acquire_exclusive();             // LOCK_ACQUIRE",
    "  write_section();                          // CRITICAL_SECTION",
    "}",
    "void release_reader(void) { readLock.release_shared(); } // LOCK_RELEASE",
    "void release_writer(void) { writeLock.release_exclusive(); } // LOCK_RELEASE",
    "void rw_step(void) {",
    "  if (writerActive) advance_writer();",
    "  if (activeReaders) advance_readers();",
    "  if (readerPreference && waitingReaders) grant_readers();",
    "  else if (waitingWriters) grant_writer();",
    "  else if (waitingReaders) grant_readers();",
    "}"};
static const char *dp_code[] = {
    "void dining_step(void) {",
    "  if (meal_finished(p)) release_forks(p);    // LOCK_RELEASE",
    "  for each HUNGRY philosopher p {",
    "    int left = p, right = (p + 1) % 5;",
    "    int first = resource_order ? min(left,right) : left;",
    "    if (fork[first] is free) acquire(first);  // LOCK_ACQUIRE",
    "    int second = (first == left) ? right : left;",
    "    if (holding first && fork[second] is free) acquire(second);",
    "    if (holding both forks) {",
    "      state[p] = EATING; eat();               // CRITICAL_SECTION",
    "    } else wait_for(blocked_fork);            // WAIT",
    "  }",
    "  deadlock = naive && wait_for_cycle();",
    "}"};

typedef struct {
  char *p;
  size_t n;
} Writer;
static void events_json(Writer *w, const LabEvent *events, size_t count);
static void put(Writer *w, const char *f, ...) {
  if (!w->n)
    return;
  va_list a;
  va_start(a, f);
  int k = vsnprintf(w->p, w->n, f, a);
  va_end(a);
  if (k < 0 || (size_t)k >= w->n) {
    w->n = 0;
    return;
  }
  w->p += k;
  w->n -= (size_t)k;
}
static void str(Writer *w, const char *s) {
  put(w, "\"");
  for (; *s && w->n > 8; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\')
      put(w, "\\%c", c);
    else if (c == '\n')
      put(w, "\\n");
    else if (c < 32)
      put(w, "?");
    else
      put(w, "%c", c);
  }
  put(w, "\"");
}
static void log_event(LabEvent *events, size_t *count, unsigned *seq, int clock,
                      int line, const char *kind, int *active_line,
                      char *active_event, const char *text) {
  if (*count == LAB_EVENTS) {
    memmove(events, events + 1, (LAB_EVENTS - 1) * sizeof(*events));
    (*count)--;
  }
  LabEvent *e = &events[(*count)++];
  e->id = (int)++*seq;
  e->time = clock;
  e->line = line;
  snprintf(e->kind, sizeof(e->kind), "%s", kind);
  snprintf(e->text, sizeof(e->text), "%s", text);
  *active_line = line;
  snprintf(active_event, 24, "%s", kind);
}
static void rw_log(ReadersWritersLab *l, int line, const char *kind,
                   const char *text) {
  log_event(l->events, &l->event_count, &l->sequence, l->clock, line, kind,
            &l->active_line, l->active_event, text);
}
static void dp_log(DiningLab *l, int line, const char *kind, const char *text) {
  log_event(l->events, &l->event_count, &l->sequence, l->clock, line, kind,
            &l->active_line, l->active_event, text);
}

void rw_reset(ReadersWritersLab *l, int reader_preference) {
  memset(l, 0, sizeof(*l));
  l->reader_preference = reader_preference;
  l->next_reader = l->next_writer = 1;
  l->active_line = 1;
  strcpy(l->active_event, "idle");
}
void dining_reset(DiningLab *l, int resource_order) {
  memset(l, 0, sizeof(*l));
  l->resource_order = resource_order;
  l->active_line = 1;
  strcpy(l->active_event, "idle");
  for (int i = 0; i < 5; i++) {
    l->state[i] = THINKING;
    l->fork_owner[i] = -1;
    l->blocked_on[i] = -1;
  }
}
void concurrency_init(ConcurrencyLab *l) {
  if (!l)
    return;
  memset(l, 0, sizeof(*l));
  rw_reset(&l->rw, 1);
  dining_reset(&l->dining, 0);
  file_locks_reset(&l->files, 1);
}

enum { FILE_WAITING, FILE_READING, FILE_WRITING, FILE_STOPPED };

static void file_event(FileLockManager *m,int time,const char *kind,const char *message) {
  if(m->event_count==LAB_EVENTS){memmove(m->events,m->events+1,(LAB_EVENTS-1)*sizeof(*m->events));m->event_count--;}
  LabEvent *e=&m->events[m->event_count++];
  e->id=(int)++m->sequence;e->time=time;e->line=0;
  snprintf(e->kind,sizeof(e->kind),"%s",kind);
  snprintf(e->text,sizeof(e->text),"%s",message);
}
static int file_has(const FileLockManager *m,const char *path,int state,int role) {
  for(size_t i=0;i<m->actor_count;i++)
    if(!strcmp(m->actors[i].path,path)&&m->actors[i].state==state&&
       (role<0||m->actors[i].reader==role))return 1;
  return 0;
}
static void file_grant(FileLockManager *m,const char *path,int time) {
  if(file_has(m,path,FILE_WRITING,-1))return;
  int readers=file_has(m,path,FILE_READING,-1);
  int waiting_readers=file_has(m,path,FILE_WAITING,1);
  int waiting_writers=file_has(m,path,FILE_WAITING,0);
  if(readers){
    if(m->reader_preference||!waiting_writers)
      for(size_t i=0;i<m->actor_count;i++)if(!strcmp(m->actors[i].path,path)&&m->actors[i].state==FILE_WAITING&&m->actors[i].reader){
        m->actors[i].state=FILE_READING;char msg[128];snprintf(msg,sizeof(msg),"P%d acquired a shared read lock",m->actors[i].pid);file_event(m,time,"lock_acquire",msg);
      }
    return;
  }
  if(waiting_writers&&!m->reader_preference){
    for(size_t i=0;i<m->actor_count;i++)if(!strcmp(m->actors[i].path,path)&&m->actors[i].state==FILE_WAITING&&!m->actors[i].reader){
      m->actors[i].state=FILE_WRITING;char msg[128];snprintf(msg,sizeof(msg),"P%d acquired the exclusive write lock",m->actors[i].pid);file_event(m,time,"lock_acquire",msg);return;
    }
  }
  if(waiting_readers){
    for(size_t i=0;i<m->actor_count;i++)if(!strcmp(m->actors[i].path,path)&&m->actors[i].state==FILE_WAITING&&m->actors[i].reader){
      m->actors[i].state=FILE_READING;char msg[128];snprintf(msg,sizeof(msg),"P%d acquired a shared read lock",m->actors[i].pid);file_event(m,time,"lock_acquire",msg);
    }
    return;
  }
  if(waiting_writers)for(size_t i=0;i<m->actor_count;i++)if(!strcmp(m->actors[i].path,path)&&m->actors[i].state==FILE_WAITING&&!m->actors[i].reader){
    m->actors[i].state=FILE_WRITING;char msg[128];snprintf(msg,sizeof(msg),"P%d acquired the exclusive write lock",m->actors[i].pid);file_event(m,time,"lock_acquire",msg);return;
  }
}
void file_locks_reset(FileLockManager *m,int reader_preference) {
  if(!m)return;
  memset(m,0,sizeof(*m));m->reader_preference=reader_preference;
}
int file_lock_request(FileLockManager *m,int pid,const char *path,int reader,int time,char *error,size_t cap) {
  if(!m||pid<1||!path||!*path||strlen(path)>=FILE_LOCK_PATH){if(cap)snprintf(error,cap,"A valid process and file path are required");return 0;}
  FileLockActor *actor=NULL;
  for(size_t i=0;i<m->actor_count;i++)if(m->actors[i].pid==pid){actor=&m->actors[i];break;}
  if(actor&&actor->state!=FILE_STOPPED){if(cap)snprintf(error,cap,"This Editor already has an active file request; release it first");return 0;}
  if(!actor){
    for(size_t i=0;i<m->actor_count;i++)if(m->actors[i].state==FILE_STOPPED){actor=&m->actors[i];break;}
    if(!actor){if(m->actor_count>=FILE_LOCK_ACTORS){if(cap)snprintf(error,cap,"File-lock participant capacity reached");return 0;}actor=&m->actors[m->actor_count++];}
  }
  actor->pid=pid;actor->reader=reader;actor->state=FILE_WAITING;snprintf(actor->path,sizeof(actor->path),"%s",path);
  char message[128];snprintf(message,sizeof(message),"P%d requested %s access to %s",pid,reader?"read":"write",path);file_event(m,time,"wait",message);
  file_grant(m,path,time);return 1;
}
int file_lock_release(FileLockManager *m,int pid,int time,char *error,size_t cap) {
  if(!m){if(cap)snprintf(error,cap,"File-lock manager unavailable");return 0;}
  for(size_t i=0;i<m->actor_count;i++)if(m->actors[i].pid==pid&&m->actors[i].state!=FILE_STOPPED){
    char path[FILE_LOCK_PATH];snprintf(path,sizeof(path),"%s",m->actors[i].path);int active=m->actors[i].state==FILE_READING||m->actors[i].state==FILE_WRITING;
    m->actors[i].state=FILE_STOPPED;char message[128];snprintf(message,sizeof(message),"P%d %s %s access to %s",pid,active?"released":"cancelled",m->actors[i].reader?"read":"write",path);
    file_event(m,time,active?"lock_release":"state_change",message);file_grant(m,path,time);return 1;
  }
  if (cap)
    snprintf(error, cap, "This Editor has no active or waiting file request");
  return 0;
}
void file_lock_stop_pid(FileLockManager *m,int pid,int time) {
  char error[64];(void)file_lock_release(m,pid,time,error,sizeof(error));
}
static const char *file_actor_state(int state) {
  return state==FILE_WAITING?"WAITING":state==FILE_READING?"READING":state==FILE_WRITING?"WRITING":"IDLE";
}
int file_locks_state_json(const FileLockManager *m,char *out,size_t cap) {
  Writer w={out,cap};out[0]=0;put(&w,"{\"policy\":");str(&w,m->reader_preference?"reader_preference":"writer_preference");put(&w,",\"actors\":[");
  size_t count=0;
  for(size_t i=0;i<m->actor_count;i++)if(m->actors[i].state!=FILE_STOPPED){
    put(&w,"%s{\"pid\":%d,\"role\":",count++?",":"",m->actors[i].pid);str(&w,m->actors[i].reader?"reader":"writer");put(&w,",\"state\":");str(&w,file_actor_state(m->actors[i].state));put(&w,",\"path\":");str(&w,m->actors[i].path);put(&w,"}");
  }
  put(&w,"],\"resources\":[");count=0;
  for(size_t i=0;i<m->actor_count;i++){
    if(m->actors[i].state==FILE_STOPPED)continue;
    int seen=0;for(size_t j=0;j<i;j++)if(!strcmp(m->actors[i].path,m->actors[j].path))seen=1;if(seen)continue;
    put(&w,"%s",count++?",":"");str(&w,m->actors[i].path);
  }
  int waiting=0;for(size_t i=0;i<m->actor_count;i++)waiting+=m->actors[i].state==FILE_WAITING;
  put(&w,"],\"waiting\":%d,\"events\":",waiting);events_json(&w,m->events,m->event_count);put(&w,"}");return w.n>0;
}

static int rw_start_id(ReadersWritersLab *l, int is_reader, int id, int remaining,
                       char *error, size_t cap) {
  LabActor *a = is_reader ? l->readers : l->writers;
  size_t *count = is_reader ? &l->reader_count : &l->writer_count;
  int *q = is_reader ? l->reader_queue : l->writer_queue;
  size_t *qn = is_reader ? &l->rq_count : &l->wq_count;
  if (*count >= RW_MAX || *qn >= RW_MAX) {
    if (cap)
      snprintf(error, cap, "Participant limit reached");
    return 0;
  }
  for (size_t i = 0; i < *count; i++)
    if (a[i].id == id && a[i].state != STOPPED) {
      if (cap)
        snprintf(error, cap, "This process already has a resource request");
      return 0;
    }
  a[*count] = (LabActor){id, WAITING, remaining};
  (*count)++;
  q[(*qn)++] = id;
  char msg[128];
  snprintf(msg, sizeof(msg), "%c%d queued and waits for the shared resource",
           is_reader ? 'R' : 'W', id);
  rw_log(l, 2, "wait", msg);
  return 1;
}
int rw_start(ReadersWritersLab *l, int is_reader, char *error, size_t cap) {
  int id = is_reader ? l->next_reader++ : l->next_writer++;
  return rw_start_id(l, is_reader, id, 3, error, cap);
}
int rw_start_as(ReadersWritersLab *l, int is_reader, int process_id,
                char *error, size_t cap) {
  return rw_start_id(l, is_reader, process_id, -1, error, cap);
}
static int next_waiter(ReadersWritersLab *l, int reader) {
  LabActor *a = reader ? l->readers : l->writers;
  size_t n = reader ? l->reader_count : l->writer_count;
  int *q = reader ? l->reader_queue : l->writer_queue;
  size_t *qn = reader ? &l->rq_count : &l->wq_count;
  while (*qn) {
    int id = q[0];
    memmove(q, q + 1, (--*qn) * sizeof(int));
    for (size_t i = 0; i < n; i++)
      if (a[i].id == id && a[i].state == WAITING)
        return (int)i;
  }
  return -1;
}
static void grant_readers(ReadersWritersLab *l) {
  int i;
  while ((i = next_waiter(l, 1)) >= 0) {
    LabActor *a = &l->readers[i];
    l->mutex_held = 1;
    char m[80];
    snprintf(m, sizeof(m), "R%d acquired reader-count mutex", a->id);
    rw_log(l, 5, "mutex_acquire", m);
    a->state = ACTIVE;
    l->active_readers++;
    snprintf(m, sizeof(m), "R%d released reader-count mutex", a->id);
    rw_log(l, 7, "mutex_release", m);
    l->mutex_held = 0;
    snprintf(m, sizeof(m), "R%d acquired shared read lock", a->id);
    rw_log(l, 8, "lock_acquire", m);
    snprintf(m, sizeof(m), "R%d entered the shared read critical section",
             a->id);
    rw_log(l, 9, "critical_section", m);
  }
}
static void grant_writer(ReadersWritersLab *l) {
  int i = next_waiter(l, 0);
  if (i < 0)
    return;
  l->writers[i].state = ACTIVE;
  l->writer_active = 1;
  char m[96];
  snprintf(m, sizeof(m), "W%d acquired exclusive write lock", l->writers[i].id);
  rw_log(l, 12, "lock_acquire", m);
  snprintf(m, sizeof(m), "W%d entered the exclusive write critical section",
           l->writers[i].id);
  rw_log(l, 13, "critical_section", m);
}
static int active_writer(ReadersWritersLab *l) {
  for (size_t i = 0; i < l->writer_count; i++)
    if (l->writers[i].state == ACTIVE)
      return (int)i;
  return -1;
}
static void advance_writer(ReadersWritersLab *l) {
  int i = active_writer(l);
  if (i < 0)
    return;
  if (l->writers[i].remaining > 0 && --l->writers[i].remaining == 0) {
    l->writers[i].state = DONE;
    l->writer_active = 0;
    l->completed_writes++;
    char m[80];
    snprintf(m, sizeof(m), "W%d released exclusive write lock",
             l->writers[i].id);
    rw_log(l, 15, "lock_release", m);
  }
}
static void advance_readers(ReadersWritersLab *l) {
  for (size_t i = 0; i < l->reader_count; i++)
    if (l->readers[i].state == ACTIVE && l->readers[i].remaining > 0 &&
        --l->readers[i].remaining == 0) {
      l->readers[i].state = DONE;
      l->active_readers--;
      l->completed_reads++;
      char m[80];
      snprintf(m, sizeof(m), "R%d released shared read lock", l->readers[i].id);
      rw_log(l, 14, "lock_release", m);
    }
}
void rw_step(ReadersWritersLab *l) {
  l->clock++;
  if (l->writer_active) {
    advance_writer(l);
    return;
  }
  if (l->active_readers) {
    advance_readers(l);
    if (l->reader_preference || l->wq_count == 0)
      grant_readers(l);
    return;
  }
  if (l->reader_preference && l->rq_count) {
    grant_readers(l);
    return;
  }
  if (l->wq_count) {
    grant_writer(l);
    return;
  }
  if (l->rq_count)
    grant_readers(l);
}
static void remove_queue(int *q, size_t *n, int id) {
  for (size_t i = 0; i < *n; i++)
    if (q[i] == id) {
      memmove(q + i, q + i + 1, (--*n - i) * sizeof(int));
      return;
    }
}
void rw_stop(ReadersWritersLab *l, int reader, int id) {
  LabActor *a = reader ? l->readers : l->writers;
  size_t n = reader ? l->reader_count : l->writer_count;
  for (size_t i = 0; i < n; i++)
    if (a[i].id == id && a[i].state != DONE && a[i].state != STOPPED) {
      int had_lock = a[i].state == ACTIVE;
      if (had_lock) {
        if (reader)
          l->active_readers--;
        else
          l->writer_active = 0;
      }
      a[i].state = STOPPED;
      if (reader)
        remove_queue(l->reader_queue, &l->rq_count, id);
      else
        remove_queue(l->writer_queue, &l->wq_count, id);
      char m[80];
      snprintf(m, sizeof(m), "%c%d stopped and released its lock",
               reader ? 'R' : 'W', id);
      rw_log(l, had_lock ? (reader ? 14 : 15) : 2,
             had_lock ? "lock_release" : "state_change", m);
      return;
    }
}

void dining_start(DiningLab *l, int id) {
  int start = id < 0 ? 0 : id, end = id < 0 ? 5 : id + 1;
  for (int i = start; i < end; i++)
    if (i >= 0 && i < 5 && l->state[i] == THINKING) {
      l->state[i] = HUNGRY;
      l->remaining[i] = 2;
      l->blocked_on[i] = -1;
      char m[80];
      snprintf(m, sizeof(m), "P%d became HUNGRY and is requesting forks", i);
      dp_log(l, 3, "state_change", m);
    }
}
void dining_stop(DiningLab *l, int id) {
  if (id < 0 || id >= 5)
    return;
  int had_fork = l->held[id][0] || l->held[id][1];
  for (int f = 0; f < 5; f++)
    if (l->fork_owner[f] == id)
      l->fork_owner[f] = -1;
  l->held[id][0] = l->held[id][1] = 0;
  l->blocked_on[id] = -1;
  l->state[id] = THINKING;
  char m[80];
  snprintf(m, sizeof(m),
           had_fork ? "P%d stopped and released its forks"
                    : "P%d stopped waiting for forks",
           id);
  dp_log(l, had_fork ? 2 : 3, had_fork ? "lock_release" : "state_change", m);
}
static int lower(int a, int b) { return a < b ? a : b; }
static void release_forks(DiningLab *l, int i) {
  for (int f = 0; f < 5; f++)
    if (l->fork_owner[f] == i)
      l->fork_owner[f] = -1;
  l->held[i][0] = l->held[i][1] = 0;
  l->blocked_on[i] = -1;
}
static int wait_cycle_from(const DiningLab *l, int p, unsigned seen) {
  int f = l->blocked_on[p];
  if (f < 0 || f >= 5)
    return 0;
  int owner = l->fork_owner[f];
  if (owner < 0 || owner >= 5)
    return 0;
  if (owner == p)
    return 1;
  if (seen & (1u << (unsigned)owner))
    return 1;
  return wait_cycle_from(l, owner, seen | (1u << (unsigned)owner));
}
static int wait_for_cycle(const DiningLab *l) {
  for (int i = 0; i < 5; i++)
    if (l->state[i] == HUNGRY && wait_cycle_from(l, i, 1u << (unsigned)i))
      return 1;
  return 0;
}
void dining_step(DiningLab *l) {
  l->clock++;
  int progress = 0;
  for (int i = 0; i < 5; i++)
    if (l->state[i] == EATING && --l->remaining[i] <= 0) {
      release_forks(l, i);
      l->state[i] = THINKING;
      l->meals[i]++;
      char m[80];
      snprintf(m, sizeof(m), "P%d finished eating and released both forks", i);
      dp_log(l, 2, "lock_release", m);
    }
  for (int i = 0; i < 5; i++) {
    if (l->state[i] != HUNGRY)
      continue;
    int left = i, right = (i + 1) % 5;
    int first = l->resource_order ? lower(left, right) : left;
    int second = first == left ? right : left;
    int want = -1;
    if (!l->held[i][0] && !l->held[i][1])
      want = first;
    else if (l->held[i][0] || l->held[i][1])
      want = second;
    if (want >= 0 && l->fork_owner[want] < 0) {
      l->fork_owner[want] = i;
      l->held[i][want == left ? 0 : 1] = 1;
      progress = 1;
      char m[80];
      snprintf(m, sizeof(m), "P%d acquired fork %d", i, want);
      dp_log(l, want == first ? 6 : 8, "lock_acquire", m);
    }
    if (l->held[i][0] && l->held[i][1]) {
      l->state[i] = EATING;
      l->remaining[i] = 2;
      l->blocked_on[i] = -1;
      progress = 1;
      char m[80];
      snprintf(m, sizeof(m), "P%d acquired both forks and entered EATING", i);
      dp_log(l, 10, "critical_section", m);
    } else {
      int blocked =
          (l->held[i][0] || l->held[i][1])
              ? ((l->held[i][0] ? left : right) == first ? second : first)
              : first;
      l->blocked_on[i] = blocked;
      if (blocked >= 0) {
        char m[96];
        snprintf(m, sizeof(m), "P%d waits for fork %d", i, blocked);
        dp_log(l, 11, "wait", m);
      }
    }
  }
  int was_deadlocked = l->deadlock;
  l->deadlock = !l->resource_order && wait_for_cycle(l) && !progress;
  if (l->deadlock && !was_deadlocked)
    dp_log(l, 13, "deadlock",
           "DEADLOCK: wait-for graph contains a cycle among philosophers and "
           "forks");
}

static void events_json(Writer *w, const LabEvent *e, size_t n) {
  put(w, "[");
  for (size_t i = 0; i < n; i++) {
    put(w, "%s{\"id\":%d,\"time\":%d,\"line\":%d,\"kind\":", i ? "," : "",
        e[i].id, e[i].time, e[i].line);
    str(w, e[i].kind);
    put(w, ",\"message\":");
    str(w, e[i].text);
    put(w, "}");
  }
  put(w, "]");
}
static void code_json(Writer *w, const char **code, size_t n) {
  put(w, "[");
  for (size_t i = 0; i < n; i++) {
    put(w, "%s", i ? "," : "");
    str(w, code[i]);
  }
  put(w, "]");
}
int rw_state_json(const ReadersWritersLab *l, char *out, size_t cap) {
  Writer w = {out, cap};
  out[0] = 0;
  int waiting = 0;
  for (size_t i = 0; i < l->reader_count; i++)
    waiting += l->readers[i].state == WAITING;
  for (size_t i = 0; i < l->writer_count; i++)
    waiting += l->writers[i].state == WAITING;
  put(&w, "{\"clock\":%d,\"policy\":", l->clock);
  str(&w, l->reader_preference ? "reader_preference" : "writer_preference");
  put(&w,
      ",\"activeReaders\":%d,\"writerActive\":%s,\"mutexHeld\":%s,"
      "\"readerMutex\":",
      l->active_readers, l->writer_active ? "true" : "false",
      l->mutex_held ? "true" : "false");
  str(&w, l->mutex_held ? "HELD" : "UNLOCKED");
  put(&w, ",\"semaphore\":");
  str(&w, l->writer_active    ? "WRITE_LOCK"
          : l->active_readers ? "READ_LOCK"
                              : "UNLOCKED");
  put(&w, ",\"waiting\":%d,\"waitingReaders\":[", waiting);
  for (size_t i = 0; i < l->rq_count; i++)
    put(&w, "%s%d", i ? "," : "", l->reader_queue[i]);
  put(&w, "],\"waitingWriters\":[");
  for (size_t i = 0; i < l->wq_count; i++)
    put(&w, "%s%d", i ? "," : "", l->writer_queue[i]);
  put(&w,
      "],\"completedReads\":%d,\"completedWrites\":%d,\"activeLine\":%d,"
      "\"activeEvent\":",
      l->completed_reads, l->completed_writes, l->active_line);
  str(&w, l->active_event);
  put(&w, ",\"readers\":[");
  for (size_t i = 0; i < l->reader_count; i++)
    put(&w, "%s{\"id\":%d,\"state\":\"%s\",\"remaining\":%d}", i ? "," : "",
        l->readers[i].id,
        l->readers[i].state == ACTIVE    ? "READING"
        : l->readers[i].state == WAITING ? "WAITING"
        : l->readers[i].state == DONE    ? "DONE"
                                         : "STOPPED",
        l->readers[i].remaining);
  put(&w, "],\"writers\":[");
  for (size_t i = 0; i < l->writer_count; i++)
    put(&w, "%s{\"id\":%d,\"state\":\"%s\",\"remaining\":%d}", i ? "," : "",
        l->writers[i].id,
        l->writers[i].state == ACTIVE    ? "WRITING"
        : l->writers[i].state == WAITING ? "WAITING"
        : l->writers[i].state == DONE    ? "DONE"
                                         : "STOPPED",
        l->writers[i].remaining);
  put(&w, "],\"events\":");
  events_json(&w, l->events, l->event_count);
  put(&w, ",\"code\":");
  code_json(&w, rw_code, sizeof(rw_code) / sizeof(rw_code[0]));
  put(&w, "}");
  return w.n > 0;
}
int dining_state_json(const DiningLab *l, char *out, size_t cap) {
  Writer w = {out, cap};
  out[0] = 0;
  int hungry = 0, meals = 0;
  for (int i = 0; i < 5; i++) {
    hungry += l->state[i] == HUNGRY;
    meals += l->meals[i];
  }
  put(&w, "{\"clock\":%d,\"strategy\":", l->clock);
  str(&w, l->resource_order ? "resource_order" : "naive");
  put(&w,
      ",\"deadlock\":%s,\"hungry\":%d,\"completedMeals\":%d,\"activeLine\":%d,"
      "\"activeEvent\":",
      l->deadlock ? "true" : "false", hungry, meals, l->active_line);
  str(&w, l->active_event);
  put(&w, ",\"philosophers\":[");
  for (int i = 0; i < 5; i++)
    put(&w,
        "%s{\"id\":%d,\"state\":\"%s\",\"leftFork\":%s,\"rightFork\":%s,"
        "\"blockedOn\":%d,\"meals\":%d}",
        i ? "," : "", i,
        l->state[i] == THINKING ? "THINKING"
        : l->state[i] == HUNGRY ? "HUNGRY"
                                : "EATING",
        l->held[i][0] ? "true" : "false", l->held[i][1] ? "true" : "false",
        l->blocked_on[i], l->meals[i]);
  put(&w, "],\"waitEdges\":[");
  int ec = 0;
  for (int i = 0; i < 5; i++)
    if (l->state[i] == HUNGRY && l->blocked_on[i] >= 0) {
      int owner = l->fork_owner[l->blocked_on[i]];
      if (owner >= 0)
        put(&w, "%s[%d,%d,%d]", ec++ ? "," : "", i, owner, l->blocked_on[i]);
    }
  put(&w, "],\"forkOwners\":[");
  for (int i = 0; i < 5; i++)
    put(&w, "%s%d", i ? "," : "", l->fork_owner[i]);
  put(&w, "],\"events\":");
  events_json(&w, l->events, l->event_count);
  put(&w, ",\"code\":");
  code_json(&w, dp_code, sizeof(dp_code) / sizeof(dp_code[0]));
  put(&w, "}");
  return w.n > 0;
}
