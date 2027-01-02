#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "config.h"

namespace vimbrowser::sidebar {

enum class ItemType { kNone, kParent, kFolder, kTab };

struct Item {
  ItemType type = ItemType::kNone;
  uint64_t id = 0;
  bool movable() const { return type == ItemType::kFolder || type == ItemType::kTab; }
  bool operator==(const Item&) const = default;
};

enum class RowKind { kFolderHeader, kSectionLabel, kSeparator, kEntry };

struct Entry {
  Item item;
  size_t index;
  uint64_t sort_order;
  bool pinned;

  bool operator<(const Entry& other) const {
    if (pinned != other.pinned) return pinned;
    if (sort_order != other.sort_order) return sort_order < other.sort_order;
    if (item.type != other.item.type) return item.type == ItemType::kFolder;
    return item.id < other.item.id;
  }
};

// Search and the normal folder view share the same ordering and stable ids.
// Indexes are valid for this pass only. No renderer queries or label formatting.
template <class Tabs>
std::vector<Entry> OrderedItems(const Tabs& tabs,
                                const std::vector<SavedSidebarFolder>& folders,
                                std::optional<uint64_t> parent) {
  std::vector<Entry> entries;
  if (!parent || folders.empty()) entries.reserve(tabs.size() + folders.size());
  for (size_t i = 0; i < folders.size(); ++i) {
    const auto& f = folders[i];
    if (!parent || f.parent_id == *parent)
      entries.push_back({{ItemType::kFolder, f.id}, i, f.sort_order, f.pinned});
  }
  for (size_t i = 0; i < tabs.size(); ++i) {
    const auto& t = tabs[i];
    if (!parent || t.folder_id == *parent)
      entries.push_back({{ItemType::kTab, t.id}, i, t.sidebar_sort_order, t.pinned});
  }
  if (!std::is_sorted(entries.begin(), entries.end()))
    std::sort(entries.begin(), entries.end());
  return entries;
}

struct Summary {
  size_t count = 0;
  size_t audible = 0;

