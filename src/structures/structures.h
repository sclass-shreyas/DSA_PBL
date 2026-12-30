#ifndef OSCOPE_STRUCTURES_H
#define OSCOPE_STRUCTURES_H

#include <stddef.h>

typedef struct {
  int *items;
  size_t count, capacity;
} IntStack;
typedef struct {
  int pid, priority, arrival;
} HeapItem;
typedef struct {
  HeapItem *items;
  size_t count, capacity;
  int swaps[16][2];
  size_t swap_count;
  char operation[16];
} MinHeap;
typedef struct QueueNode {
  int pid;
  struct QueueNode *next;
} QueueNode;
typedef struct {
  QueueNode *head, *tail;
  size_t count;
} LinkedQueue;
typedef struct {
  int *items;
  size_t count, capacity, front;
} RingQueue;

int stack_init(IntStack *stack);
int stack_push(IntStack *stack, int value);
int stack_pop(IntStack *stack, int *value);
int stack_peek(const IntStack *stack, int *value);
int stack_is_empty(const IntStack *stack);
size_t stack_size(const IntStack *stack);
void stack_clear(IntStack *stack);
void stack_destroy(IntStack *stack);

int heap_init(MinHeap *heap);
int heap_insert(MinHeap *heap, HeapItem item);
int heap_extract_top(MinHeap *heap, HeapItem *item);
int heap_remove_pid(MinHeap *heap, int pid);
int heap_peek(const MinHeap *heap, HeapItem *item);
int heap_is_empty(const MinHeap *heap);
size_t heap_size(const MinHeap *heap);
void heapify_up(MinHeap *heap, size_t index);
void heapify_down(MinHeap *heap, size_t index);
void heap_clear(MinHeap *heap);
void heap_destroy(MinHeap *heap);

int linked_init(LinkedQueue *queue);
int linked_push(LinkedQueue *queue, int pid);
int linked_pop(LinkedQueue *queue, int *pid);
int linked_remove(LinkedQueue *queue, int pid);
void linked_clear(LinkedQueue *queue);
void linked_destroy(LinkedQueue *queue);

int ring_init(RingQueue *queue, size_t capacity);
int ring_push(RingQueue *queue, int pid);
int ring_pop(RingQueue *queue, int *pid);
int ring_remove(RingQueue *queue, int pid);
void ring_clear(RingQueue *queue);
void ring_destroy(RingQueue *queue);

#endif
