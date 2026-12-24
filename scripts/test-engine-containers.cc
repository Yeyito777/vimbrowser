// Checks growing, swapping and moving of Blink's Vector and HashTable with both
// the regular allocator and a stand-in for the garbage collected one, whose
// allocations can be enlarged in place. See test-engine-containers.py.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <utility>

#include "third_party/blink/renderer/platform/wtf/deque.h"
#include "third_party/blink/renderer/platform/wtf/hash_map.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"

#define EXPECT(condition)                                            \
  do {                                                               \
    if (!(condition)) {                                              \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
      exit(1);                                                       \
    }                                                                \
  } while (0)

namespace {

int live_elements = 0;
int live_backings = 0;
int forbidden_scopes = 0;
int enlarged_tables = 0;
// 0: never enlarge an allocation in place, 1: always, 2: every other time.
int enlarge_mode = 0;
int enlarge_calls = 0;
constexpr size_t kBlockSize = 1 << 16;

void* AllocateBlock(size_t size) {
  EXPECT(size && size <= kBlockSize);
  EXPECT(!forbidden_scopes);
  char* block = static_cast<char*>(malloc(kBlockSize));
  // The collector hands out zeroed memory. What is behind it is arbitrary.
  memset(block, 0, size);
  memset(block + size, 0xAB, kBlockSize - size);
  ++live_backings;
  return block;
}

void FreeBlock(void* block) {
  if (block) {
    memset(block, 0xCD, kBlockSize);
    --live_backings;
    free(block);
  }
}

}  // namespace

// The C++ library is not linked.
void* operator new(size_t size) {
  return malloc(size);
}
void operator delete(void* p) noexcept {
  free(p);
}
void operator delete(void* p, size_t) noexcept {
  free(p);
}

namespace blink {

// The parts of the regular allocator that are not in headers.
void* PartitionAllocator::AllocateBacking(size_t size, const char*) {
  void* block = AllocateBlock(size);
  memset(block, 0xAB, size);
  return block;
}
void PartitionAllocator::FreeBacking(void* block) {
  FreeBlock(block);
}
size_t Partitions::BufferPotentialCapacity(size_t size) {
  return (size + 15) & ~size_t{15};
}

class CollectedAllocator {
 public:
  static constexpr bool kIsGarbageCollected = true;

  template <typename T>
  static size_t MaxElementCountInBackingStore() {
    return kBlockSize / sizeof(T);
  }
  template <typename T>
  static size_t QuantizedSize(size_t count) {
    return (count * sizeof(T) + 7) & ~size_t{7};
  }
  template <typename T>
  static T* AllocateVectorBacking(size_t size) {
    return static_cast<T*>(AllocateBlock(size));
  }
  template <typename T>
  static void FreeVectorBacking(T* backing) {
    FreeBlock(backing);
  }
  static bool Enlarge() {
    return enlarge_mode == 1 || (enlarge_mode == 2 && ++enlarge_calls % 2);
  }
  template <typename T>
  static bool ExpandVectorBacking(T* backing, size_t size) {
    if (size > kBlockSize || !Enlarge()) {
      return false;
    }
    // Vectors rely on zeroed memory. Tables are initialized again.
    char* bytes = reinterpret_cast<char*>(backing);
    for (size_t i = size; i && bytes[i - 1] == char(0xAB); --i) {
      bytes[i - 1] = 0;
    }
    return true;
  }
  static bool ShrinkVectorBacking(void*, size_t, size_t) { return Enlarge(); }
  template <typename T, typename HashTable>
  static T* AllocateHashTableBacking(size_t size) {
    return static_cast<T*>(AllocateBlock(size));
  }
  template <typename T, typename HashTable>
  static T* AllocateZeroedHashTableBacking(size_t size) {
    return static_cast<T*>(AllocateBlock(size));
  }
  template <typename T, typename HashTable>
  static void FreeHashTableBacking(T* backing) {
    FreeBlock(backing);
  }
  template <typename T, typename HashTable>
  static bool ExpandHashTableBacking(T*, size_t size) {
    const bool enlarge = size <= kBlockSize && Enlarge();
    enlarged_tables += enlarge;
    return enlarge;
  }
  template <typename Traits>
  static bool CanReuseHashTableDeletedBucket() {
    return true;
  }
  template <typename T>
  static void TraceBackingStoreIfMarked(T*) {}
  template <typename T>
  static void BackingWriteBarrier(T**) {}
  static bool IsAllocationAllowed() { return !forbidden_scopes; }
  static bool IsIncrementalMarking() { return false; }
  static void EnterGCForbiddenScope() { ++forbidden_scopes; }
  static void LeaveGCForbiddenScope() { --forbidden_scopes; }
  template <typename T, typename Traits>
  static void NotifyNewObject(T*) {}
  template <typename T, typename Traits>
  static void NotifyNewObjects(base::span<T>) {}
  template <typename Return, typename Metadata>
  static Return Malloc(size_t size, const char*) {
    return static_cast<Return>(malloc(size));
  }
  template <typename T>
  static void* NewArray(size_t size) {
    return malloc(size);
  }
  static void Free(void* p) { free(p); }
  static void DeleteArray(void* p) { free(p); }
};

// Counts its instances and notices use of moved, freed or uninitialized ones.
// All zero is an empty element, like for smart pointers.
template <bool memcpy_moves>
class Element {
 public:
  Element() = default;
  explicit Element(int value) : value_(new int(value)) { ++live_elements; }
  Element(const Element& other) : Element(*other.value_) {}
  Element(Element&& other) : value_(std::exchange(other.value_, nullptr)) {}
  Element& operator=(const Element& other) {
    Element copy(other);
    std::swap(value_, copy.value_);
    return *this;
  }
  Element& operator=(Element&& other) {
    Element moved(std::move(other));
    std::swap(value_, moved.value_);
    return *this;
  }
  ~Element() {
    if (value_) {
      *value_ = -1;
      delete value_;
      value_ = nullptr;
      --live_elements;
    }
  }
  int value() const { return value_ ? *value_ : -2; }

