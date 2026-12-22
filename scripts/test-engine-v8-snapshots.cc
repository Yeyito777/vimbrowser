// Standalone SnapshotTable regression test. Link in place of mksnapshot.o
// with the other objects and flags from the built mksnapshot target. Keep
// all test outputs separate from the Chromium build directory.
#include <cstdio>
#include <vector>

#include "src/compiler/turboshaft/snapshot-table.h"
#include "src/zone/accounting-allocator.h"

namespace {
using Table = v8::internal::compiler::turboshaft::SnapshotTable<int>;

void CheckBranches(v8::internal::Zone *zone) {
  Table table(zone);
  const auto a = table.NewKey(1);
  const auto b = table.NewKey(2);
  CHECK(table.IsSealed());
  table.StartNewSnapshot();
  CHECK(!table.IsSealed());
  const auto root = table.Seal();
  for (int i = 0; i < 1024; ++i) {
    table.StartNewSnapshot(root);
    CHECK(!table.Set(a, 1));
    CHECK(table.Seal() == root);
  }
  std::printf("root and 1024 empty branches: %zu bytes\n",
              zone->allocation_size());

  table.StartNewSnapshot(root);
  table.Set(a, 10);
  const auto left = table.Seal();
  table.StartNewSnapshot(root);
  table.Set(a, 10);
  const auto right = table.Seal();
  CHECK(!(left == right));
  int merged = 0;
  auto equal = [&](Table::Key key, v8::base::Vector<const int> values) {
    CHECK(key == a);
    CHECK_EQ(values.size(), 2u);
    CHECK_EQ(values[0], 10);
    CHECK_EQ(values[1], 10);
    ++merged;
    return values[0];
  };
  table.StartNewSnapshot({left, left}, equal);
  CHECK(table.Seal() == left);
  CHECK_EQ(merged, 0);
  table.StartNewSnapshot({right, left}, equal);
  CHECK_EQ(merged, 1);
  const auto join = table.Seal();

  auto previous = join;
  for (int i = 0; i < 16; ++i) {
    const auto outer = previous;
    const int start = table.Get(a);
    for (int j = 0; j < 32; ++j) {
      const int old = table.Get(a);
      table.StartNewSnapshot(previous);
      table.Set(a, -1);
      table.Set(a, old + 1);
      const auto written = table.Seal();
      table.StartNewSnapshot(previous);
      CHECK_EQ(table.Get(a), old);
      table.Set(b, 20);
      const auto other = table.Seal();
      int changed = 0;
      table.StartNewSnapshot(
          {written, other, previous},
          [&](Table::Key key, v8::base::Vector<const int> v) {
            CHECK_EQ(v.size(), 3u);
            CHECK_EQ(v[0], key == a ? old + 1 : 2);
            CHECK_EQ(v[1], key == a ? old : 20);
            CHECK_EQ(v[2], key == a ? old : 2);
            return v[0];
          },
          [&](Table::Key key, int from, int to) {
            CHECK_EQ(table.Get(key), key == a ? to : from);
            CHECK_EQ(from, key == a ? old : 20);
            CHECK_EQ(to, key == a ? old + 1 : 2);
            ++changed;
          });
      CHECK_EQ(changed, 2);
      CHECK_EQ(table.GetPredecessorValue(b, 1), 20);
      CHECK_EQ(table.GetPredecessorValue(a, 2), old);
      previous = table.Seal();
      CHECK_EQ(table.Get(a), old + 1);
      CHECK_EQ(table.Get(b), 2);
    }
    table.StartNewSnapshot(outer);
    CHECK_EQ(table.Get(a), start);
    CHECK(table.Seal() == outer);
    table.StartNewSnapshot(previous);
    CHECK_EQ(table.Get(a), start + 32);
    CHECK(table.Seal() == previous);
  }

  // Grow the arena past multiple segments and revisit old entry pointers.
  std::vector<Table::Key> keys;
  table.StartNewSnapshot(previous);
  for (int i = 0; i < 4096; ++i) {
    keys.push_back(table.NewKey(i));
    table.Set(keys.back(), -i - 1);
  }
  const auto final_state = table.Seal();
  table.StartNewSnapshot(root);
  for (int i = 0; i < 4096; ++i)
    CHECK_EQ(table.Get(keys[i]), i);
  CHECK_EQ(table.Get(a), 1);
  CHECK(table.Seal() == root);
  table.StartNewSnapshot(final_state);
  for (int i = 0; i < 4096; ++i)
    CHECK_EQ(table.Get(keys[i]), -i - 1);
  CHECK_EQ(table.Get(a), 522);
  CHECK(table.Seal() == final_state);
}
} // namespace

int main() {
  v8::internal::AccountingAllocator allocator;
  v8::internal::Zone zone(&allocator, "snapshot-test");
  CheckBranches(&zone);
  std::printf("snapshot checks passed: %zu bytes\n", zone.allocation_size());
}
