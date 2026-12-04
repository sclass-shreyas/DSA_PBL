#include "core/simulation.hpp"
#include <iostream>
#include <set>
#include <stdexcept>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw std::runtime_error(std::string("FAILED line ") +                   \
                               std::to_string(__LINE__) + ": " #x);            \
    ++checks;                                                                  \
  } while (false)
int checks = 0;
template <class Q> void queueTests(Q &q) {
  CHECK(q.empty());
  CHECK(q.peek() == -1);
  CHECK(q.dequeue() == -1);
  q.enqueue(1);
  q.enqueue(2);
  q.enqueue(3);
  CHECK(q.peek() == 1);
  CHECK(q.remove(2));
  CHECK(q.values() == std::vector<int>({1, 3}));
  CHECK(!q.remove(99));
  CHECK(q.remove(3));
  CHECK(q.dequeue() == 1);
  CHECK(q.empty());
  q.enqueue(4);
  CHECK(q.remove(4));
  CHECK(q.empty());
}
void invariant(const json &s) {
  std::set<int> ready;
  for (auto p : s["queue"]["order"]) {
    CHECK(ready.insert(p.get<int>()).second);
  }
  int running = 0;
  for (auto p : s["processes"]) {
    CHECK(p["remaining"].get<int>() >= 0);
    if (p["state"] == "READY")
      CHECK(ready.count(p["pid"]) == 1);
    else
      CHECK(ready.count(p["pid"]) == 0);
    if (p["state"] == "RUNNING") {
      running++;
      CHECK(p["pid"] == s["running"]);
    }
  }
  CHECK(running <= 1);
  CHECK((running == 0) == (s["running"] == -1));
}
int main() {
  try {
    LinkedQueue l;
    queueTests(l);
    CHECK(l.rear() == -1);
    CircularQueue c(3);
    queueTests(c);
    c.clear();
    for (int i = 0; i < 3; ++i)
      c.enqueue(i);
    CHECK(c.rear() == 0);
    CHECK(c.dequeue() == 0);
    c.enqueue(3);
    CHECK(c.front() == 1);
    CHECK(c.rear() == 1);
    CHECK(c.values() == std::vector<int>({1, 2, 3}));
    CHECK(c.remove(2));
    CHECK(c.values() == std::vector<int>({1, 3}));
    c.enqueue(4);
    c.enqueue(5);
    CHECK(c.capacity() == 6);
    CHECK(c.values() == std::vector<int>({1, 3, 4, 5}));
    Simulation s;
    s.demo();
    for (int i = 0; i < 12; ++i) {
      s.tick();
      invariant(s.state());
    }
    auto a = s.state();
    std::vector<int> expected = {101, 101, 101, 101, 101, 102,
                                 102, 102, 103, 103, 103, 103};
    for (int i = 0; i < 12; ++i)
      CHECK(a["history"][i]["pid"] == expected[i]);
    CHECK(a["processes"][0]["completion"] == 5);
    CHECK(a["processes"][1]["waiting"] == 5);
    CHECK(a["processes"][2]["waiting"] == 8);
    s.reset();
    s.configure("RR", 2);
    s.demo();
    for (int i = 0; i < 12; ++i) {
      s.tick();
      invariant(s.state());
    }
    a = s.state();
    expected = {101, 101, 102, 102, 103, 103, 101, 101, 102, 103, 103, 101};
    for (int i = 0; i < 12; ++i)
      CHECK(a["history"][i]["pid"] == expected[i]);
    CHECK(a["processes"][0]["completion"] == 12);
    CHECK(a["processes"][1]["completion"] == 9);
    CHECK(a["processes"][2]["completion"] == 11);
    CHECK(a["processes"][0]["waiting"] == 7);
    s.reset();
    s.tick();
    CHECK(s.state()["history"][0]["pid"] == -1);
    CHECK(s.state()["clock"] == 1);
    s.create("One", 1);
    s.tick();
    CHECK(s.state()["processes"][0]["completion"] == 2);
    CHECK(s.state()["running"] == -1);
    s.reset();
    s.create("Running", 8);
    s.create("Ready", 4);
    s.tick();
    s.kill(102);
    CHECK(s.state()["queue"]["size"] == 0);
    s.kill(101);
    CHECK(s.state()["running"] == -1);
    s.tick();
    CHECK(s.state()["history"][1]["pid"] == -1);
    invariant(s.state());
    s.reset();
    s.configure("FCFS", 2);
    s.create("First", 3);
    s.tick();
    s.create("Late", 1);
    s.tick();
    s.tick();
    s.tick();
    CHECK(s.state()["processes"][1]["arrival"] == 1);
    CHECK(s.state()["processes"][1]["first"] == 3);
    CHECK(s.state()["processes"][1]["waiting"] == 2);
    for (int i = 0; i < 20; ++i) {
      s.reset();
      CHECK(s.state()["clock"] == 0);
      CHECK(s.state()["processes"].empty());
      CHECK(s.state()["queue"]["size"] == 0);
    }
    bool caught = false;
    try {
      s.create("invalid", 0);
    } catch (const std::invalid_argument &) {
      caught = true;
    }
    CHECK(caught);
    caught = false;
    try {
      s.configure("bad", 2);
    } catch (const std::invalid_argument &) {
      caught = true;
    }
    CHECK(caught);
    s.create("Valid", 2);
    caught = false;
    try {
      s.configure("RR", 2);
    } catch (const std::logic_error &) {
      caught = true;
    }
    CHECK(caught);
    s.reset();
    s.configure("RR", 3);
    for (int i = 0; i < 40; ++i)
      s.create("Stress", i % 5 + 1);
    for (int i = 0; i < 130; ++i) {
      s.tick();
      invariant(s.state());
    }
    CHECK(s.state()["metrics"]["terminated"] == 40);
    s.reset();
    for (int i = 0; i < 2100; ++i)
      s.tick();
    CHECK(s.state()["history"].size() == 2000);
    CHECK(s.state()["events"].size() == 500);
    std::cout << "PASS: " << checks
              << " assertions; queues, invariants, FCFS/RR timelines, "
                 "completion, kill, arrival, idle, reset, limits\n";
    return 0;
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