  void Add(const Summary& other) {
    count += other.count;
    audible += other.audible;
  }
};

// Sum each folder once, from leaves to roots. Deep sessions need neither
// recursion nor a set of visited ancestors for each individual tab.
template <class Tabs>
std::vector<Summary> Summarize(const Tabs& tabs,
                               const std::vector<SavedSidebarFolder>& folders) {
  const size_t n = folders.size();
  std::unordered_map<uint64_t, size_t> by_id;
  by_id.reserve(n);
  for (size_t i = 0; i < n; ++i) by_id.emplace(folders[i].id, i);
  std::vector<Summary> totals(n);
  for (const auto& tab : tabs) {
    if (!tab.folder_id) continue;
    if (auto it = by_id.find(tab.folder_id); it != by_id.end())
      totals[it->second].Add({1, tab.audible});
  }
  std::vector<size_t> parent(n, n), children(n), leaves;
  leaves.reserve(n);
  for (size_t i = 0; i < n; ++i) {
    if (!folders[i].parent_id) continue;
    if (auto it = by_id.find(folders[i].parent_id); it != by_id.end()) {
      parent[i] = it->second;
      ++children[it->second];
    }
  }
  for (size_t i = 0; i < n; ++i) {
    if (!children[i]) leaves.push_back(i);
  }
  while (!leaves.empty()) {
    const size_t i = leaves.back();
    leaves.pop_back();
    const size_t p = parent[i];
    if (p != n) {
      totals[p].Add(totals[i]);
      if (!--children[p]) leaves.push_back(p);
    }
  }
  // A malformed saved cycle should still count each descendant exactly once.
  // Only cycles remain after all incoming trees have been folded.
  for (size_t i = 0; i < n; ++i) {
    if (!children[i]) continue;
    Summary sum;
    size_t j = i;
    do {
      sum.Add(totals[j]);
      children[j] = 0;
      j = parent[j];
    } while (j != i);
    do {
      totals[j] = sum;
      j = parent[j];
    } while (j != i);
  }
  return totals;
}

// Where a row draws its sound and star marks: before its name, right
// after it, or at the row's right end.
enum class Marks { kBefore, kAfter, kRight };

enum class Color { kText, kMuted, kGuide, kAccent, kWarning, kError };

// The terminal columns of a monospace font. Enough for names and addresses.
inline int Columns(char32_t c) {
  if ((c >= 0x300 && c <= 0x36f) || (c >= 0x200b && c <= 0x200f) ||
      (c >= 0xfe00 && c <= 0xfe0f)) {
    return 0;
  }
  const bool wide = (c >= 0x1100 && c <= 0x115f) || (c >= 0x2e80 && c <= 0xa4cf) ||
                    (c >= 0xac00 && c <= 0xd7a3) || (c >= 0xf900 && c <= 0xfaff) ||
                    (c >= 0xfe30 && c <= 0xfe6f) || (c >= 0xff00 && c <= 0xff60) ||
                    (c >= 0xffe0 && c <= 0xffe6) || (c >= 0x1f300 && c <= 0x1faff) ||
                    (c >= 0x20000 && c <= 0x3fffd);
  return wide ? 2 : 1;
}

// Calls back with each code point and the bytes it takes. Broken bytes count
// as one character each.
template <class Visit>
void EachChar(std::string_view text, Visit visit) {
  for (size_t i = 0; i < text.size();) {
    const auto lead = static_cast<unsigned char>(text[i]);
    size_t size = lead < 0x80 ? 1 : lead >> 5 == 6 ? 2 : lead >> 4 == 14 ? 3
                  : lead >> 3 == 30 ? 4 : 1;
    char32_t c = size == 1 ? lead : lead & (0xff >> (size + 1));
    for (size_t k = 1; k < size; ++k) {
      if (i + k >= text.size() || (text[i + k] & 0xc0) != 0x80) {
        size = 1;
        c = lead;
        break;
      }
      c = c << 6 | (text[i + k] & 0x3f);
    }
    if (!visit(c, size)) return;
    i += size;
  }
}

inline int TextColumns(std::string_view text) {
  int columns = 0;
  EachChar(text, [&](char32_t c, size_t) {
    columns += Columns(c);
    return true;
  });
  return columns;
}

inline std::string CutToColumns(std::string_view text, int width) {
  if (width <= 0) return {};
  if (TextColumns(text) <= width) return std::string(text);
  size_t bytes = 0;
  int columns = 0;
  EachChar(text, [&](char32_t c, size_t size) {
    if (columns + Columns(c) > width - 1) return false;
    columns += Columns(c);
    bytes += size;
    return true;
  });
  return std::string(text.substr(0, bytes)) + "…";
}

// One row as the sidebar draws it. Spans count UTF-16 units, as textfields do.
struct Painted {
  struct Span {
    uint32_t from, to;
    Color color;
    bool operator==(const Span&) const = default;
  };

  // A line through the middle of a text column, over the row's full height.
  struct Line {
    int column;
    Color color;
    bool operator==(const Line&) const = default;
  };

  std::string text;
  std::vector<Span> spans;
  std::vector<Line> lines;
  Color color = Color::kText;
  bool bold = false;
  bool selected_background = false;
  int columns = 0;
  uint32_t units = 0;

  bool operator==(const Painted&) const = default;

  void Add(std::string_view part, std::optional<Color> tint = {}) {
    const uint32_t from = units;
    EachChar(part, [&](char32_t c, size_t) {
      units += c > 0xffff ? 2 : 1;
      columns += Columns(c);
      return true;
    });
    text += part;
    if (!tint || *tint == color || from == units) return;
    if (!spans.empty() && spans.back().to == from && spans.back().color == *tint) {
      spans.back().to = units;
    } else {
      spans.push_back({from, units, *tint});
    }
  }

  void AddLine(Color tint) {
    lines.push_back({columns, tint});
    Add("  ");
  }

