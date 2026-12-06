#include "simulation.hpp"
#include <algorithm>
void Simulation::log(std::string m) {
  events.push_back({{"id", ++sequence}, {"time", clock_}, {"message", m}});
  if (events.size() > 500)
    events.pop_front();
}
void Simulation::enqueue(int p) {
  if (algorithm == "FCFS")
    linked.enqueue(p);
  else
    circular.enqueue(p);
  log("enqueue(P" + std::to_string(p) + ") — admitted to ready queue");
}
int Simulation::dequeue() {
  int p = algorithm == "FCFS" ? linked.dequeue() : circular.dequeue();
  if (p != -1)
    log("dequeue() → P" + std::to_string(p));
  return p;
}
void Simulation::reset() {
  linked.clear();
  circular = CircularQueue();
  processes.clear();
  events.clear();
  history.clear();
  clock_ = 0;
  nextPid = 101;
  running = -1;
  used = busy = 0;
  ++generation;
  log("Simulation reset; scheduler retained");
}
void Simulation::configure(const std::string &a, int q) {
  if (a != "FCFS" && a != "RR")
    throw std::invalid_argument("Algorithm must be FCFS or RR");
  if (q < 1 || q > 100)
    throw std::invalid_argument("Quantum must be 1–100");
  if (!processes.empty())
    throw std::logic_error("Reset before changing the scheduler");
  algorithm = a;
  quantum = q;
  log("Scheduler configured: " + a + ", quantum " + std::to_string(q));
}
int Simulation::create(const std::string &name, int burst) {
  if (name.empty() || name.size() > 60 ||
      name.find_first_not_of(" \t\r\n") == std::string::npos)
    throw std::invalid_argument("Name must contain 1–60 bytes of text");
  for (unsigned char c : name)
    if (c < 32)
      throw std::invalid_argument("Name cannot contain control characters");
  if (burst < 1 || burst > 1000)
    throw std::invalid_argument("Burst must be 1–1000 ticks");
  if (processes.size() >= 256)
    throw std::logic_error("256 PCB limit reached; reset to continue");
  int p = nextPid++;
  processes.emplace(p, PCB{p, clock_, burst, name});
  log("Process created P" + std::to_string(p) + ": " + name +
      "; PCB initialized NEW");
  processes.at(p).state = "READY";
  log("P" + std::to_string(p) + " NEW → READY");
  enqueue(p);
  return p;
}
void Simulation::kill(int p) {
  auto it = processes.find(p);
  if (it == processes.end())
    throw std::out_of_range("Unknown PID");
  auto &x = it->second;
  if (x.state == "TERMINATED")
    throw std::logic_error("Process already terminated");
  if (running == p) {
    running = -1;
    used = 0;
  } else {
    if (algorithm == "FCFS")
      linked.remove(p);
    else
      circular.remove(p);
    log("remove(P" + std::to_string(p) + ") from ready queue");
  }
  log("P" + std::to_string(p) + " " + x.state +
      " → TERMINATED (manually killed)");
  x.state = "TERMINATED";
  x.completion = clock_;
  x.reason = "killed";
}
void Simulation::tick() {
  if (clock_ >= 1000000)
    throw std::logic_error("Clock limit reached; reset to continue");
  if (running == -1) {
    running = dequeue();
    used = 0;
    if (running != -1) {
      auto &p = processes.at(running);
      p.state = "RUNNING";
      if (p.first < 0)
        p.first = clock_;
      log("P" + std::to_string(running) + " READY → RUNNING; dispatched");
    }
  }
  for (auto &entry : processes)
    if (entry.second.state == "READY")
      ++entry.second.waiting;
  history.push_back({{"time", clock_}, {"pid", running}});
  if (history.size() > 2000)
    history.pop_front();
  if (running == -1) {
    log("CPU idle tick");
    ++clock_;
    return;
  }
  auto &p = processes.at(running);
  --p.remaining;
  ++used;
  ++busy;
  log("CPU executed P" + std::to_string(running) + "; remaining " +
      std::to_string(p.remaining));
  ++clock_;
  if (p.remaining == 0) {
    p.state = "TERMINATED";
    p.completion = clock_;
    p.reason = "completed";
    log("P" + std::to_string(running) +
        " RUNNING → TERMINATED; burst completed");
    running = -1;
    used = 0;
  } else if (algorithm == "RR" && used == quantum) {
    log("Time quantum expired; P" + std::to_string(running) +
        " preempted RUNNING → READY");
    p.state = "READY";
    enqueue(running);
    running = -1;
    used = 0;
  }
}
void Simulation::demo() {
  if (!processes.empty() || clock_ != 0)
    throw std::logic_error("Reset before loading the demo at time zero");
  create("Calculator", 5);
  create("Text Editor", 3);
  create("Terminal", 4);
}
json Simulation::state() const {
  json ps = json::array();
  int terminated = 0;
  double waiting = 0;
  for (const auto &entry : processes) {
    auto &p = entry.second;
    terminated += p.state == "TERMINATED";
    waiting += p.waiting;
    ps.push_back({{"pid", p.pid},
                  {"name", p.name},
                  {"arrival", p.arrival},
                  {"burst", p.burst},
                  {"remaining", p.remaining},
                  {"state", p.state},
                  {"first", p.first},
                  {"completion", p.completion},
                  {"waiting", p.waiting},
                  {"reason", p.reason}});
  }
  auto order = algorithm == "FCFS" ? linked.values() : circular.values();
  json queue = {
      {"type", algorithm == "FCFS" ? "linked" : "circular"},
      {"order", order},
      {"front", algorithm == "FCFS" ? linked.peek() : circular.front()},
      {"rear", algorithm == "FCFS" ? linked.rear() : circular.rear()},
      {"size", order.size()}};
  if (algorithm == "RR") {
    queue["capacity"] = circular.capacity();
    queue["slots"] = circular.slots();
  }
  return {{"clock", clock_},
          {"generation", generation},
          {"algorithm", algorithm},
          {"quantum", quantum},
          {"quantumUsed", used},
          {"running", running},
          {"processes", ps},
          {"queue", queue},
          {"history", history},
          {"events", events},
          {"metrics",
           {{"ready", order.size()},
            {"terminated", terminated},
            {"busyTicks", busy},
            {"utilization", clock_ ? 100.0 * busy / clock_ : 0},
            {"averageWaiting",
             processes.empty() ? 0 : waiting / processes.size()}}}};
}
