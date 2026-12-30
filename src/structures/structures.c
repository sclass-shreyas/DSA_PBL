#include "structures.h"
#include <stdlib.h>
#include <string.h>

static int grow(void **data, size_t *capacity, size_t count, size_t width) {
  size_t next = *capacity ? *capacity * 2 : 8;
  if (next < count + 1 || next > ((size_t)-1) / width)
    return 0;
  void *p = realloc(*data, next * width);
  if (!p)
    return 0;
  *data = p;
  *capacity = next;
  return 1;
}
int stack_init(IntStack *s) {
  if (!s)
    return 0;
  memset(s, 0, sizeof(*s));
  return 1;
}
int stack_push(IntStack *s, int v) {
  if (!s)
    return 0;
  if (s->count == s->capacity &&
      !grow((void **)&s->items, &s->capacity, s->count, sizeof(int)))
    return 0;
  s->items[s->count++] = v;
  return 1;
}
int stack_pop(IntStack *s, int *v) {
  if (!s || !v || !s->count)
    return 0;
  *v = s->items[--s->count];
  return 1;
}
int stack_peek(const IntStack *s, int *v) {
  if (!s || !v || !s->count)
    return 0;
  *v = s->items[s->count - 1];
  return 1;
}
int stack_is_empty(const IntStack *s) { return !s || s->count == 0; }
size_t stack_size(const IntStack *s) { return s ? s->count : 0; }
void stack_clear(IntStack *s) {
  if (s)
    s->count = 0;
}
void stack_destroy(IntStack *s) {
  if (s) {
    free(s->items);
    memset(s, 0, sizeof(*s));
  }
}

static int before(HeapItem a, HeapItem b) {
  return a.priority < b.priority ||
         (a.priority == b.priority &&
          (a.arrival < b.arrival || (a.arrival == b.arrival && a.pid < b.pid)));
}
int heap_init(MinHeap *h) {
  if (!h)
    return 0;
  memset(h, 0, sizeof(*h));
  return 1;
}
static void heap_swap(MinHeap *h, size_t a, size_t b) {
  HeapItem t = h->items[a];
  h->items[a] = h->items[b];
  h->items[b] = t;
  if (h->swap_count < 16) {
    h->swaps[h->swap_count][0] = (int)a;
    h->swaps[h->swap_count][1] = (int)b;
    h->swap_count++;
  }
}
void heapify_up(MinHeap *h, size_t i) {
  while (i) {
    size_t p = (i - 1) / 2;
    if (!before(h->items[i], h->items[p]))
      break;
    heap_swap(h, i, p);
    i = p;
  }
}
void heapify_down(MinHeap *h, size_t i) {
  for (;;) {
    size_t l = i * 2 + 1, r = l + 1, m = i;
    if (l < h->count && before(h->items[l], h->items[m]))
      m = l;
    if (r < h->count && before(h->items[r], h->items[m]))
      m = r;
    if (m == i)
      break;
    heap_swap(h, i, m);
    i = m;
  }
}
int heap_insert(MinHeap *h, HeapItem x) {
  if (!h)
    return 0;
  if (h->count == h->capacity &&
      !grow((void **)&h->items, &h->capacity, h->count, sizeof(HeapItem)))
    return 0;
  h->swap_count = 0;
  strcpy(h->operation, "insert");
  h->items[h->count] = x;
  heapify_up(h, h->count++);
  return 1;
}
int heap_extract_top(MinHeap *h, HeapItem *x) {
  if (!h || !x || !h->count)
    return 0;
  h->swap_count = 0;
  strcpy(h->operation, "extract");
  *x = h->items[0];
  h->items[0] = h->items[--h->count];
  if (h->count)
    heapify_down(h, 0);
  return 1;
}
int heap_remove_pid(MinHeap *h, int pid) {
  if (!h)
    return 0;
  for (size_t i = 0; i < h->count; i++)
    if (h->items[i].pid == pid) {
      h->items[i] = h->items[--h->count];
      if (i < h->count) {
        if (i && before(h->items[i], h->items[(i - 1) / 2]))
          heapify_up(h, i);
        else
          heapify_down(h, i);
      }
      return 1;
    }
  return 0;
}
int heap_peek(const MinHeap *h, HeapItem *x) {
  if (!h || !x || !h->count)
    return 0;
  *x = h->items[0];
  return 1;
}
int heap_is_empty(const MinHeap *h) { return !h || !h->count; }
size_t heap_size(const MinHeap *h) { return h ? h->count : 0; }
void heap_clear(MinHeap *h) {
  if (h) {
    h->count = 0;
    h->swap_count = 0;
    h->operation[0] = 0;
  }
}
void heap_destroy(MinHeap *h) {
  if (h) {
    free(h->items);
    memset(h, 0, sizeof(*h));
  }
}