  void PadTo(int width) {
    if (columns < width) Add(std::string(static_cast<size_t>(width - columns), ' '));
  }
};

// The cursor, the visual range and a delete waiting for its second key.
struct RowState {
  bool in_range = false;
  bool pending_delete = false;
};

struct Row {
  RowKind kind;
  Item item{};
  size_t index = 0;
  size_t count = 0;
  bool selected = false;
  bool active = false;
  // Folders count their tabs.
  size_t audible = 0;
  bool starred = false;
  // Tree view: the folder that lists the row, how deep it is, and the level
  // of the guide below the folder that takes the next new tab.
  uint64_t parent = 0;
  int depth = 0;
  int accent_level = -1;
  bool expanded = false;

  // The full text for callers that are not drawing.
  template <class Tabs>
  std::string Text(const Tabs& tabs,
                   const std::vector<SavedSidebarFolder>& folders) const {
    switch (kind) {
      case RowKind::kFolderHeader: return " " + folders[index].name + "/";
      case RowKind::kSectionLabel: return " Pinned";
      case RowKind::kSeparator: return " ────────────────────── ";
      case RowKind::kEntry: break;
    }
    std::string label = selected ? "▸ " : active ? "• " : "  ";
    if (audible) label += "◉ ";
    if (item.type == ItemType::kParent) return label + "..";
    if (item.type == ItemType::kFolder)
      return label + "📁 " + folders[index].name + "/ " + std::to_string(count);
    return label + DisplayUrl(tabs[index].url);
  }

