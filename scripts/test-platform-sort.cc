// Checks sort(), stable_sort() and flat containers, which share one sort of
// indices for most elements. See test-platform-base.py.

#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <deque>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/containers/flat_set.h"

#define CHECK_THAT(condition)                                    \
  do {                                                           \
    if (!(condition)) {                                          \
      printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #condition); \
      exit(1);                                                   \
    }                                                            \
  } while (0)

namespace {

int live = 0;

// Notices when it's used after being moved from, or copied as bytes. `id` is
// where it was before sorting.
struct Tracked {
  explicit Tracked(int key = 0, int id = 0)
      : key(key), id(id), self(this), full(true) {
    ++live;
  }
  Tracked(Tracked&& other)
      : key(other.key), id(other.id), self(this), full(other.full) {
    CHECK_THAT(other.self == &other && other.full);
    other.full = false;
    ++live;
  }
  Tracked& operator=(Tracked&& other) {
    CHECK_THAT(self == this && other.self == &other && other.full);
    CHECK_THAT(&other != this && !full);
    key = other.key;
    id = other.id;
    full = std::exchange(other.full, false);
    return *this;
  }
  ~Tracked() {
    CHECK_THAT(self == this);
    self = nullptr;
    --live;
  }
  int key, id;
  Tracked* self;
  bool full;
};

struct Pointer {
  explicit Pointer(int key = 0, int id = 0)
      : value(std::make_unique<std::pair<int, int>>(key, id)) {}
  std::unique_ptr<std::pair<int, int>> value;
};

template <size_t size>
struct Plain {
  explicit Plain(int key = 0, int id = 0) : key(key), id(id) {}
  int key, id;
  char padding[size - 8] = {};
};

struct Copied {  // No move operations.
  explicit Copied(int key = 0, int id = 0)
      : key(key), id(id), text(std::to_string(key) + " and more characters") {}
  Copied(const Copied&) = default;
  Copied& operator=(const Copied&) = default;
  int key, id;
  std::string text;
};

template <class T>
std::pair<int, int> Get(const T& element) {
  if constexpr (requires { element.value; }) {
    return *element.value;
  } else {
    if constexpr (requires { element.full; }) {
      CHECK_THAT(element.full && element.self == &element);
    }
    return {element.key, element.id};
  }
}

std::vector<int> Keys(std::mt19937& random, int size, int kind) {
  std::vector<int> keys(size);
  const int range = kind == 0 ? 1000000 : kind == 1 ? 5 : size / 2 + 1;
  for (int& key : keys) {
    key = random() % range;
  }
  if (kind == 3) {
    std::sort(keys.begin(), keys.end());
  } else if (kind == 4) {
    std::sort(keys.begin(), keys.end(), std::greater<>());
  } else if (kind == 5 && size) {  // Sorted but for a few at the end.
    std::sort(keys.begin(), keys.end() - std::min(size, 3));
  }
  return keys;
}

template <class T, class Container = std::vector<T>>
void Sorts() {
  std::mt19937 random(1);
  std::vector<int> sizes(70);
  std::iota(sizes.begin(), sizes.end(), 0);
  sizes.insert(sizes.end(), {100, 127, 128, 129, 255, 1000, 1025, 3000});
  for (int size : sizes) {
    for (int kind = 0; kind < 6; ++kind) {
      const std::vector<int> keys = Keys(random, size, kind);
      std::vector<std::pair<int, int>> expected;
      for (int i = 0; i < size; ++i) {
        expected.emplace_back(keys[i], i);
      }
      // Ordering by position too makes any correct sort stable.
      std::sort(expected.begin(), expected.end());
      for (int algorithm = 0; algorithm < 5; ++algorithm) {
        Container elements;
        for (int i = 0; i < size; ++i) {
          elements.push_back(T(keys[i], i));
        }
        const auto by_key = [](const T& a, const T& b) {
          return Get(a).first < Get(b).first;
        };
        const auto by_both = [](const T& a, const T& b) {
          return Get(a) < Get(b);
        };
        const auto key = [](const T& a) { return Get(a).first; };
        switch (algorithm) {
          case 0:
            std::stable_sort(elements.begin(), elements.end(), by_key);
            break;
          case 1:
            std::ranges::stable_sort(elements, {}, key);
            break;
          case 2:
            std::sort(elements.begin(), elements.end(), by_both);
            break;
          case 3:
            std::ranges::sort(elements, by_both);
            break;
          case 4:  // Equal elements may end up in any order.
            std::sort(elements.rbegin(), elements.rend(),
                      [&](const T& a, const T& b) { return by_key(b, a); });
            CHECK_THAT(std::ranges::is_sorted(elements, {}, key));
            std::ranges::sort(elements, by_both);
            break;
        }
        CHECK_THAT(elements.size() == expected.size());
        for (int i = 0; i < size; ++i) {
          CHECK_THAT(Get(elements[i]) == expected[i]);
        }
      }
    }
  }
  CHECK_THAT(live == 0);
}

// A comparator that isn't a strict weak ordering must not lose elements or
// leave the range.
void BadComparator() {
  std::mt19937 random(2);
  for (int size : {2, 9, 65, 1000}) {
    std::vector<Pointer> elements;
    for (int i = 0; i < size; ++i) {
      elements.emplace_back(i);
    }
    std::sort(elements.begin(), elements.end(),
              [&](const Pointer& a, const Pointer& b) {
                CHECK_THAT(a.value && b.value);
                return random() % 2 == 0;
              });
    std::vector<bool> seen(size);
    for (const Pointer& element : elements) {
      seen[element.value->first] = true;
    }
    CHECK_THAT(std::ranges::count(seen, true) == size);
  }
}

void FlatContainers() {
  std::mt19937 random(3);
  for (int round = 0; round < 3000; ++round) {
    const int size = random() % 60;
    std::vector<std::pair<std::string, int>> items;
    base::flat_map<std::string, int> expected;
    for (int i = 0; i < size; ++i) {
      items.emplace_back(std::to_string(random() % 50), i);
      expected.insert(items.back());  // Keeps the first of equal keys.
    }
    CHECK_THAT((base::flat_map<std::string, int>(items) == expected));
    const int split = size ? random() % size : 0;
    base::flat_map<std::string, int> merged(items.begin(),
                                            items.begin() + split);
    merged.insert(items.begin() + split, items.end());
    CHECK_THAT(merged == expected);
  }
  const base::flat_set<int> numbers = {3, 1, 2, 3, 1};
  CHECK_THAT((std::vector<int>(numbers.begin(), numbers.end()) ==
              std::vector<int>{1, 2, 3}));
}

constexpr bool ConstantEvaluation() {
  struct Big {
    int key = 0;
    int padding[20] = {};
  };
  Big values[3];
  values[0].key = 3;
  values[1].key = 1;
  values[2].key = 2;
  std::sort(values, values + 3,
            [](const Big& a, const Big& b) { return a.key < b.key; });
  return values[0].key == 1 && values[2].key == 3;
}
static_assert(ConstantEvaluation());

}  // namespace

int main() {
  Sorts<Tracked>();
  Sorts<Tracked, std::deque<Tracked>>();
  Sorts<Pointer>();
  Sorts<Copied>();
  Sorts<Plain<12>>();
  Sorts<Plain<80>>();
  BadComparator();
  FlatContainers();
  puts("PASS sort");
}
