#include "core/concurrency.h"
#include "core/simulation.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int checks;
#define CHECK(x)                                                               \
  do {                                                                         \
    assert(x);                                                                 \
    checks++;                                                                  \
  } while (0)
static void stack_heap_tests(void) {
  IntStack s;
  CHECK(stack_init(&s));
  CHECK(stack_is_empty(&s));
  CHECK(stack_push(&s, 3));
  CHECK(stack_push(&s, 8));
  int v;
  CHECK(stack_peek(&s, &v) && v == 8);
  CHECK(stack_pop(&s, &v) && v == 8);
  CHECK(stack_pop(&s, &v) && v == 3);
  CHECK(!stack_pop(&s, &v));
  stack_destroy(&s);
  MinHeap h;
  CHECK(heap_init(&h));
  CHECK(heap_insert(&h, (HeapItem){9, 2, 0}));
  CHECK(heap_insert(&h, (HeapItem){8, 1, 1}));
  CHECK(heap_insert(&h, (HeapItem){4, 1, 1}));
  HeapItem x;
  CHECK(heap_peek(&h, &x) && x.pid == 4);
  CHECK(heap_extract_top(&h, &x) && x.pid == 4);
  CHECK(heap_extract_top(&h, &x) && x.pid == 8);
  CHECK(heap_extract_top(&h, &x) && x.pid == 9);
  CHECK(heap_is_empty(&h));
  heap_destroy(&h);
}
static void schedule(const char *a, const int *expected, size_t count) {
  Simulation s;
  CHECK(simulation_init(&s));
  char e[200];
  CHECK(simulation_configure(&s, a, 2, e, sizeof(e)));
  int p;
  for (size_t i = 0; i < count; i++)
    CHECK(simulation_create(&s, "worker", 1, 4, &p, e, sizeof(e)));
  for (size_t i = 0; i < count; i++) {
    CHECK(simulation_tick(&s, e, sizeof(e)));
    CHECK(s.history[i].pid == expected[i]);
  }
  simulation_destroy(&s);
}
static void scheduler_tests(void) {
  const int fcfs[] = {101, 102, 103}, lifo[] = {103, 102, 101},
            prio[] = {101, 102, 103};
  schedule("FCFS", fcfs, 3);
  schedule("LIFO", lifo, 3);
  schedule("PRIORITY", prio, 3);
  Simulation s;
  CHECK(simulation_init(&s));
  char e[200];
  int p;
  CHECK(simulation_configure(&s, "PRIORITY", 2, e, sizeof(e)));
  CHECK(simulation_create(&s, "low", 1, 8, &p, e, sizeof(e)));
  CHECK(simulation_create(&s, "high", 1, 1, &p, e, sizeof(e)));
  CHECK(simulation_create(&s, "tie", 1, 1, &p, e, sizeof(e)));
  CHECK(simulation_tick(&s, e, sizeof(e)));
  CHECK(s.history[0].pid == 102);
  CHECK(simulation_tick(&s, e, sizeof(e)));
  CHECK(s.history[1].pid == 103);
  CHECK(simulation_tick(&s, e, sizeof(e)));
  CHECK(s.history[2].pid == 101);
  CHECK(s.pcbs[0].completion == 3);
  CHECK(simulation_reset(&s, e, sizeof(e)));
  CHECK(!s.process_count && s.clock == 0);
  simulation_destroy(&s);
}
static void check_rw_invariants(const ReadersWritersLab *l) {
  int readers = 0, writers = 0;
  for (size_t i = 0; i < l->reader_count; i++)
    readers += l->readers[i].state == 2;
  for (size_t i = 0; i < l->writer_count; i++)
    writers += l->writers[i].state == 2;
  CHECK(readers == l->active_readers);
  CHECK(writers == (l->writer_active ? 1 : 0));
  CHECK(!(readers && writers));
  CHECK(l->active_readers >= 0 && l->active_readers <= (int)RW_MAX);
}
static void check_fork_owners(const DiningLab *l) {
  for (int f = 0; f < 5; f++)
    if (l->fork_owner[f] >= 0) {
      int p = l->fork_owner[f];
      CHECK(p < 5);
      CHECK(l->held[p][f == p ? 0 : 1]);
    }
  for (int p = 0; p < 5; p++) {
    if (l->held[p][0])
      CHECK(l->fork_owner[p] == p);
    if (l->held[p][1])
      CHECK(l->fork_owner[(p + 1) % 5] == p);
    if (l->state[p] == 2)
      CHECK(l->held[p][0] && l->held[p][1]);
  }
}
static int event_at(const LabEvent *events, size_t count, const char *kind,
                    int line) {
  for (size_t i = 0; i < count; i++)
    if (events[i].line == line && !strcmp(events[i].kind, kind))
      return 1;
  return 0;
}
static void concurrency_tests(void) {
  ConcurrencyLab c;
  concurrency_init(&c);
  char e[80];
  rw_reset(&c.rw, 0);
  CHECK(rw_start(&c.rw, 1, e, sizeof(e)));
  CHECK(rw_start(&c.rw, 1, e, sizeof(e)));
  CHECK(rw_start(&c.rw, 0, e, sizeof(e)));
  CHECK(c.rw.events[2].line == 2 && !strcmp(c.rw.events[2].kind, "wait"));
  rw_step(&c.rw);
  CHECK(c.rw.writer_active && c.rw.active_readers == 0);
  CHECK(c.rw.active_line == 13 &&
        !strcmp(c.rw.active_event, "critical_section"));
  CHECK(event_at(c.rw.events, c.rw.event_count, "lock_acquire", 12));
  check_rw_invariants(&c.rw);
  rw_step(&c.rw);
  CHECK(c.rw.writer_active && c.rw.active_readers == 0);
  rw_step(&c.rw);
  rw_step(&c.rw);
  CHECK(!c.rw.writer_active && c.rw.completed_writes == 1);
  CHECK(c.rw.active_line == 15 && !strcmp(c.rw.active_event, "lock_release"));
  CHECK(event_at(c.rw.events, c.rw.event_count, "lock_release", 15));
  check_rw_invariants(&c.rw);
  rw_step(&c.rw);
  CHECK(c.rw.active_readers == 2 && !c.rw.writer_active);
  CHECK(c.rw.active_line == 9 &&
        !strcmp(c.rw.active_event, "critical_section"));
  CHECK(event_at(c.rw.events, c.rw.event_count, "mutex_acquire", 5));
  CHECK(event_at(c.rw.events, c.rw.event_count, "mutex_release", 7));
  CHECK(event_at(c.rw.events, c.rw.event_count, "lock_acquire", 8));
  CHECK(event_at(c.rw.events, c.rw.event_count, "critical_section", 9));
  check_rw_invariants(&c.rw);
  rw_reset(&c.rw, 1);
  CHECK(rw_start(&c.rw, 1, e, sizeof(e)));
  CHECK(rw_start(&c.rw, 0, e, sizeof(e)));
  rw_step(&c.rw);
  CHECK(c.rw.active_readers == 1 && !c.rw.writer_active);
  check_rw_invariants(&c.rw);
  rw_reset(&c.rw, 0);
  CHECK(rw_start(&c.rw, 1, e, sizeof(e)));
  CHECK(rw_start(&c.rw, 1, e, sizeof(e)));
  rw_step(&c.rw);
  CHECK(c.rw.active_readers == 2);
  CHECK(!c.rw.writer_active);
  check_rw_invariants(&c.rw);
  CHECK(c.rw.events[c.rw.event_count - 1].line == 9);
  dining_reset(&c.dining, 0);
  dining_start(&c.dining, -1);
  dining_step(&c.dining);
  check_fork_owners(&c.dining);
  for (int f = 0; f < 5; f++)
    CHECK(c.dining.fork_owner[f] >= 0);
  CHECK(event_at(c.dining.events, c.dining.event_count, "lock_acquire", 6));
  CHECK(event_at(c.dining.events, c.dining.event_count, "wait", 11));
  dining_step(&c.dining);
  CHECK(c.dining.deadlock);
  CHECK(c.dining.active_line == 13 &&
        !strcmp(c.dining.active_event, "deadlock"));
  for (int i = 0; i < 5; i++)
    CHECK(c.dining.state[i] != 2);
  check_fork_owners(&c.dining);
  dining_reset(&c.dining, 1);
  dining_start(&c.dining, -1);
  for (int t = 0; t < 40; t++) {
    dining_step(&c.dining);
    CHECK(!c.dining.deadlock);
    check_fork_owners(&c.dining);
  }
  int meals = 0;
  for (int i = 0; i < 5; i++)
    meals += c.dining.meals[i];
  CHECK(meals > 0);
  CHECK(event_at(c.dining.events, c.dining.event_count, "lock_acquire", 8));
  CHECK(
      event_at(c.dining.events, c.dining.event_count, "critical_section", 10));
  CHECK(event_at(c.dining.events, c.dining.event_count, "lock_release", 2));
}
static void file_lock_tests(void) {
  FileLockManager manager;
  file_locks_reset(&manager, 0);
  char error[128], json[8192];
  CHECK(file_lock_request(&manager, 201, "/notes.txt", 1, 0, error,
                          sizeof(error)));
  CHECK(manager.actors[0].state == 1); /* FILE_READING */
  CHECK(file_lock_request(&manager, 202, "/notes.txt", 1, 0, error,
                          sizeof(error)));
  CHECK(manager.actors[1].state == 1);
  CHECK(file_lock_request(&manager, 203, "/notes.txt", 0, 0, error,
                          sizeof(error)));
  CHECK(manager.actors[2].state == 0); /* writer waits under active readers */
  CHECK(file_lock_release(&manager, 201, 1, error, sizeof(error)));
  CHECK(manager.actors[2].state == 0);
  CHECK(file_lock_release(&manager, 202, 2, error, sizeof(error)));
  CHECK(manager.actors[2].state == 2); /* waiting writer is granted */
  CHECK(file_lock_request(&manager, 204, "/other.txt", 0, 2, error,
                          sizeof(error)));
  size_t other_index = 0;
  while (other_index < manager.actor_count &&
         manager.actors[other_index].pid != 204)
    other_index++;
  CHECK(other_index < manager.actor_count &&
        manager.actors[other_index].state == 2);
  CHECK(file_locks_state_json(&manager, json, sizeof(json)));
  CHECK(strstr(json, "writer_preference") && strstr(json, "/other.txt"));
  file_lock_stop_pid(&manager, 203, 3);
  CHECK(manager.actors[2].state == 3); /* stopped owners release their lock */
}
static void queue_edge_tests(void) {
  LinkedQueue q;
  int pid;
  CHECK(linked_init(&q));
  CHECK(linked_push(&q, 10));
  CHECK(linked_push(&q, 20));
  CHECK(linked_push(&q, 30));
  CHECK(linked_remove(&q, 20));
  CHECK(q.count == 2 && q.tail->pid == 30);
  CHECK(linked_remove(&q, 30));
  CHECK(q.tail->pid == 10 && !q.head->next);
  CHECK(linked_pop(&q, &pid) && pid == 10);
  CHECK(!q.head && !q.tail && q.count == 0);
  linked_destroy(&q);
  RingQueue r;
  CHECK(ring_init(&r, 3));
  CHECK(ring_push(&r, 1));
  CHECK(ring_push(&r, 2));
  CHECK(ring_push(&r, 3));
  CHECK(ring_pop(&r, &pid) && pid == 1);
  CHECK(ring_push(&r, 4));
  CHECK(r.items[0] == 4);
  CHECK(ring_remove(&r, 3));
  CHECK(ring_pop(&r, &pid) && pid == 2);
  CHECK(ring_pop(&r, &pid) && pid == 4);
  CHECK(!ring_pop(&r, &pid));
  CHECK(ring_push(&r, 5));
  CHECK(ring_push(&r, 6));
  CHECK(ring_push(&r, 7));
  CHECK(ring_push(&r, 8));
  CHECK(r.capacity == 6 && r.front == 0);
  ring_destroy(&r);
  MinHeap h;
  CHECK(heap_init(&h));
  CHECK(heap_insert(&h, (HeapItem){1, 1, 0}));
  CHECK(heap_insert(&h, (HeapItem){2, 2, 0}));
  CHECK(heap_insert(&h, (HeapItem){3, 3, 0}));
  CHECK(heap_insert(&h, (HeapItem){4, 4, 0}));
  CHECK(heap_insert(&h, (HeapItem){5, 5, 0}));
  CHECK(heap_remove_pid(&h, 2));
  CHECK(!heap_remove_pid(&h, 99));
  HeapItem item;
  int last = 0;
  while (heap_extract_top(&h, &item)) {
    CHECK(item.priority > last);
    last = item.priority;
  }
  heap_destroy(&h);
}
int main(void) {
  stack_heap_tests();
  queue_edge_tests();
  scheduler_tests();
  concurrency_tests();
  file_lock_tests();
  printf("PASS: %d C unit assertions\n", checks);
  return 0;
}