int linked_init(LinkedQueue *q) {
  if (!q)
    return 0;
  memset(q, 0, sizeof(*q));
  return 1;
}
int linked_push(LinkedQueue *q, int p) {
  if (!q)
    return 0;
  QueueNode *n = (QueueNode *)malloc(sizeof(*n));
  if (!n)
    return 0;
  n->pid = p;
  n->next = NULL;
  if (q->tail)
    q->tail->next = n;
  else
    q->head = n;
  q->tail = n;
  q->count++;
  return 1;
}
int linked_pop(LinkedQueue *q, int *p) {
  if (!q || !p || !q->head)
    return 0;
  QueueNode *n = q->head;
  *p = n->pid;
  q->head = n->next;
  if (!q->head)
    q->tail = NULL;
  free(n);
  q->count--;
  return 1;
}
int linked_remove(LinkedQueue *q, int p) {
  if (!q)
    return 0;
  QueueNode *prev = NULL, *n = q->head;
  while (n) {
    if (n->pid == p) {
      if (prev)
        prev->next = n->next;
      else
        q->head = n->next;
      if (q->tail == n)
        q->tail = prev;
      free(n);
      q->count--;
      return 1;
    }
    prev = n;
    n = n->next;
  }
  return 0;
}
void linked_clear(LinkedQueue *q) {
  if (!q)
    return;
  int p;
  while (linked_pop(q, &p)) {
  }
}
void linked_destroy(LinkedQueue *q) {
  if (q)
    linked_clear(q);
}

int ring_init(RingQueue *q, size_t n) {
  if (!q || !n)
    return 0;
  memset(q, 0, sizeof(*q));
  q->items = (int *)malloc(n * sizeof(int));
  if (!q->items)
    return 0;
  q->capacity = n;
  for (size_t i = 0; i < n; i++)
    q->items[i] = -1;
  return 1;
}
static int ring_grow(RingQueue *q) {
  size_t n = q->capacity * 2;
  if (n < q->capacity || n > ((size_t)-1) / sizeof(int))
    return 0;
  int *p = (int *)malloc(n * sizeof(int));
  if (!p)
    return 0;
  for (size_t i = 0; i < q->count; i++)
    p[i] = q->items[(q->front + i) % q->capacity];
  for (size_t i = q->count; i < n; i++)
    p[i] = -1;
  free(q->items);
  q->items = p;
  q->capacity = n;
  q->front = 0;
  return 1;
}
int ring_push(RingQueue *q, int p) {
  if (!q || !q->items)
    return 0;
  if (q->count == q->capacity && !ring_grow(q))
    return 0;
  q->items[(q->front + q->count) % q->capacity] = p;
  q->count++;
  return 1;
}
int ring_pop(RingQueue *q, int *p) {
  if (!q || !p || !q->count)
    return 0;
  *p = q->items[q->front];
  q->items[q->front] = -1;
  q->front = (q->front + 1) % q->capacity;
  q->count--;
  return 1;
}
int ring_remove(RingQueue *q, int p) {
  if (!q)
    return 0;
  for (size_t i = 0; i < q->count; i++)
    if (q->items[(q->front + i) % q->capacity] == p) {
      for (size_t j = i; j + 1 < q->count; j++)
        q->items[(q->front + j) % q->capacity] =
            q->items[(q->front + j + 1) % q->capacity];
      q->items[(q->front + q->count - 1) % q->capacity] = -1;
      q->count--;
      return 1;
    }
  return 0;
}
void ring_clear(RingQueue *q) {
  if (!q || !q->items)
    return;
  q->front = q->count = 0;
  for (size_t i = 0; i < q->capacity; i++)
    q->items[i] = -1;
}
void ring_destroy(RingQueue *q) {
  if (q) {
    free(q->items);
    memset(q, 0, sizeof(*q));
  }
}
