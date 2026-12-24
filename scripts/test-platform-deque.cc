// Runs the same random operations on base::circular_deque and std::deque, with
// elements that are copied, moved or relocated. See test-platform-base.py.

#include <stdio.h>
#include <stdlib.h>

#include <deque>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/circular_deque.h"

namespace {

int live = 0;

struct Tracked {  // not relocatable: knows its own address
  Tracked(int v = 0) : v(v), self(this) { ++live; }
  Tracked(Tracked&& o) : v(o.v), self(this) {
    CHECK(o.self == &o);
    o.v = -1;
    ++live;
  }
  Tracked(const Tracked& o) : v(o.v), self(this) {
    CHECK(o.self == &o);
    ++live;
  }
  Tracked& operator=(const Tracked& o) {
    CHECK(self == this);
    v = o.v;
    return *this;
  }
  ~Tracked() {
    CHECK(self == this);
    self = nullptr;
    --live;
  }
  bool operator==(int x) const { return self == this && v == x; }
  int v;
  Tracked* self;
  char pad[20];
};
struct CopyOnly {  // no move constructor
  CopyOnly(int v = 0)
      : v(v), s(std::to_string(v) + " a string too long for the small buffer") {
    ++live;
  }
  CopyOnly(const CopyOnly& o) : v(o.v), s(o.s) { ++live; }
  CopyOnly& operator=(const CopyOnly& o) = default;
  ~CopyOnly() { --live; }
  bool operator==(int x) const {
    return v == x && s.starts_with(std::to_string(x) + " ");
  }
  int v;
  std::string s;
};
struct Small {
  Small(int v = 0) : v(v) {}
  bool operator==(int x) const { return v == (unsigned char)x; }
  unsigned char v;
};
struct Owner {  // move only, relocated with memcpy
  Owner(int v = 0) : p(new int(v)) { ++live; }
  Owner(const Owner& o) : p(new int(*o.p)) { ++live; }
  Owner& operator=(const Owner& o) {
    *p = *o.p;
    return *this;
  }
  ~Owner() {
    if (p) {
      --live;
      delete p;
    }
  }
  bool operator==(int x) const { return *p == x; }
  int* p;
};
struct Virtual {  // not trivially copyable, but relocated with memcpy
  Virtual(int v = 0) : v(v) {}
  virtual bool Is(int x) const { return v == x; }
  bool operator==(int x) const { return Is(x); }
  int v;
};
static_assert(!std::is_trivially_copyable_v<Virtual>);
static_assert(IS_TRIVIALLY_RELOCATABLE(Virtual));
static_assert(!IS_TRIVIALLY_RELOCATABLE(Owner));
static_assert(!IS_TRIVIALLY_RELOCATABLE(Tracked));
struct Incomplete;
struct Holder {
  Holder();
  ~Holder();
  base::circular_deque<Incomplete> d;
};
struct Incomplete {
  std::string s;
};
Holder::Holder() = default;
Holder::~Holder() = default;
constinit base::circular_deque<int> g_static;

template <class T>
void Same(const base::circular_deque<T>& a, const std::deque<int>& b) {
  CHECK(a.size() == b.size());
  CHECK(a.empty() == b.empty());
  CHECK(a.capacity() >= a.size());
  size_t i = 0;
  for (const T& t : a) {
    CHECK(t == b[i]);
    CHECK(a[i] == b[i]);
    ++i;
  }
  CHECK(i == b.size());
  if (i) {
    CHECK(a.front() == b.front());
    CHECK(a.back() == b.back());
  }
}
template <class T>
void Run(unsigned seed) {
  srand(seed);
  {
    base::circular_deque<T> a;
    std::deque<int> b;
    int n = 0;
    for (int step = 0; step < 40000; ++step) {
      const bool grow = (step / 700) % 2;
      switch (int op = rand() % 40; op) {
        case 0:
          a.clear();
          b.clear();
          break;
        case 1:
          a.shrink_to_fit();
          break;
        case 2: {
          size_t r = rand() % 40;
          a.reserve(r);
          break;
        }
        case 3: {
          size_t c = rand() % 30;
          a.resize(c);
          b.resize(c);
          break;
        }
        case 4: {
          size_t c = rand() % 30;
          a.resize(c, T(7));
          b.resize(c, 7);
          break;
        }
        case 5: {
          base::circular_deque<T> c(a);
          Same(c, b);
          a = std::move(c);
          CHECK(c.empty() && c.capacity() == 0);
          c.push_back(T(1));
          CHECK(c.size() == 1);
          break;
        }
        case 6: {
          base::circular_deque<T> c(std::move(a));
          CHECK(a.empty());
          a.emplace_back(3);
          a = c;
          break;
        }
        case 7: {
          base::circular_deque<T> c;
          c.emplace_back(9);
          swap(a, c);
          Same(a, {9});
          a.swap(c);
          break;
        }
        case 8:
        case 9:
        case 10:
          if (b.size()) {
            size_t p = rand() % b.size();
            size_t q = p + rand() % (b.size() - p + 1);
            auto it = a.erase(a.begin() + p, a.begin() + q);
            CHECK(size_t(it - a.begin()) == p);
            b.erase(b.begin() + p, b.begin() + q);
          }
          break;
        case 11:
        case 12: {
          size_t p = rand() % (b.size() + 1);
          n = n % 200 + 10;
          T v(n);
          auto it = a.insert(a.begin() + p, v);
          CHECK(*it == n);
          b.insert(b.begin() + p, n);
          break;
        }
        case 13: {
          size_t p = rand() % (b.size() + 1);
          size_t c = rand() % 6;
          if (p == b.size() && !c)
            break;
          a.insert(a.begin() + p, c, T(5));
          b.insert(b.begin() + p, c, 5);
          break;
        }
        case 14: {
          size_t p = rand() % (b.size() + 1);
          int v[4] = {1, 2, 3, 4};
          a.insert(a.begin() + p, v, v + 4);
          b.insert(b.begin() + p, v, v + 4);
          break;
        }
        case 15:
          base::EraseIf(a, [](const T& t) { return t == 5; });
          std::erase(b, 5);
          break;
        default:
          if (op < 28) {
            n = n % 200 + 10;
            if (op & 1) {
              a.emplace_back(n);
              b.push_back(n);
            } else {
              a.emplace_front(n);
              b.push_front(n);
            }
          } else if (b.size() && (!grow || op < 32)) {
            if (op & 1) {
              a.pop_back();
              b.pop_back();
            } else {
              a.pop_front();
              b.pop_front();
            }
          }
      }
      Same(a, b);
    }
  }
  CHECK(live == 0);
}
void CheckCapacity() {
  base::circular_deque<int> deque;
  CHECK(deque.capacity() == 0);
  for (size_t expected : {3, 3, 3, 4, 5, 6, 7, 8, 10, 10, 12, 12, 15}) {
    deque.push_back(0);
    CHECK(deque.capacity() == expected);
  }
  // Popping gives memory back once as much is unused as used.
  while (deque.size() > 8) {
    deque.pop_front();
    CHECK(deque.capacity() == 15);
  }
  deque.reserve(100);
  CHECK(deque.capacity() == 100);
  deque.pop_back();
  CHECK(deque.capacity() == 8);
  deque.shrink_to_fit();
  CHECK(deque.capacity() == 7);
  deque.clear();
  CHECK(deque.capacity() == 0);
}

}  // namespace

int main() {
  CheckCapacity();
  for (unsigned seed = 1; seed <= 6; ++seed) {
    Run<int>(seed);
    Run<Small>(seed);
    Run<Tracked>(seed);
    Run<CopyOnly>(seed);
    Run<Owner>(seed);
    Run<Virtual>(seed);
  }
  Holder holder;
  holder.d.push_back({"x"});
  g_static.push_back(1);
  base::circular_deque<std::unique_ptr<int>> owners;
  for (int i = 0; i < 100; ++i) {
    owners.push_back(std::make_unique<int>(i));
  }
  for (int i = 0; i < 100; ++i) {
    CHECK(*owners.front() == i);
    owners.pop_front();
  }
}
