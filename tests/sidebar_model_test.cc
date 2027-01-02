#include "sidebar_model.h"

#include <cassert>
#include <iostream>
#include <random>
#include <unordered_set>

namespace {
using vimbrowser::SavedSidebarFolder;
using namespace vimbrowser::sidebar;

struct Tab {
  uint64_t id, folder_id, sidebar_sort_order;
  bool pinned, audible;
  std::string url = "about:blank";
};
struct Tabs : std::vector<Tab> {
  using std::vector<Tab>::vector;
  size_t active_index() const { return 1; }
};
using Folders = std::vector<SavedSidebarFolder>;

// Compare with the straightforward independent walk from each tab, including
// broken parent references and cycles from hand-edited sessions.
void CheckSummaries() {
  std::mt19937_64 random(2371);
  for (size_t round = 1; round <= 120; ++round) {
    Folders folders;
    Tabs tabs;
    for (size_t i = 0; i < round; ++i)
      folders.push_back({i + 1, random() % (round + 3), i, "f"});
    std::vector<Summary> expected(round);
    for (size_t t = 1; t <= 200; ++t) {
      uint64_t id = random() % (round + 3);
      const bool playing = (random() % 13) == 0;
      tabs.push_back({t, id, t, false, playing});
      std::unordered_set<uint64_t> visited;
      while (id && id <= round && visited.insert(id).second) {
        ++expected[id - 1].count;
        expected[id - 1].audible |= playing;
        id = folders[id - 1].parent_id;
      }
    }
    auto actual = Summarize(tabs, folders);
    for (size_t i = 0; i < round; ++i) {
      assert(actual[i].count == expected[i].count);
      assert(actual[i].audible == expected[i].audible);
    }
  }

  Folders deep;
  for (size_t i = 1; i <= 10000; ++i) deep.push_back({i, i - 1, i, "f"});
  const auto totals = Summarize(Tabs{{1, 10000, 1, false, true}}, deep);
  for (auto summary : totals) assert(summary.count == 1 && summary.audible);
}

void CheckRows() {
  const Folders folders{{1, 0, 5, "Work"}, {2, 1, 10, "Nested", true}};
  const Tabs tabs{{7, 0, 50, true, false, "file:///tmp/live"},
                  {8, 0, 5, false, true, "https://www.example.test"},
                  {9, 2, 1, false, true}, {10, 1, 20, false, false}};
  const Item selected{ItemType::kTab, 7};
  const auto root = Rows(tabs, folders, OrderedItems(tabs, folders, 0), 0,
                         selected);
  assert(root.size() == 5);
  assert(root[0].Text(tabs, folders) == " Pinned");
  assert(root[1].Text(tabs, folders) == "▸ tmp/live");
  assert(root[2].kind == RowKind::kSeparator);
  assert(root[3].Text(tabs, folders) == "  ◉ 📁 Work/ 2");
  assert(root[4].Text(tabs, folders) == "• ◉ example.test");
  const VisualRange reverse(root, root[4].item, selected);
  const VisualRange forward(root, selected, root[4].item);
  for (size_t i = 0; i < root.size(); ++i) {
    const bool movable = i == 1 || i == 3 || i == 4;
    assert(reverse.Contains(i, root[i].item) == movable);
    assert(forward.Contains(i, root[i].item) == movable);
  }
  const VisualRange stale(root, {ItemType::kTab, 9}, selected);
  assert(stale.end == 0);

  const auto inside = Rows(tabs, folders, OrderedItems(tabs, folders, 1), 1,
                           {ItemType::kParent});
  assert(inside.size() == 6);
  assert(inside[0].Text(tabs, folders) == " Work/");
  assert(inside[1].Text(tabs, folders) == "▸ ..");
  assert(inside[3].Text(tabs, folders) == "  ◉ 📁 Nested/ 1");
  const auto all = OrderedItems(tabs, folders, std::nullopt);
  assert(all.size() == tabs.size() + folders.size());
  assert(all[0].item == (Item{ItemType::kFolder, 2}));
  assert(all[1].item == selected);
  assert(all[2].item == (Item{ItemType::kTab, 9}));
  assert(Rows(Tabs{}, Folders{}, {}, 0, {}).empty());
  assert(ShiftJkRows(0) == 1 && ShiftJkRows(15) == 1 && ShiftJkRows(16) == 2);
  assert(ShiftJkRows(43) == 5 && ShiftJkRows(56) == 7);
}
}  // namespace

int main() {
  CheckSummaries();
  CheckRows();
  std::cout << "sidebar model passed\n";
}
