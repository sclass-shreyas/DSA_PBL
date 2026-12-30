#include "simulation.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void err(char *out, size_t n, const char *m) {
  if (n)
    snprintf(out, n, "%s", m);
}
static PCB *find(Simulation *s, int pid) {
  for (size_t i = 0; i < s->process_count; i++)
    if (s->pcbs[i].pid == pid)
      return &s->pcbs[i];
  return NULL;
}
static void log_event(Simulation *s, const char *m) {
  if (s->event_count == EVENT_LIMIT) {
    memmove(s->events, s->events + 1, (EVENT_LIMIT - 1) * sizeof(Event));
    s->event_count--;
  }
  Event *e = &s->events[s->event_count++];
  e->id = (int)++s->sequence;
  e->time = s->clock;
  snprintf(e->message, sizeof(e->message), "%s", m);
}
static int admit(Simulation *s, PCB *p, char *error, size_t n) {
  char m[192];
  int ok = 0;
  if (!strcmp(s->algorithm, "FCFS"))
    ok = linked_push(&s->fcfs, p->pid);
  else if (!strcmp(s->algorithm, "RR"))
    ok = ring_push(&s->rr, p->pid);
  else if (!strcmp(s->algorithm, "LIFO"))
    ok = stack_push(&s->lifo, p->pid);
  else
    ok = heap_insert(&s->priority, (HeapItem){p->pid, p->priority, p->arrival});
  if (!ok) {
    err(error, n, "Unable to allocate scheduler storage");
    return 0;
  }
  if (!strcmp(s->algorithm, "LIFO"))
    snprintf(m, sizeof(m), "push(P%d) onto LIFO stack", p->pid);
  else if (!strcmp(s->algorithm, "PRIORITY"))
    snprintf(m, sizeof(m),
             "insert(P%d, priority %d) into min-heap; heapify-up complete",
             p->pid, p->priority);
  else
    snprintf(m, sizeof(m), "enqueue(P%d) — admitted to ready queue", p->pid);
  log_event(s, m);
  return 1;
}
static int dispatch(Simulation *s) {
  int pid = -1;
  if (!strcmp(s->algorithm, "FCFS"))
    linked_pop(&s->fcfs, &pid);
  else if (!strcmp(s->algorithm, "RR"))
    ring_pop(&s->rr, &pid);
  else if (!strcmp(s->algorithm, "LIFO"))
    stack_pop(&s->lifo, &pid);
  else {
    HeapItem h;
    if (heap_extract_top(&s->priority, &h))
      pid = h.pid;
  }
  if (pid >= 0) {
    char m[128];
    if (!strcmp(s->algorithm, "LIFO"))
      snprintf(m, sizeof(m), "pop(P%d) from LIFO stack", pid);
    else if (!strcmp(s->algorithm, "PRIORITY"))
      snprintf(m, sizeof(m), "extract_top() → P%d; heapify-down complete", pid);
    else
      snprintf(m, sizeof(m), "dequeue() → P%d", pid);
    log_event(s, m);
  }
  return pid;
}
int simulation_init(Simulation *s) {
  if (!s)
    return 0;
  memset(s, 0, sizeof(*s));
  if (!linked_init(&s->fcfs) || !ring_init(&s->rr, 8) ||
      !stack_init(&s->lifo) || !heap_init(&s->priority) ||
      !fs_init(&s->filesystem)) {
    simulation_destroy(s);
    return 0;
  }
  char fs_error[128];
  const char *shared_note =
      "Shared document for the Readers-Writers walkthrough.\n\n"
      "Readers may access this note together. A writer needs exclusive access.\n";
  if (!fs_create(&s->filesystem, "/", "Shared Notes.txt", 0, fs_error,
                 sizeof(fs_error)) ||
      !fs_save(&s->filesystem, "/", "Shared Notes.txt", shared_note, fs_error,
               sizeof(fs_error))) {
    simulation_destroy(s);
    return 0;
  }
  concurrency_init(&s->concurrency);
  s->next_pid = 101;
  s->running = -1;
  s->quantum = 2;
  strcpy(s->algorithm, "FCFS");
  return 1;
}
void simulation_destroy(Simulation *s) {
  if (!s)
    return;
  linked_destroy(&s->fcfs);
  ring_destroy(&s->rr);
  stack_destroy(&s->lifo);
  heap_destroy(&s->priority);
  fs_destroy(&s->filesystem);
}
int simulation_reset(Simulation *s, char *e, size_t n) {
  linked_clear(&s->fcfs);
  if (s->rr.capacity != 8) {
    ring_destroy(&s->rr);
    if (!ring_init(&s->rr, 8)) {
      err(e, n, "Unable to reset round-robin queue");
      return 0;
    }
  } else
    ring_clear(&s->rr);
  stack_clear(&s->lifo);
  heap_clear(&s->priority);
  s->process_count = s->event_count = s->history_count = 0;
  s->clock = 0;
  s->next_pid = 101;
  s->running = -1;
  s->quantum_used = s->busy_ticks = 0;
  s->generation++;
  file_locks_reset(&s->concurrency.files, 1);
  log_event(s, "Simulation reset; scheduler retained");
  return 1;
}
int simulation_configure(Simulation *s, const char *a, int q, char *e,
                         size_t n) {
  if (strcmp(a, "FCFS") && strcmp(a, "RR") && strcmp(a, "LIFO") &&
      strcmp(a, "PRIORITY")) {
    err(e, n, "Algorithm must be FCFS, RR, LIFO or PRIORITY");
    return 0;
  }
  if (q < 1 || q > 100) {
    err(e, n, "Quantum must be 1–100");
    return 0;
  }
  if (s->process_count) {
    err(e, n, "Reset before changing the scheduler");
    return 0;
  }
  strcpy(s->algorithm, a);
  s->quantum = q;
  char m[128];
  snprintf(m, sizeof(m), "Scheduler configured: %s, quantum %d", a, q);
  log_event(s, m);
  return 1;
}
int simulation_create(Simulation *s, const char *name, int burst, int priority,
                      int *pid, char *e, size_t n) {
  size_t len = name ? strlen(name) : 0;
  if (!name || !len || len > 60) {
    err(e, n, "Name must contain 1–60 bytes of text");
    return 0;
  }
  for (size_t i = 0; i < len; i++)
    if ((unsigned char)name[i] < 32) {
      err(e, n, "Name cannot contain control characters");
      return 0;
    }
  if (burst < 1 || burst > 1000) {
    err(e, n, "Burst must be 1–1000 ticks");
    return 0;
  }
  if (priority < 0 || priority > 1000) {
    err(e, n, "Priority must be 0–1000");
    return 0;
  }
  if (s->process_count >= PCB_LIMIT) {
    err(e, n, "256 PCB limit reached; reset to continue");
    return 0;
  }
  PCB *p = &s->pcbs[s->process_count++];
  memset(p, 0, sizeof(*p));
  p->pid = s->next_pid++;
  p->arrival = s->clock;
  p->burst = p->remaining = burst;
  p->first = p->completion = -1;
  p->priority = priority;
  strcpy(p->state, "NEW");
  memcpy(p->name, name, len + 1);
  char m[192];
  snprintf(m, sizeof(m), "Process created P%d: %s; PCB initialized NEW", p->pid,
           p->name);
  log_event(s, m);
  strcpy(p->state, "READY");
  snprintf(m, sizeof(m), "P%d NEW → READY", p->pid);
  log_event(s, m);
  if (!admit(s, p, e, n)) {
    s->process_count--;
    s->next_pid--;
    return 0;
  }
  if (pid)
    *pid = p->pid;
  return 1;
}
int simulation_kill(Simulation *s, int id, char *e, size_t n) {
  PCB *p = find(s, id);
  if (!p) {
    err(e, n, "Unknown PID");
    return 0;
  }
  if (!strcmp(p->state, "TERMINATED")) {
    err(e, n, "Process already terminated");
    return 0;
  }
  rw_stop(&s->concurrency.rw, 1, id);
  rw_stop(&s->concurrency.rw, 0, id);
  file_lock_stop_pid(&s->concurrency.files, id, s->clock);
  if (s->running == id) {
    s->running = -1;
    s->quantum_used = 0;
  } else if (!strcmp(s->algorithm, "FCFS"))
    linked_remove(&s->fcfs, id);
  else if (!strcmp(s->algorithm, "RR"))
    ring_remove(&s->rr, id);
  else if (!strcmp(s->algorithm, "LIFO")) {
    IntStack *t = &s->lifo;
    size_t w = 0;
    for (size_t i = 0; i < t->count; i++)
      if (t->items[i] != id)
        t->items[w++] = t->items[i];
    t->count = w;
  } else
    heap_remove_pid(&s->priority, id);
  char m[128];
  snprintf(m, sizeof(m), "P%d %s → TERMINATED (manually killed)", id, p->state);
  strcpy(p->state, "TERMINATED");
  strcpy(p->reason, "killed");
  p->completion = s->clock;
  log_event(s, m);
  return 1;
}
int simulation_tick(Simulation *s, char *e, size_t n) {
  if (s->clock >= 1000000) {
    err(e, n, "Clock limit reached; reset to continue");
    return 0;
  }
  if (s->running < 0) {
    s->running = dispatch(s);
    s->quantum_used = 0;
    if (s->running >= 0) {
      PCB *p = find(s, s->running);
      if (p) {
        strcpy(p->state, "RUNNING");
        if (p->first < 0)
          p->first = s->clock;
        char m[128];
        snprintf(m, sizeof(m), "P%d READY → RUNNING; dispatched", p->pid);
        log_event(s, m);
      }
    }
  }
  for (size_t i = 0; i < s->process_count; i++)
    if (!strcmp(s->pcbs[i].state, "READY"))
      s->pcbs[i].waiting++;
  if (s->history_count == HISTORY_LIMIT) {
    memmove(s->history, s->history + 1,
            (HISTORY_LIMIT - 1) * sizeof(TickRecord));
    s->history_count--;
  }
  s->history[s->history_count++] = (TickRecord){s->clock, s->running};
  if (s->running < 0) {
    log_event(s, "CPU idle tick");
    s->clock++;
    return 1;
  }
  PCB *p = find(s, s->running);
  if (!p) {
    err(e, n, "Running process missing");
    return 0;
  }
  p->remaining--;
  s->quantum_used++;
  s->busy_ticks++;
  char m[128];
  snprintf(m, sizeof(m), "CPU executed P%d; remaining %d", p->pid,
           p->remaining);
  log_event(s, m);
  s->clock++;
  if (!p->remaining) {
    strcpy(p->state, "TERMINATED");
    strcpy(p->reason, "completed");
    p->completion = s->clock;
    snprintf(m, sizeof(m), "P%d RUNNING → TERMINATED; burst completed", p->pid);
    log_event(s, m);
    s->running = -1;
    s->quantum_used = 0;
  } else if (!strcmp(s->algorithm, "RR") && s->quantum_used == s->quantum) {
    strcpy(p->state, "READY");
    snprintf(m, sizeof(m),
             "Time quantum expired; P%d preempted RUNNING → READY", p->pid);
    log_event(s, m);
    if (!admit(s, p, e, n))
      return 0;
    s->running = -1;
    s->quantum_used = 0;
  }
  return 1;
}
int simulation_demo(Simulation *s, char *e, size_t n) {
  if (s->process_count || s->clock) {
    err(e, n, "Reset before loading the demo at time zero");
    return 0;
  }
  return simulation_create(s, "Calculator", 5, 5, NULL, e, n) &&
         simulation_create(s, "Text Editor", 3, 5, NULL, e, n) &&
         simulation_create(s, "Terminal", 4, 5, NULL, e, n);
}

