#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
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
  bool audible = false;

  void Add(const Summary& other) {
    count += other.count;
    audible |= other.audible;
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

struct Row {
  RowKind kind;
  Item item{};
  size_t index = 0;
  size_t count = 0;
  bool selected = false;
  bool active = false;
  bool audible = false;

  // Materialize only for the viewport or a caller requesting full row text.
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
};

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
    Row row{RowKind::kEntry, e.item, e.index, 0, e.item == selected};
    if (e.item.type == ItemType::kFolder) {
      if (totals.empty()) totals = Summarize(tabs, folders);
      row.count = totals[e.index].count;
      row.audible = totals[e.index].audible;
    } else {
      row.active = e.index == tabs.active_index();
      row.audible = tabs[e.index].audible;
    }
    rows.push_back(row);
  }
  return rows;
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