 private:
  int* value_ = nullptr;
};

template <bool memcpy_moves>
struct VectorTraits<Element<memcpy_moves>>
    : VectorTraitsBase<Element<memcpy_moves>> {
  static constexpr bool kCanInitializeWithMemset = true;
  static constexpr bool kCanClearUnusedSlotsWithMemset = true;
  static constexpr bool kCanMoveWithMemcpy = memcpy_moves;
};

int ValueOf(int element) {
  return element;
}
template <bool memcpy_moves>
int ValueOf(const Element<memcpy_moves>& element) {
  return element.value();
}

template <typename V>
void Fill(V& vector, int size, int first) {
  for (int i = 0; i < size; ++i) {
    vector.push_back(typename V::ValueType(first + i));
  }
}

template <typename V>
void ExpectValues(const V& vector, int size, int first) {
  EXPECT(vector.size() == static_cast<wtf_size_t>(size));
  EXPECT(vector.capacity() >= vector.size());
  for (int i = 0; i < size; ++i) {
    EXPECT(ValueOf(vector[i]) == first + i);
  }
}

// The collector visits the unused slots too.
template <typename V, typename Allocator>
void ExpectUnusedSlotsAreZero(const V& vector) {
  if (!Allocator::kIsGarbageCollected ||
      std::is_same_v<typename V::ValueType, int> || !vector.data()) {
    return;
  }
  const char* bytes = reinterpret_cast<const char*>(vector.data());
  const size_t size = sizeof(typename V::ValueType);
  for (size_t i = vector.size() * size; i < vector.capacity() * size; ++i) {
    EXPECT(!bytes[i]);
  }
}

template <typename T, wtf_size_t inline_capacity, typename Allocator>
void TestVectors() {
  using V = Vector<T, inline_capacity, Allocator>;
  constexpr int kMaxSize = 11;
  for (int a = 0; a <= kMaxSize; ++a) {
    for (int b = 0; b <= kMaxSize; ++b) {
      // Bit 0 and 1: give the vectors an own allocation even if they are small.
      for (int reserved = 0; reserved < 4; ++reserved) {
        for (int action = 0; action < 3; ++action) {
          alignas(V) char zeroed[3][sizeof(V)] = {};
          V& x = *new (base::NotNullTag::kNotNull, zeroed[0]) V;
          V& y = *new (base::NotNullTag::kNotNull, zeroed[1]) V;
          if (reserved & 1) {
            x.reserve(20);
          }
          if (reserved & 2) {
            y.reserve(20);
          }
          Fill(x, a, 100);
          Fill(y, b, 200);
          V* z = nullptr;
          if (action == 0) {
            x.swap(y);
            ExpectValues(x, b, 200);
            ExpectValues(y, a, 100);
          } else if (action == 1) {
            x = std::move(y);
            ExpectValues(x, b, 200);
            ExpectValues(y, 0, 0);
          } else {
            z = new (base::NotNullTag::kNotNull, zeroed[2]) V(std::move(y));
            ExpectValues(x, a, 100);
            ExpectValues(y, 0, 0);
            ExpectValues(*z, b, 200);
            ExpectUnusedSlotsAreZero<V, Allocator>(*z);
          }
          ExpectUnusedSlotsAreZero<V, Allocator>(x);
          ExpectUnusedSlotsAreZero<V, Allocator>(y);
          EXPECT(!forbidden_scopes);
          // All of them have to be usable afterwards.
          const int size = x.size();
          const int first = action == 2 ? 100 : 200;
          for (int i = 0; i < 9; ++i) {
            x.push_back(T(first + size + i));
          }
          ExpectValues(x, size + 9, first);
          y.clear();
          Fill(y, 7, 300);
          ExpectValues(y, 7, 300);
          x.Shrink(3);
          x.shrink_to_fit();
          ExpectValues(x, 3, first);
          x.clear();
          y.clear();
          x.~V();
          y.~V();
          if (z) {
            z->clear();
            z->~V();
          }
          EXPECT(!live_elements);
          EXPECT(!live_backings);
        }
      }
    }
  }
}

template <typename T>
void TestDeques() {
  using D = Deque<T, 4>;
  for (int a = 0; a <= 9; ++a) {
    for (int b = 0; b <= 9; ++b) {
      for (int popped = 0; popped <= 3; ++popped) {
        D x, y;
        for (int i = 0; i < popped; ++i) {
          x.push_back(T(1));
          x.pop_front();
        }
        for (int i = 0; i < a; ++i) {
          x.push_back(T(100 + i));
        }
        for (int i = 0; i < b; ++i) {
          y.push_back(T(200 + i));
        }
        x = std::move(y);
        EXPECT(x.size() == static_cast<wtf_size_t>(b));
        for (int i = 0; i < b; ++i) {
          EXPECT(ValueOf(x[i]) == 200 + i);
        }
      }
      EXPECT(!live_elements);
      EXPECT(!live_backings);
    }
  }
}

template <typename T, typename Allocator>
void TestMaps() {
  constexpr int kKeys = 400;
  using Map = HashMap<int, T, HashTraits<int>, HashTraits<T>, Allocator>;
  int expected[kKeys + 1] = {};
  unsigned random = 1;
  Map map;
  int size = 0;
  for (int step = 0; step < 30000; ++step) {
    random = random * 1664525 + 1013904223;
    // Grow for a while, then shrink, so that the tables are rehashed to larger,
    // equal and smaller sizes.
    const bool insert = (random >> 24) % 8 < (step / 3000 % 2 ? 2u : 6u);
    const int key = 1 + (random >> 8) % kKeys;
    if (insert) {
      auto result = map.insert(key, T(step + 1));
      EXPECT(result.is_new_entry == !expected[key]);
      if (!expected[key]) {
        expected[key] = step + 1;
        ++size;
      }
      // This has to point into the table after growing it.
      EXPECT(result.stored_value->key == key);
      EXPECT(ValueOf(result.stored_value->value) == expected[key]);
      EXPECT(&map.find(key)->value == &result.stored_value->value);
    } else if (expected[key]) {
      map.erase(key);
      expected[key] = 0;
      --size;
    }
    EXPECT(map.size() == static_cast<wtf_size_t>(size));
    if (step % 97 == 0) {
      int found = 0;
      for (const auto& entry : map) {
        EXPECT(expected[entry.key] == ValueOf(entry.value));
        ++found;
      }
      EXPECT(found == size);
      for (int i = 1; i <= kKeys; ++i) {
        EXPECT(map.Contains(i) == !!expected[i]);
      }
    }
    EXPECT(live_backings <= 1);
  }
  Map other;
  other.ReserveCapacityForSize(100);
  other.swap(map);
  EXPECT(other.size() == static_cast<wtf_size_t>(size));
  other.clear();
  map.clear();
  EXPECT(!live_elements);
  EXPECT(!live_backings);
  EXPECT(!forbidden_scopes);
}

template <typename T>
void TestAll() {
  TestVectors<T, 0, PartitionAllocator>();
  TestVectors<T, 1, PartitionAllocator>();
  TestVectors<T, 4, PartitionAllocator>();
  TestDeques<T>();
  TestMaps<T, PartitionAllocator>();
  for (enlarge_mode = 0; enlarge_mode < 3; ++enlarge_mode) {
    TestVectors<T, 0, CollectedAllocator>();
    TestVectors<T, 1, CollectedAllocator>();
    TestVectors<T, 4, CollectedAllocator>();
    const int enlarged_before = enlarged_tables;
    TestMaps<T, CollectedAllocator>();
    EXPECT((enlarged_tables > enlarged_before) == (enlarge_mode != 0));
  }
}

}  // namespace blink

int main() {
  blink::TestAll<int>();
  blink::TestAll<blink::Element<false>>();
  blink::TestAll<blink::Element<true>>();
  printf("Blink containers: ok, %d tables enlarged in place\n",
         enlarged_tables);
}