typedef struct {
  char *p;
  size_t left;
} Out;
static void add(Out *o, const char *fmt, ...) {
  if (!o->left)
    return;
  va_list ap;
  va_start(ap, fmt);
  int k = vsnprintf(o->p, o->left, fmt, ap);
  va_end(ap);
  if (k < 0 || (size_t)k >= o->left) {
    o->left = 0;
    return;
  }
  o->p += k;
  o->left -= (size_t)k;
}
static void qstr(Out *o, const char *s) {
  add(o, "\"");
  for (; *s && o->left > 8; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\')
      add(o, "\\%c", c);
    else if (c < 32)
      add(o, "\\u%04x", c);
    else
      add(o, "%c", c);
  }
  add(o, "\"");
}
static void arr_int(Out *o, const int *a, size_t n) {
  add(o, "[");
  for (size_t i = 0; i < n; i++)
    add(o, "%s%d", i ? "," : "", a[i]);
  add(o, "]");
}
int simulation_state_json(const Simulation *s, char *out, size_t cap) {
  if (!s || !out || !cap)
    return 0;
  Out o = {out, cap};
  out[0] = 0;
  add(&o, "{\"clock\":%d,\"generation\":%u,\"algorithm\":", s->clock,
      s->generation);
  qstr(&o, s->algorithm);
  add(&o, ",\"quantum\":%d,\"quantumUsed\":%d,\"running\":%d,\"processes\":[",
      s->quantum, s->quantum_used, s->running);
  int term = 0, ready = 0;
  double wait = 0;
  for (size_t i = 0; i < s->process_count; i++) {
    const PCB *p = &s->pcbs[i];
    if (!strcmp(p->state, "TERMINATED"))
      term++;
    if (!strcmp(p->state, "READY"))
      ready++;
    wait += p->waiting;
    add(&o, "%s{\"pid\":%d,\"name\":", i ? "," : "", p->pid);
    qstr(&o, p->name);
    add(&o,
        ",\"arrival\":%d,\"burst\":%d,\"remaining\":%d,\"state\":", p->arrival,
        p->burst, p->remaining);
    qstr(&o, p->state);
    add(&o,
        ",\"first\":%d,\"completion\":%d,\"waiting\":%d,\"priority\":%d,"
        "\"reason\":",
        p->first, p->completion, p->waiting, p->priority);
    qstr(&o, p->reason);
    add(&o, "}");
  }
  add(&o, "],\"queue\":{\"type\":");
  qstr(&o, !strcmp(s->algorithm, "FCFS")   ? "linked"
           : !strcmp(s->algorithm, "RR")   ? "circular"
           : !strcmp(s->algorithm, "LIFO") ? "stack"
                                           : "heap");
  add(&o, ",\"order\":[");
  size_t qc = 0;
  int qfront = -1, qrear = -1;
  if (!strcmp(s->algorithm, "FCFS")) {
    for (QueueNode *n = s->fcfs.head; n; n = n->next) {
      add(&o, "%s%d", qc++ ? "," : "", n->pid);
      if (qfront < 0)
        qfront = n->pid;
      qrear = n->pid;
    }
  } else if (!strcmp(s->algorithm, "RR")) {
    qc = s->rr.count;
    qfront = qc ? (int)s->rr.front : -1;
    qrear = qc ? (int)((s->rr.front + s->rr.count) % s->rr.capacity) : -1;
    for (size_t i = 0; i < qc; i++)
      add(&o, "%s%d", i ? "," : "",
          s->rr.items[(s->rr.front + i) % s->rr.capacity]);
  } else if (!strcmp(s->algorithm, "LIFO")) {
    qc = s->lifo.count;
    qfront = qc ? 0 : -1;
    qrear = qc ? (int)qc : -1;
    for (size_t i = 0; i < qc; i++)
      add(&o, "%s%d", i ? "," : "", s->lifo.items[i]);
  } else {
    qc = s->priority.count;
    qfront = qc ? 0 : -1;
    qrear = qc ? (int)qc - 1 : -1;
    for (size_t i = 0; i < qc; i++)
      add(&o, "%s%d", i ? "," : "", s->priority.items[i].pid);
  }
  add(&o, "],\"front\":%d,\"rear\":%d,\"size\":%lu", qfront, qrear,
      (unsigned long)qc);
  if (!strcmp(s->algorithm, "RR")) {
    add(&o, ",\"capacity\":%lu,\"slots\":[",
        (unsigned long)s->rr.capacity);
    for (size_t i = 0; i < s->rr.capacity; i++)
      add(&o, "%s%d", i ? "," : "", s->rr.items[i]);
    add(&o, "]");
  }
  if (!strcmp(s->algorithm, "LIFO")) {
    add(&o, ",\"stack\":");
    arr_int(&o, s->lifo.items, s->lifo.count);
    add(&o, ",\"top\":%d", qc ? s->lifo.items[qc - 1] : -1);
  }
  if (!strcmp(s->algorithm, "PRIORITY")) {
    add(&o, ",\"heap\":[");
    for (size_t i = 0; i < s->priority.count; i++)
      add(&o, "%s{\"pid\":%d,\"priority\":%d,\"arrival\":%d}", i ? "," : "",
          s->priority.items[i].pid, s->priority.items[i].priority,
          s->priority.items[i].arrival);
    add(&o, "],\"heapOperation\":");
    qstr(&o, s->priority.operation);
    add(&o, ",\"swaps\":[");
    for (size_t i = 0; i < s->priority.swap_count; i++)
      add(&o, "%s[%d,%d]", i ? "," : "", s->priority.swaps[i][0],
          s->priority.swaps[i][1]);
    add(&o, "]");
  }
  add(&o, "},\"history\":[");
  for (size_t i = 0; i < s->history_count; i++)
    add(&o, "%s{\"time\":%d,\"pid\":%d}", i ? "," : "", s->history[i].time,
        s->history[i].pid);
  add(&o, "],\"events\":[");
  for (size_t i = 0; i < s->event_count; i++) {
    add(&o, "%s{\"id\":%d,\"time\":%d,\"message\":", i ? "," : "",
        s->events[i].id, s->events[i].time);
    qstr(&o, s->events[i].message);
    add(&o, "}");
  }
  add(&o,
      "],\"metrics\":{\"ready\":%d,\"terminated\":%d,\"busyTicks\":%d,"
      "\"utilization\":%.2f,\"averageWaiting\":%.2f}}",
      ready, term, s->busy_ticks,
      s->clock ? 100.0 * s->busy_ticks / s->clock : 0.0,
      s->process_count ? wait / s->process_count : 0.0);
  return o.left != 0;
}
