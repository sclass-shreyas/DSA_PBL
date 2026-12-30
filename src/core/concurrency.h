#ifndef OSCOPE_CONCURRENCY_H
#define OSCOPE_CONCURRENCY_H
#include <stddef.h>
#define RW_MAX 8
#define LAB_EVENTS 128
#define FILE_LOCK_ACTORS 128
#define FILE_LOCK_PATH 512
typedef struct { int id,state,remaining; } LabActor;
typedef struct { int id,time,line; char kind[24],text[128]; } LabEvent;
typedef struct {
  int clock,reader_preference,active_readers,writer_active,next_reader,next_writer;
  int completed_reads,completed_writes,active_line,mutex_held;
  char active_event[24];
  LabActor readers[RW_MAX],writers[RW_MAX]; size_t reader_count,writer_count;
  int reader_queue[RW_MAX],writer_queue[RW_MAX]; size_t rq_count,wq_count;
  LabEvent events[LAB_EVENTS]; size_t event_count; unsigned sequence;
} ReadersWritersLab;
typedef struct {
  int clock,resource_order,deadlock,active_line,meals[5],state[5];
  char active_event[24];
  int fork_owner[5],held[5][2],remaining[5],blocked_on[5];
  LabEvent events[LAB_EVENTS]; size_t event_count; unsigned sequence;
} DiningLab;
typedef struct { int pid,reader,state; char path[FILE_LOCK_PATH]; } FileLockActor;
typedef struct {
  int reader_preference;
  FileLockActor actors[FILE_LOCK_ACTORS]; size_t actor_count;
  LabEvent events[LAB_EVENTS]; size_t event_count; unsigned sequence;
} FileLockManager;
typedef struct { ReadersWritersLab rw; DiningLab dining; FileLockManager files; } ConcurrencyLab;
void concurrency_init(ConcurrencyLab *lab);
void rw_reset(ReadersWritersLab *lab,int reader_preference);
int rw_start(ReadersWritersLab *lab,int reader,char *error,size_t cap);
int rw_start_as(ReadersWritersLab *lab,int reader,int process_id,char *error,size_t cap);
void rw_step(ReadersWritersLab *lab);
void rw_stop(ReadersWritersLab *lab,int reader,int id);
int rw_state_json(const ReadersWritersLab *lab,char *out,size_t cap);
void file_locks_reset(FileLockManager *manager,int reader_preference);
int file_lock_request(FileLockManager *manager,int pid,const char *path,int reader,int clock,char *error,size_t cap);
int file_lock_release(FileLockManager *manager,int pid,int clock,char *error,size_t cap);
void file_lock_stop_pid(FileLockManager *manager,int pid,int clock);
int file_locks_state_json(const FileLockManager *manager,char *out,size_t cap);
void dining_reset(DiningLab *lab,int resource_order);
void dining_start(DiningLab *lab,int id);
void dining_stop(DiningLab *lab,int id);
void dining_step(DiningLab *lab);
int dining_state_json(const DiningLab *lab,char *out,size_t cap);
#endif
