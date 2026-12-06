#ifndef OSCOPE_SIMULATION_H
#define OSCOPE_SIMULATION_H
#include "../structures/structures.h"
#include "filesystem.h"
#include "concurrency.h"
#include <stddef.h>

#define PCB_LIMIT 256
#define EVENT_LIMIT 500
#define HISTORY_LIMIT 2000
typedef struct { int pid,arrival,burst,remaining,first,completion,waiting,priority; char name[61],state[16],reason[16]; } PCB;
typedef struct { int time,pid; } TickRecord;
typedef struct { int id,time; char message[192]; } Event;
typedef struct {
  PCB pcbs[PCB_LIMIT]; size_t process_count;
  Event events[EVENT_LIMIT]; size_t event_count;
  TickRecord history[HISTORY_LIMIT]; size_t history_count;
  LinkedQueue fcfs; RingQueue rr; IntStack lifo; MinHeap priority;
  FileSystem filesystem;
  ConcurrencyLab concurrency;
  int clock,next_pid,running,quantum,quantum_used,busy_ticks;
  unsigned generation,sequence; char algorithm[16];
} Simulation;

int simulation_init(Simulation *s);
void simulation_destroy(Simulation *s);
int simulation_reset(Simulation *s,char *error,size_t cap);
int simulation_configure(Simulation *s,const char *algorithm,int quantum,char *error,size_t cap);
int simulation_create(Simulation *s,const char *name,int burst,int priority,int *pid,char *error,size_t cap);
int simulation_kill(Simulation *s,int pid,char *error,size_t cap);
int simulation_tick(Simulation *s,char *error,size_t cap);
int simulation_demo(Simulation *s,char *error,size_t cap);
int simulation_state_json(const Simulation *s,char *out,size_t cap);
#endif
