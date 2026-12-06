#pragma once
#include <memory>
#include <stdexcept>
#include <vector>

// Owning singly linked FIFO. PID is also a stable, public node identifier.
class LinkedQueue {
  struct Node {
    int pid;
    Node *next = nullptr;
    explicit Node(int p) : pid(p) {}
  };
  Node *front_ = nullptr, *rear_ = nullptr;

public:
  LinkedQueue() = default;
  LinkedQueue(const LinkedQueue &) = delete;
  LinkedQueue &operator=(const LinkedQueue &) = delete;
  ~LinkedQueue() { clear(); }
  bool empty() const { return !front_; }
  int peek() const { return front_ ? front_->pid : -1; }
  int rear() const { return rear_ ? rear_->pid : -1; }
  void enqueue(int p) {
    auto n = new Node(p);
    if (rear_)
      rear_->next = n;
    else
      front_ = n;
    rear_ = n;
  }
  int dequeue() {
    if (empty())
      return -1;
    auto n = front_;
    int p = n->pid;
    front_ = n->next;
    if (!front_)
      rear_ = nullptr;
    delete n;
    return p;
  }
  bool remove(int p) {
    Node *prev = nullptr;
    for (auto n = front_; n; prev = n, n = n->next)
      if (n->pid == p) {
        if (prev)
          prev->next = n->next;
        else
          front_ = n->next;
        if (rear_ == n)
          rear_ = prev;
        delete n;
        return true;
      }
    return false;
  }
  std::vector<int> values() const {
    std::vector<int> v;
    for (auto n = front_; n; n = n->next)
      v.push_back(n->pid);
    return v;
  }
  void clear() {
    while (!empty())
      dequeue();
  }
};

// rear is the next insertion index; front is the next removal index.
class CircularQueue {
  std::unique_ptr<int[]> slots_;
  int front_ = 0, rear_ = 0, size_ = 0, capacity_;
  void grow() {
    int next = capacity_ * 2;
    auto a = std::make_unique<int[]>(next);
    for (int i = 0; i < next; ++i)
      a[i] = -1;
    for (int i = 0; i < size_; ++i)
      a[i] = slots_[(front_ + i) % capacity_];
    slots_ = std::move(a);
    capacity_ = next;
    front_ = 0;
    rear_ = size_;
  }

public:
  explicit CircularQueue(int capacity = 8) : capacity_(capacity) {
    if (capacity < 1)
      throw std::invalid_argument("Capacity must be positive");
    slots_ = std::make_unique<int[]>(capacity);
    clear();
  }
  bool empty() const { return size_ == 0; }
  int peek() const { return empty() ? -1 : slots_[front_]; }
  int front() const { return front_; }
  int rear() const { return rear_; }
  int size() const { return size_; }
  int capacity() const { return capacity_; }
  void enqueue(int p) {
    if (size_ == capacity_)
      grow();
    slots_[rear_] = p;
    rear_ = (rear_ + 1) % capacity_;
    ++size_;
  }
  int dequeue() {
    if (empty())
      return -1;
    int p = slots_[front_];
    slots_[front_] = -1;
    front_ = (front_ + 1) % capacity_;
    --size_;
    return p;
  }
  bool remove(int p) {
    for (int i = 0; i < size_; ++i)
      if (slots_[(front_ + i) % capacity_] == p) {
        for (int j = i; j < size_ - 1; ++j)
          slots_[(front_ + j) % capacity_] =
              slots_[(front_ + j + 1) % capacity_];
        rear_ = (rear_ + capacity_ - 1) % capacity_;
        slots_[rear_] = -1;
        --size_;
        return true;
      }
    return false;
  }
  std::vector<int> values() const {
    std::vector<int> v;
    for (int i = 0; i < size_; ++i)
      v.push_back(slots_[(front_ + i) % capacity_]);
    return v;
  }
  std::vector<int> slots() const {
    return {slots_.get(), slots_.get() + capacity_};
  }
  void clear() {
    front_ = rear_ = size_ = 0;
    for (int i = 0; i < capacity_; ++i)
      slots_[i] = -1;
  }
};
