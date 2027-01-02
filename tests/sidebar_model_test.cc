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
  bool starred = false;
};
struct Tabs : std::vector<Tab> {
  using std::vector<Tab>::vector;
  size_t active_index() const { return 1; }
  std::optional<size_t> Find(uint64_t id) const {
    for (size_t i = 0; i < size(); ++i)
      if ((*this)[i].id == id) return i;
    return std::nullopt;
  }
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
        expected[id - 1].audible += playing;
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
const Row& Find(const std::vector<Row>& rows, Item item) {
  for (const Row& row : rows)
    if (row.item == item) return row;
  assert(!"row not listed");
  return rows.front();
}

std::vector<std::string> Drawn(const Tabs& tabs, const Folders& folders,
                               const std::vector<Row>& rows, int width,
                               Marks marks = Marks::kRight) {
  std::vector<std::string> lines;
  for (const Row& row : rows) {
    lines.push_back(row.Paint(tabs, folders, width, marks).text);
    assert(TextColumns(lines.back()) <= width);
  }
  return lines;
}

void CheckTree() {
  Folders folders{{1, 0, 5, "Work"}, {2, 1, 10, "Nested"}, {3, 0, 90, "Empty"}};
  Tabs tabs{{7, 0, 50, true, false, "https://a.test"},
            {8, 0, 60, false, false, "https://b.test"},
            {9, 2, 1, false, true, "https://c.test", true},
            {10, 1, 20, false, true, "https://d.test"},
            {11, 1, 5, true, false, "https://e.test"}};
  using Lines = std::vector<std::string>;
  const Item cursor{ItemType::kTab, 10};
  auto rows = TreeRows(tabs, folders, cursor, 0);
  assert((Drawn(tabs, folders, rows, 20) ==
          Lines{" Pinned", "  a.test", " ──────────────────",
                "  📁 Work/ 3     2◉", "  b.test", "  📁 Empty/ 0"}));

  folders[0].expanded = folders[2].expanded = true;
  rows = TreeRows(tabs, folders, cursor, 1);
  assert((Drawn(tabs, folders, rows, 20) ==
          Lines{" Pinned", "  a.test", " ──────────────────", "  📂 Work/",
                "    e.test", "    ───────────────", "    📁 Nested/ 1  ◉",
                "▸   d.test        ◉", "  b.test", "  📂 Empty/"}));
  assert(Find(rows, {ItemType::kFolder, 2}).parent == 1);
  // The guide below the folder that takes a new tab is the bright one.
  assert(Find(rows, cursor).accent_level == 0);
  const auto paint = Find(rows, cursor).Paint(tabs, folders, 20, Marks::kRight);
  assert(paint.selected_background && paint.color == Color::kText);
  assert((paint.spans[0] == Painted::Span{0, 2, Color::kAccent}));
  assert((paint.lines == std::vector<Painted::Line>{{2, Color::kAccent}}));

  folders[1].expanded = true;
  rows = TreeRows(tabs, folders, cursor, 2);
  const Row& deep = Find(rows, {ItemType::kTab, 9});
  assert(deep.depth == 2 && deep.accent_level == 1);
  assert(deep.Paint(tabs, folders, 24, Marks::kRight).text ==
         "      c.test        ★ ◉");
  assert(deep.Paint(tabs, folders, 24, Marks::kAfter).text == "      c.test ◉ ★");
  assert(deep.Paint(tabs, folders, 24, Marks::kBefore).text == "      ◉ ★ c.test");
  // The rows inside Nested interrupt the line of Work only in color.
  std::vector<LineRun> runs;
  for (size_t i = 0; i < rows.size(); ++i)
    AddLines(runs, i, rows[i].Paint(tabs, folders, 24, Marks::kRight).lines);
  assert((runs == std::vector<LineRun>{{2, Color::kGuide, 4, 5},
                                       {4, Color::kAccent, 7, 1}}));
  // Two siblings of a folder share its guides, not the bright one.
  assert(Find(rows, cursor).accent_level == -1);

  // Hand-edited sessions may hold folders inside each other. They are not
  // below the top level, and must not hang.
  const Folders cycle{{1, 2, 1, "a", false, true}, {2, 1, 2, "b", false, true}};
  assert(TreeRows(Tabs{}, cycle, {}, 0).empty());
  Folders chain;
  for (size_t i = 1; i <= 300; ++i) chain.push_back({i, i - 1, i, "f", false, true});
  rows = TreeRows(Tabs{}, chain, {}, 300);
  assert(rows.size() == 300 && rows.back().depth == 299);
  Drawn({}, chain, rows, 27);
}

void CheckPaint() {
  assert(TextColumns("aé─📁界") == 7);
  assert(CutToColumns("abcdef", 6) == "abcdef");
  assert(CutToColumns("abcdef", 5) == "abcd…");
  assert(CutToColumns("a界界界", 5) == "a界…" && CutToColumns("ab", 0).empty());
  assert(TextColumns("\xff\xe2\x94") == 3);

  const Folders folders{{1, 0, 5, "A folder with a long name", false, false}};
  const Tabs tabs{{7, 1, 50, false, true, "https://example.test/a/very/long/path",
                   true}, {8, 0, 1, false, false, "https://x.test"}};
  const auto rows = TreeRows(tabs, folders, {}, 0);
  const auto active = rows[0].Paint(tabs, folders, 27, Marks::kRight);
  assert(active.bold && active.color == Color::kText && !active.selected_background);
  const auto folder = rows[1].Paint(tabs, folders, 27, Marks::kRight);
  assert(folder.text == "  📁 A folder with a lo… ◉" && folder.columns == 26);
  assert(!folder.bold && folder.color == Color::kMuted);
  // Textfields count UTF-16 units: the folder takes two.
  assert(folder.spans.size() == 1 && folder.spans[0].from == 25 &&
         folder.spans[0].to == 26);

  const auto range = rows[0].Paint(tabs, folders, 27, Marks::kRight,
                                   {.in_range = true});
  assert(range.text == "  x.test" && range.selected_background &&
         (range.lines == std::vector<Painted::Line>{{0, Color::kMuted}}));
  const auto pending = rows[1].Paint(tabs, folders, 27, Marks::kRight,
                                     {.pending_delete = true});
  assert(pending.color == Color::kError);
}

void CheckOutermost() {
  const Folders folders{{1, 0, 5, "a"}, {2, 1, 6, "b"}, {3, 0, 7, "c"}};
  const Tabs tabs{{7, 2, 1, false, false}, {8, 3, 1, false, false},
                  {9, 0, 1, false, false}};
  const auto folder = [](uint64_t id) { return Item{ItemType::kFolder, id}; };
  const auto tab = [](uint64_t id) { return Item{ItemType::kTab, id}; };
  assert((Outermost(tabs, folders, {folder(1), folder(2), tab(7), tab(8), tab(9)}) ==
          std::vector<Item>{folder(1), tab(8), tab(9)}));
  assert((Outermost(tabs, folders, {tab(7), tab(8)}) ==
          std::vector<Item>{tab(7), tab(8)}));
}
}  // namespace

int main() {
  CheckSummaries();
  CheckRows();
  CheckTree();
  CheckPaint();
  CheckOutermost();
  std::cout << "sidebar model passed\n";
}