  // Materialize only for the viewport.
  template <class Tabs>
  Painted Paint(const Tabs& tabs, const std::vector<SavedSidebarFolder>& folders,
                int width, Marks marks, RowState state = {}) const {
    Painted out;
    if (kind == RowKind::kFolderHeader || kind == RowKind::kSectionLabel) {
      out.bold = true;
      out.Add(kind == RowKind::kSectionLabel
                  ? " Pinned"
                  : " " + CutToColumns(folders[index].name, width - 2) + "/");
      return out;
    }
    // Deep rows keep the innermost guides and room for a name.
    const int guides = std::min(depth, std::max(0, width - 14) / 2);
    const auto add_guides = [&] {
      for (int i = 0; i < guides; ++i) {
        out.AddLine(i + depth - guides == accent_level ? Color::kAccent
                                                       : Color::kGuide);
      }
    };
    if (kind == RowKind::kSeparator) {
      out.color = Color::kMuted;
      out.Add(depth ? "  " : " ");
      add_guides();
      std::string rule;
      while (out.columns + static_cast<int>(rule.size() / 3) < width - 1) rule += "─";
      out.Add(rule);
      return out;
    }

    out.color = state.pending_delete ? Color::kError
                : selected || active ? Color::kText
                                     : Color::kMuted;
    out.bold = active && !state.pending_delete;
    out.selected_background = selected || state.in_range;
    if (state.in_range && !selected) {
      out.AddLine(state.pending_delete ? Color::kError : Color::kMuted);
    } else if (selected) {
      out.Add("▸ ", state.pending_delete ? Color::kError : Color::kAccent);
    } else {
      out.Add("  ");
    }
    add_guides();
    if (item.type == ItemType::kParent) {
      out.Add("..");
      return out;
    }

    const bool folder = item.type == ItemType::kFolder;
    std::string name = folder ? folders[index].name + "/" : DisplayUrl(tabs[index].url);
    if (folder && !expanded) name += " " + std::to_string(count);
    if (folder) out.Add(expanded ? "📂 " : "📁 ");

    // An open folder's tabs show their own marks right below it.
    std::string sound, star;
    if (audible && !expanded) {
      sound = (audible == 1 ? "" : audible > 99 ? "99+" : std::to_string(audible)) + "◉";
    }
    if (starred) star = "★";
    const auto add_marks = [&](bool mirrored) {
      const auto sound_mark = [&] { if (!sound.empty()) out.Add(sound, Color::kAccent); };
      const auto star_mark = [&] { if (!star.empty()) out.Add(star, Color::kWarning); };
      mirrored ? star_mark() : sound_mark();
      if (!sound.empty() && !star.empty()) out.Add(" ");
      mirrored ? sound_mark() : star_mark();
    };
    int marks_width = TextColumns(sound) + TextColumns(star) +
                      (!sound.empty() && !star.empty() ? 1 : 0);
    if (marks_width && marks == Marks::kBefore) {
      add_marks(false);
      out.Add(" ");
      marks_width = 0;
    }
    // Marks leave one column after the name and one before the border.
    const int tail = marks_width ? marks_width + 2 : 0;
    const int room = std::max(0, width - out.columns - tail);
    out.Add(CutToColumns(name, room));
    if (marks_width) {
      if (marks == Marks::kRight) out.PadTo(width - tail);
      out.Add(" ");
      add_marks(marks == Marks::kRight);
    }
    return out;
  }
};

// Everything a folder or tab entry shows that does not depend on its place.
template <class Tabs>
Row EntryRow(const Tabs& tabs, const std::vector<SavedSidebarFolder>& folders,
             const Entry& e, Item selected, std::vector<Summary>& totals) {
  Row row{RowKind::kEntry, e.item, e.index, 0, e.item == selected};
  if (e.item.type == ItemType::kFolder) {
    if (totals.empty()) totals = Summarize(tabs, folders);
    row.count = totals[e.index].count;
    row.audible = totals[e.index].audible;
    row.parent = folders[e.index].parent_id;
  } else {
    const auto& tab = tabs[e.index];
    row.active = e.index == tabs.active_index();
    row.audible = tab.audible;
    row.starred = tab.starred;
    row.parent = tab.folder_id;
  }
  return row;
}

template <class Tabs>
std::vector<Row> Rows(const Tabs& tabs,
                      const std::vector<SavedSidebarFolder>& folders,
                      const std::vector<Entry>& entries,
                      std::optional<uint64_t> parent, Item selected) {
  std::vector<Row> rows;
  rows.reserve(entries.size() + 4);
  if (parent && *parent) {
    for (size_t i = 0; i < folders.size(); ++i) {
      if (folders[i].id == *parent) {
        rows.push_back({RowKind::kFolderHeader, {}, i});
        break;
      }
    }
    const Item back{ItemType::kParent};
    rows.push_back({RowKind::kEntry, back, 0, 0, back == selected});
  }

  bool pinned = false;
  std::vector<Summary> totals;
  for (const auto& e : entries) {
    if (pinned != e.pinned) {
      pinned = e.pinned;
      rows.push_back({pinned ? RowKind::kSectionLabel : RowKind::kSeparator});
    }
    rows.push_back(EntryRow(tabs, folders, e, selected, totals));
  }
  return rows;
}

// Folders open in place. Only the top level names its pinned section, every
// level separates it. `destination` is the folder that takes the next new tab.
template <class Tabs>
std::vector<Row> TreeRows(const Tabs& tabs,
                          const std::vector<SavedSidebarFolder>& folders,
                          Item selected, uint64_t destination) {
  std::unordered_map<uint64_t, std::vector<Entry>> lists;
  for (const auto& e : OrderedItems(tabs, folders, std::nullopt)) {
    lists[e.item.type == ItemType::kFolder ? folders[e.index].parent_id
                                           : tabs[e.index].folder_id].push_back(e);
  }

  struct Level {
    const std::vector<Entry>* entries;
    size_t next = 0;
    bool pinned = false;
    int accent = -1;
  };
  std::vector<Row> rows;
  std::vector<Summary> totals;
  std::unordered_set<uint64_t> opened;
  std::vector<Level> levels{{&lists[0]}};
  while (!levels.empty()) {
    Level& level = levels.back();
    const int depth = static_cast<int>(levels.size()) - 1;
    if (level.next == level.entries->size()) {
      levels.pop_back();
      continue;
    }
    const Entry& e = (*level.entries)[level.next];
    if (level.pinned != e.pinned) {
      level.pinned = e.pinned;
      if (!e.pinned || !depth) {
        Row line{e.pinned ? RowKind::kSectionLabel : RowKind::kSeparator};
        line.depth = depth;
        line.accent_level = level.accent;
        rows.push_back(line);
      }
    }
    ++level.next;
    Row row = EntryRow(tabs, folders, e, selected, totals);
    row.depth = depth;
    row.accent_level = level.accent;
    const int accent = e.item.type == ItemType::kFolder && e.item.id == destination
                           ? depth : level.accent;
    row.expanded = e.item.type == ItemType::kFolder && folders[e.index].expanded &&
                   opened.insert(e.item.id).second;
    rows.push_back(row);
    if (row.expanded) {
      if (auto it = lists.find(e.item.id); it != lists.end())
        levels.push_back({&it->second, 0, false, accent});
    }
  }
  return rows;
}

// One line for each unbroken stretch of rows, so few views draw them all.
struct LineRun {
  int column;
  Color color;
  size_t first, count;
  bool operator==(const LineRun&) const = default;
};

inline void AddLines(std::vector<LineRun>& runs, size_t row,
                     const std::vector<Painted::Line>& lines) {
  for (const auto& line : lines) {
    const auto above = std::find_if(runs.begin(), runs.end(), [&](const auto& run) {
      return run.column == line.column && run.color == line.color &&
             run.first + run.count == row;
    });
    if (above != runs.end()) {
      ++above->count;
    } else {
      runs.push_back({line.column, line.color, row, 1});
    }
  }
}

// Selecting a folder already selects what is inside it.
template <class Tabs>
std::vector<Item> Outermost(const Tabs& tabs,
                            const std::vector<SavedSidebarFolder>& folders,
                            const std::vector<Item>& items) {
  std::unordered_set<uint64_t> chosen;
  for (const Item& item : items)
    if (item.type == ItemType::kFolder) chosen.insert(item.id);
  if (chosen.empty()) return items;
  std::unordered_map<uint64_t, uint64_t> parents;
  for (const auto& f : folders) parents.emplace(f.id, f.parent_id);
  std::vector<Item> result;
  for (const Item& item : items) {
    uint64_t at = 0;
    if (item.type == ItemType::kFolder) {
      if (auto it = parents.find(item.id); it != parents.end()) at = it->second;
    } else if (const auto index = tabs.Find(item.id)) {
      at = tabs[*index].folder_id;
    }
    size_t steps = 0;
    while (at && !chosen.contains(at) && steps++ <= folders.size()) {
      const auto it = parents.find(at);
      at = it == parents.end() ? 0 : it->second;
    }
    if (!chosen.contains(at)) result.push_back(item);
  }
  return result;
}

// Shift+J/K moves an eighth of the visible list, like half of half a page.
inline int ShiftJkRows(size_t viewport_rows) {
  return static_cast<int>(std::max<size_t>(1, viewport_rows / 2 / 4));
}

// Use the same inclusive interval for painting and for bulk operations. A
// separator inside the interval doesn't itself become a selected item.
struct VisualRange {
  size_t first = 0, end = 0;

  VisualRange(const std::vector<Row>& rows, Item anchor, Item selected) {
    if (!anchor.movable() || !selected.movable()) return;
    size_t a = rows.size(), b = rows.size();
    for (size_t i = 0; i < rows.size(); ++i) {
      if (rows[i].item == anchor) a = i;
      if (rows[i].item == selected) b = i;
    }
    if (a < rows.size() && b < rows.size()) {
      first = std::min(a, b);
      end = std::max(a, b) + 1;
    }
  }

  bool Contains(size_t index, Item item) const {
    return index >= first && index < end && item.movable();
  }
};

}  // namespace vimbrowser::sidebar
