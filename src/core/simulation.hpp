#pragma once
#include "../structures/queues.hpp"
#include "json.hpp"
#include <deque>
#include <map>
#include <string>
using json = nlohmann::json;
struct PCB {
  int pid, arrival, burst, remaining;
  std::string name, state = "NEW";
  int first = -1, completion = -1, waiting = 0;
  std::string reason;
  PCB(int p, int a, int b, std::string n)
      : pid(p), arrival(a), burst(b), remaining(b), name(std::move(n)) {}
};
class Simulation {
  LinkedQueue linked;
  CircularQueue circular;
  std::map<int, PCB> processes;
  std::deque<json> events, history;
  int clock_ = 0, nextPid = 101, running = -1, used = 0, quantum = 2, busy = 0;
  unsigned long generation = 0, sequence = 0;
  std::string algorithm = "FCFS";
  void log(std::string message);
  void enqueue(int pid);
  int dequeue();

public:
  void reset();
  void configure(const std::string &a, int q);
  int create(const std::string &name, int burst);
  void kill(int pid);
  void tick();
  void demo();
  json state() const;
};
