#include "browser_window.h"

#include "browser_window_internal.h"
#include "json_output.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "config.h"
#include "include/base/cef_callback.h"
#include "include/cef_navigation_entry.h"
#include "include/wrapper/cef_closure_task.h"

namespace vimbrowser {
namespace {

bool ValidFolderName(const std::string& name) {
  if (name.empty() || name == "." || name == ".." ||
      name.find('/') != std::string::npos) {
    return false;
  }
  return std::none_of(name.begin(), name.end(),
                      [](unsigned char c) { return c < 0x20 || c == 0x7f; });
}

} // namespace

bool BrowserWindow::MatchesSidebarSearch(const sidebar::Entry& entry,
                                         const std::string& query) const {
  if (entry.item.type == SidebarItemType::kFolder) {
    return ContainsCaseInsensitive(persisted_.sidebar_folders[entry.index].name,
                                   query);
  }
  const auto& tab = tabs_[entry.index];
  if (ContainsCaseInsensitive(tab.url, query)) return true;
  // Use the visible navigation entry only for interactive title searches.
  if (auto browser = tab.client ? tab.client->browser() : nullptr) {
    if (auto host = browser->GetHost()) {
      if (auto navigation = host->GetVisibleNavigationEntry()) {
        return ContainsCaseInsensitive(tab.url + " " + navigation->GetTitle().ToString(),
                                       query);
      }
    }
  }
  return false;
}

std::vector<BrowserWindow::SidebarDisplayRow>
BrowserWindow::BuildSidebarDisplayRows() const {
  const auto query = ActiveSidebarSearchQuery();
  if (query.empty() && sidebar_tree_) {
    return sidebar::TreeRows(tabs_, persisted_.sidebar_folders,
                             sidebar_selected_item_, SidebarDestinationFolder());
  }
  std::optional<uint64_t> parent;
  if (query.empty()) parent = current_sidebar_folder_id_;
  auto entries = sidebar::OrderedItems(tabs_, persisted_.sidebar_folders, parent);
  if (!query.empty()) {
    std::erase_if(entries, [&](const auto& e) { return !MatchesSidebarSearch(e, query); });
  }
  return sidebar::Rows(tabs_, persisted_.sidebar_folders, entries, parent,
                       sidebar_selected_item_);
}

void BrowserWindow::EnsureSidebarSelection() {
  if (!SidebarFolderExists(current_sidebar_folder_id_)) {
    current_sidebar_folder_id_ = 0;
  }
  const bool searching = !ActiveSidebarSearchQuery().empty();
  const SidebarItemRef item = sidebar_selected_item_;
  const bool exists = (item.type == SidebarItemType::kFolder && item.id &&
                       SidebarFolderExists(item.id)) ||
                      (item.type == SidebarItemType::kTab && tabs_.Find(item.id));
  if (exists && searching) return;
  if (sidebar_tree_) {
    if (!exists) {
      // The folder that listed the cursor, else the page on screen.
      if (current_sidebar_folder_id_ && !searching) {
        sidebar_selected_item_ = {SidebarItemType::kFolder,
                                  current_sidebar_folder_id_};
      } else if (!tabs_.empty() &&
                 tabs_[tabs_.active_index()].folder_id == 0) {
        sidebar_selected_item_ = {SidebarItemType::kTab, tabs_.active_id()};
      } else {
        sidebar_selected_item_ = {};
        for (const SidebarDisplayRow& row : BuildSidebarDisplayRows()) {
          if (row.kind != SidebarRowKind::kEntry) continue;
          sidebar_selected_item_ = row.item;
          break;
        }
      }
    }
    // The folder context follows the cursor: it is the folder that lists it.
    current_sidebar_folder_id_ = SidebarItemFolder(sidebar_selected_item_);
    if (!searching) RevealSidebarFolder(current_sidebar_folder_id_);
    return;
  }

  if (item.type == SidebarItemType::kParent && !searching &&
      current_sidebar_folder_id_ != 0) {
    return;
  }
  if (exists && SidebarItemFolder(item) == current_sidebar_folder_id_) return;

  if (current_sidebar_folder_id_ != 0) {
    sidebar_selected_item_ = {SidebarItemType::kParent, 0};
    return;
  }
  if (tabs_.active_index() < tabs_.size() && tabs_[tabs_.active_index()].folder_id == 0) {
    sidebar_selected_item_ = {SidebarItemType::kTab, tabs_[tabs_.active_index()].id};
    return;
  }

  sidebar_selected_item_ = {};
  const std::vector<SidebarDisplayRow> rows = BuildSidebarDisplayRows();
  for (const SidebarDisplayRow& row : rows) {
    if (row.kind == SidebarRowKind::kEntry) {
      sidebar_selected_item_ = row.item;
      break;
    }
  }
}

uint64_t BrowserWindow::SidebarItemFolder(const SidebarItemRef& item) const {
  if (item.type == SidebarItemType::kFolder) {
    const SidebarFolder* folder = FindSidebarFolder(item.id);
    return folder ? folder->parent_id : 0;
  }
  if (item.type == SidebarItemType::kTab) {
    const std::optional<size_t> index = tabs_.Find(item.id);
    return index ? tabs_[*index].folder_id : 0;
  }
  return current_sidebar_folder_id_;
}

uint64_t BrowserWindow::SidebarDestinationFolder() const {
  if (sidebar_tree_ && sidebar_selected_item_.type == SidebarItemType::kFolder) {
    if (const SidebarFolder* folder =
            FindSidebarFolder(sidebar_selected_item_.id);
        folder && folder->expanded) {
      return folder->id;
    }
  }
  return current_sidebar_folder_id_;
}

bool BrowserWindow::IsSidebarFolderOpen(uint64_t folder_id) const {
  for (size_t steps = persisted_.sidebar_folders.size(); folder_id; --steps) {
    const SidebarFolder* folder = FindSidebarFolder(folder_id);
    if (!folder || !folder->expanded || !steps) return false;
    folder_id = folder->parent_id;
  }
  return true;
}

void BrowserWindow::RevealSidebarFolder(uint64_t folder_id) {
  for (size_t steps = persisted_.sidebar_folders.size(); folder_id && steps;
       --steps) {
    SidebarFolder* folder = FindSidebarFolder(folder_id);
    if (!folder) return;
    folder->expanded = true;
    folder_id = folder->parent_id;
  }
}

void BrowserWindow::SetSidebarFolderExpanded(uint64_t folder_id, bool expanded) {
  SidebarFolder* folder = FindSidebarFolder(folder_id);
  if (!folder) return;
  folder->expanded = expanded;
  sidebar_selected_item_ = {SidebarItemType::kFolder, folder_id};
  sidebar_visual_anchor_ = {};
  sidebar_pending_keys_.clear();
  ScheduleStateSave();
  if (RefreshSidebar()) Layout();
}

// `l`: open the folder under the cursor, or step into it when it is open.
void BrowserWindow::OpenSelectedSidebarItem() {
  const SidebarItemRef item = sidebar_selected_item_;
  if (item.type == SidebarItemType::kFolder && sidebar_tree_ &&
      ActiveSidebarSearchQuery().empty()) {
    const SidebarFolder* folder = FindSidebarFolder(item.id);
    if (!folder) return;
    if (!folder->expanded) {
      SetSidebarFolderExpanded(item.id, true);
      return;
    }
    const auto inside =
        sidebar::OrderedItems(tabs_, persisted_.sidebar_folders, item.id);
    if (!inside.empty()) {
      sidebar_selected_item_ = inside.front().item;
      RefreshSidebar();
    }
    return;
  }
  if (item.type == SidebarItemType::kFolder ||
      item.type == SidebarItemType::kParent) {
    ActivateSidebarItem(item);
  }
}

// `h`: close the folder under the cursor, or the one that lists the cursor.
void BrowserWindow::CloseSelectedSidebarFolder() {
  if (!sidebar_tree_ || !ActiveSidebarSearchQuery().empty()) {
    LeaveSidebarFolder();
    return;
  }
  const SidebarItemRef item = sidebar_selected_item_;
  const SidebarFolder* folder =
      item.type == SidebarItemType::kFolder ? FindSidebarFolder(item.id) : nullptr;
  const uint64_t closing = folder && folder->expanded ? folder->id
                                                      : SidebarItemFolder(item);
  if (closing) SetSidebarFolderExpanded(closing, false);
}

void BrowserWindow::SetSidebarTree(bool tree) {
  if (sidebar_tree_ == tree) return;
  sidebar_tree_ = tree;
  sidebar_visual_anchor_ = {};
  SaveState();
  if (RefreshSidebar()) Layout();
}

// `<` and `>`: marks before the names, right after them, or at the right end.
void BrowserWindow::StepSidebarMarks(int delta) {
  const int next = std::clamp(static_cast<int>(sidebar_marks_) + delta, 0,
                              static_cast<int>(sidebar::Marks::kRight));
  if (next == static_cast<int>(sidebar_marks_)) return;
  sidebar_marks_ = static_cast<sidebar::Marks>(next);
  SaveState();
  RefreshSidebar();
}

// `H` and `L`: the cursor goes to the next tab with sound, wherever it is.
void BrowserWindow::MoveSidebarSelectionToAudible(int direction) {
  EnsureSidebarSelection();
  // Every tab in the order the open tree would list it.
  std::vector<SidebarFolder> open = persisted_.sidebar_folders;
  for (SidebarFolder& folder : open) folder.expanded = true;
  const auto rows = sidebar::TreeRows(tabs_, open, sidebar_selected_item_, 0);
  const size_t count = rows.size();
  const auto selected = std::find_if(rows.begin(), rows.end(),
                                     [](const auto& row) { return row.selected; });
  const size_t from = selected == rows.end()
                          ? (direction > 0 ? count - 1 : 0)
                          : static_cast<size_t>(selected - rows.begin());
  for (size_t step = 1; step <= count; ++step) {
    const auto& row =
        rows[(direction > 0 ? from + step : from + count - step) % count];
    if (row.item.type != SidebarItemType::kTab || !row.audible) continue;
    sidebar_search_highlights_visible_ = false;
    sidebar_visual_anchor_ = {};
    sidebar_selected_item_ = row.item;
    current_sidebar_folder_id_ = SidebarItemFolder(row.item);
    if (RefreshSidebar()) Layout();
    return;
  }
}

// `[` and `]`: the cursor goes to the previous or next listed folder.
void BrowserWindow::MoveSidebarSelectionToFolder(int direction) {
  EnsureSidebarSelection();
  const auto rows = BuildSidebarDisplayRows();
  const size_t count = rows.size();
  const auto selected = std::find_if(rows.begin(), rows.end(),
                                     [](const auto& row) { return row.selected; });
  const size_t from = selected == rows.end()
                          ? (direction > 0 ? count - 1 : 0)
                          : static_cast<size_t>(selected - rows.begin());
  for (size_t step = 1; step <= count; ++step) {
    const auto& row =
        rows[(direction > 0 ? from + step : from + count - step) % count];
    if (row.item.type != SidebarItemType::kFolder) continue;
    sidebar_selected_item_ = row.item;
    RefreshSidebar();
    return;
  }
}

void BrowserWindow::ToggleSelectedTabStar() {
  bool any = false, all = true;
  const auto items = SelectedSidebarItems();
  for (const auto& item : items) {
    if (const auto index = item.type == SidebarItemType::kTab
                               ? tabs_.Find(item.id) : std::nullopt) {
      any = true;
      all &= tabs_[*index].starred;
    }
  }
  if (!any) return;
  for (const auto& item : items) {
    if (const auto index = item.type == SidebarItemType::kTab
                               ? tabs_.Find(item.id) : std::nullopt) {
      tabs_[*index].starred = !all;
    }
  }
  sidebar_visual_anchor_ = {};
  SaveState();
  RefreshSidebar();
}

void BrowserWindow::RevealTabInSidebar(size_t index) {
  if (index >= tabs_.size()) {
    return;
  }
  current_sidebar_folder_id_ =
      SidebarFolderExists(tabs_[index].folder_id) ? tabs_[index].folder_id : 0;
  tabs_[index].folder_id = current_sidebar_folder_id_;
  sidebar_selected_item_ = {SidebarItemType::kTab, tabs_[index].id};
  sidebar_visual_anchor_ = {};
  sidebar_search_highlights_visible_ = false;
  sidebar_pending_keys_.clear();
}

void BrowserWindow::MoveSidebarSelection(int delta) {
  if (delta == 0) {
    return;
  }
  EnsureSidebarSelection();
  const std::vector<SidebarDisplayRow> rows = BuildSidebarDisplayRows();
  std::vector<SidebarItemRef> items;
  const bool visual_active =
      sidebar_visual_anchor_.type != SidebarItemType::kNone;
  for (const SidebarDisplayRow& row : rows) {
    if (row.kind == SidebarRowKind::kEntry &&
        (!visual_active || row.item.type == SidebarItemType::kFolder ||
         row.item.type == SidebarItemType::kTab)) {
      items.push_back(row.item);
    }
  }
  if (items.empty()) {
    sidebar_selected_item_ = {};
    RefreshSidebar();
    return;
  }
  auto selected = std::find(items.begin(), items.end(), sidebar_selected_item_);
  int index =
      selected == items.end() ? 0 : static_cast<int>(selected - items.begin());
  index = std::clamp(index + delta, 0,
                     static_cast<int>(items.size()) - 1);
  sidebar_selected_item_ = items[static_cast<size_t>(index)];
  sidebar_pending_keys_.clear();
  RefreshSidebar();
}

// From the page Shift+J/K goes to the sidebar and its next row. In the sidebar
// it is the large step: an eighth of the visible list, without opening anything.
void BrowserWindow::MoveSidebarSelectionByKey(int direction) {
  const bool in_sidebar = focus_area_ == FocusArea::kTabSidebar;
  if (!in_sidebar) SetFocusArea(FocusArea::kTabSidebar);
  const int rows =
      in_sidebar ? sidebar::ShiftJkRows(SidebarViewportRowCapacity(
                       SidebarFixedRowCount(BuildSidebarDisplayRows())))
                 : 1;
  MoveSidebarSelection(direction * rows);
}

void BrowserWindow::MoveSidebarSelectionToEdge(bool last) {
  EnsureSidebarSelection();
  const std::vector<SidebarDisplayRow> rows = BuildSidebarDisplayRows();
  SidebarItemRef target;
  for (const SidebarDisplayRow& row : rows) {
    if (row.kind != SidebarRowKind::kEntry) {
      continue;
    }
    target = row.item;
    if (!last) {
      break;
    }
  }
  if (target.type == SidebarItemType::kNone) {
    return;
  }
  sidebar_selected_item_ = target;
  sidebar_pending_keys_.clear();
  RefreshSidebar();
}

size_t BrowserWindow::SidebarFixedRowCount(
    const std::vector<SidebarDisplayRow>& rows) const {
  return !rows.empty() && rows.front().kind == SidebarRowKind::kFolderHeader
             ? 1
             : 0;
}

size_t BrowserWindow::SidebarViewportRowCapacity(size_t fixed_rows) const {
  const int window_height = window_ ? std::max(1, window_->GetBounds().height)
                                    : 800;
  const bool bottom_row_reserved = show_statusline_ || IsSidebarSearchMode();
  const int main_height = std::max(
      1, window_height - (bottom_row_reserved ? kStatusBarHeight : 0));
  const size_t total_rows = std::min(
      kSidebarMaxRenderedRows,
      static_cast<size_t>(std::max(1, main_height / kSidebarRowHeight)));
  return total_rows > fixed_rows ? total_rows - fixed_rows : 0;
}

size_t BrowserWindow::SnapSidebarScrollOffset(
    const std::vector<SidebarDisplayRow>& rows,
    size_t fixed_rows,
    size_t viewport_rows,
    size_t offset,
    int direction) const {
  if (fixed_rows >= rows.size() || viewport_rows == 0) {
    return 0;
  }

  const size_t scrollable_rows = rows.size() - fixed_rows;
  const size_t max_start =
      scrollable_rows > viewport_rows ? scrollable_rows - viewport_rows : 0;
  const size_t clamped = std::min(offset, max_start);
  auto kind_at = [&](size_t row) {
    return rows[fixed_rows + row].kind;
  };
  auto is_section_start = [&](size_t row) {
    return row < scrollable_rows &&
           kind_at(row) == SidebarRowKind::kSectionLabel &&
           row + 1 < scrollable_rows &&
           kind_at(row + 1) == SidebarRowKind::kEntry;
  };
  auto reveal_preceding_label = [&](size_t row) {
    if (direction < 0 && row > 0 &&
        kind_at(row) == SidebarRowKind::kEntry &&
        kind_at(row - 1) == SidebarRowKind::kSectionLabel) {
      return row - 1;
    }
    return row;
  };
  auto usable_start = [&](size_t row) -> std::optional<size_t> {
    if (is_section_start(row)) {
      return row;
    }
    if (kind_at(row) == SidebarRowKind::kEntry) {
      return reveal_preceding_label(row);
    }
    return std::nullopt;
  };

  if (const std::optional<size_t> current = usable_start(clamped)) {
    return *current;
  }

  auto scan = [&](int step) -> std::optional<size_t> {
    int64_t row = static_cast<int64_t>(clamped) + step;
    while (row >= 0 && row <= static_cast<int64_t>(max_start)) {
      if (const std::optional<size_t> candidate =
              usable_start(static_cast<size_t>(row))) {
        return candidate;
      }
      row += step;
    }
    return std::nullopt;
  };

  if (direction > 0) {
    if (const std::optional<size_t> down = scan(1)) return *down;
    if (const std::optional<size_t> up = scan(-1)) return *up;
  } else if (direction < 0) {
    if (const std::optional<size_t> up = scan(-1)) return *up;
    if (const std::optional<size_t> down = scan(1)) return *down;
  } else {
    if (const std::optional<size_t> down = scan(1)) return *down;
    if (const std::optional<size_t> up = scan(-1)) return *up;
  }
  return clamped;
}

void BrowserWindow::EnsureSidebarSelectionVisible(
    const std::vector<SidebarDisplayRow>& rows) {
  const size_t fixed_rows = SidebarFixedRowCount(rows);
  const size_t viewport_rows = SidebarViewportRowCapacity(fixed_rows);
  if (fixed_rows >= rows.size() || viewport_rows == 0) {
    sidebar_scroll_offset_ = 0;
    return;
  }

  const size_t scrollable_rows = rows.size() - fixed_rows;
  const size_t max_start =
      scrollable_rows > viewport_rows ? scrollable_rows - viewport_rows : 0;
  sidebar_scroll_offset_ = std::min(sidebar_scroll_offset_, max_start);

  const auto selected = std::find_if(
      rows.begin() + static_cast<std::ptrdiff_t>(fixed_rows), rows.end(),
      [](const SidebarDisplayRow& row) { return row.selected; });
  if (selected == rows.end()) {
    return;
  }

  const size_t cursor_row = static_cast<size_t>(
      selected - rows.begin() - static_cast<std::ptrdiff_t>(fixed_rows));
  if (cursor_row < sidebar_scroll_offset_) {
    sidebar_scroll_offset_ = cursor_row;
    if (cursor_row && rows[fixed_rows + cursor_row - 1].kind ==
                          SidebarRowKind::kSectionLabel) {
      --sidebar_scroll_offset_;
    }
  } else if (cursor_row >= sidebar_scroll_offset_ + viewport_rows) {
    sidebar_scroll_offset_ = cursor_row - viewport_rows + 1;
  }
}

// Match Exocortex's cursor-aware Ctrl+E/Y/D/U/F/B sidebar behavior: line
// scrolling keeps the selected buffer row sticky until it reaches an edge,
// half-page scrolling moves viewport and selection together, and page scrolling
// places the selection at the entering page's top/bottom edge. Display-only
// section labels and separators never become selected.
bool BrowserWindow::ScrollSidebarByKey(char key) {
  EnsureSidebarSelection();
  const std::vector<SidebarDisplayRow> rows = BuildSidebarDisplayRows();
  const size_t fixed_rows = SidebarFixedRowCount(rows);
  const size_t viewport_rows = SidebarViewportRowCapacity(fixed_rows);
  if (fixed_rows >= rows.size() || viewport_rows == 0) {
    return true;
  }

  const size_t total_rows = rows.size() - fixed_rows;
  const size_t max_start =
      total_rows > viewport_rows ? total_rows - viewport_rows : 0;
  const auto selected = std::find_if(
      rows.begin() + static_cast<std::ptrdiff_t>(fixed_rows), rows.end(),
      [](const SidebarDisplayRow& row) { return row.selected; });
  if (selected == rows.end()) {
    return true;
  }

  const size_t current_cursor = static_cast<size_t>(
      selected - rows.begin() - static_cast<std::ptrdiff_t>(fixed_rows));
  const size_t current_start = std::min(sidebar_scroll_offset_, max_start);
  int direction = 0;  // Positive scrolls toward later rows.
  int64_t next_start = static_cast<int64_t>(current_start);
  int64_t next_cursor = static_cast<int64_t>(current_cursor);
  bool place_cursor_at_top = false;
  bool place_cursor_at_bottom = false;

  switch (key) {
    case 'E':
      direction = 1;
      ++next_start;
      break;
    case 'Y':
      direction = -1;
      --next_start;
      break;
    case 'D': {
      direction = 1;
      const size_t amount = viewport_rows / 2;
      next_start += static_cast<int64_t>(amount);
      next_cursor += static_cast<int64_t>(amount);
      break;
    }
    case 'U': {
      direction = -1;
      const size_t amount = viewport_rows / 2;
      next_start -= static_cast<int64_t>(amount);
      next_cursor -= static_cast<int64_t>(amount);
      break;
    }
    case 'F': {
      direction = 1;
      const size_t amount = viewport_rows > 2 ? viewport_rows - 2 : 1;
      next_start += static_cast<int64_t>(amount);
      place_cursor_at_top = true;
      break;
    }
    case 'B': {
      direction = -1;
      const size_t amount = viewport_rows > 2 ? viewport_rows - 2 : 1;
      next_start -= static_cast<int64_t>(amount);
      place_cursor_at_bottom = true;
      break;
    }
    default:
      return false;
  }

  next_start = std::clamp<int64_t>(next_start, 0,
                                   static_cast<int64_t>(max_start));
  next_cursor = std::clamp<int64_t>(next_cursor, 0,
                                    static_cast<int64_t>(total_rows - 1));
  if (key == 'E' || key == 'Y') {
    const int64_t view_end =
        next_start + static_cast<int64_t>(viewport_rows) - 1;
    next_cursor = std::clamp(next_cursor, next_start, view_end);
    next_cursor = std::min<int64_t>(next_cursor,
                                    static_cast<int64_t>(total_rows - 1));
  }

  const size_t snapped_start = SnapSidebarScrollOffset(
      rows, fixed_rows, viewport_rows, static_cast<size_t>(next_start),
      direction);
  if (place_cursor_at_top) {
    next_cursor = static_cast<int64_t>(snapped_start);
  } else if (place_cursor_at_bottom) {
    next_cursor = std::min<int64_t>(
        static_cast<int64_t>(total_rows - 1),
        static_cast<int64_t>(snapped_start + viewport_rows - 1));
  }

  auto row_kind = [&](size_t row) {
    return rows[fixed_rows + row].kind;
  };
  auto nearest_entry = [&](size_t target,
                           int preferred_step) -> std::optional<size_t> {
    target = std::min(target, total_rows - 1);
    if (row_kind(target) == SidebarRowKind::kEntry) {
      return target;
    }
    auto scan = [&](int step) -> std::optional<size_t> {
      int64_t row = static_cast<int64_t>(target) + step;
      while (row >= 0 && row < static_cast<int64_t>(total_rows)) {
        if (row_kind(static_cast<size_t>(row)) == SidebarRowKind::kEntry) {
          return static_cast<size_t>(row);
        }
        row += step;
      }
      return std::nullopt;
    };
    if (preferred_step < 0) {
      if (const std::optional<size_t> before = scan(-1)) return before;
      return scan(1);
    }
    if (const std::optional<size_t> after = scan(1)) return after;
    return scan(-1);
  };

  const size_t target_row = static_cast<size_t>(next_cursor);
  const int preferred_step = target_row < current_cursor
                                 ? -1
                                 : target_row > current_cursor ? 1 : 0;
  const std::optional<size_t> target =
      nearest_entry(target_row, preferred_step);
  if (!target) {
    return true;
  }
  sidebar_selected_item_ = rows[fixed_rows + *target].item;

  size_t final_start = snapped_start;
  if (direction > 0 && current_start < total_rows &&
      row_kind(current_start) == SidebarRowKind::kSectionLabel &&
      current_cursor > current_start &&
      current_cursor < current_start + viewport_rows) {
    const size_t previous_selectable_slot =
        current_cursor - current_start - 1;
    final_start = *target > previous_selectable_slot
                      ? *target - previous_selectable_slot
                      : 0;
    final_start = std::min(final_start, max_start);
  }
  if (*target < final_start) {
    final_start = *target;
  } else if (*target >= final_start + viewport_rows) {
    final_start = *target - viewport_rows + 1;
  }
  sidebar_scroll_offset_ = std::min(final_start, max_start);
  sidebar_pending_keys_.clear();
  RefreshSidebar();
  return true;
}

void BrowserWindow::ActivateSidebarItem(const SidebarItemRef& item) {
  sidebar_selected_item_ = item;
  if (item.type == SidebarItemType::kParent) {
    LeaveSidebarFolder();
    return;
  }
  if (item.type == SidebarItemType::kFolder && sidebar_tree_) {
    const SidebarFolder* folder = FindSidebarFolder(item.id);
    if (!folder) return;
    // A found folder opens where it lives.
    const bool found = std::exchange(sidebar_search_highlights_visible_, false);
    SetSidebarFolderExpanded(item.id, found || !folder->expanded);
    return;
  }
  if (item.type == SidebarItemType::kFolder) {
    if (sidebar_search_highlights_visible_) {
      sidebar_search_highlights_visible_ = false;
      if (const SidebarFolder* folder = FindSidebarFolder(item.id)) {
        current_sidebar_folder_id_ = folder->parent_id;
      }
    }
    EnterSidebarFolder(item.id);
    return;
  }
  if (item.type == SidebarItemType::kTab) {
    if (const std::optional<size_t> index = tabs_.Find(item.id)) {
      sidebar_search_highlights_visible_ = false;
      ActivateTab(*index);
    }
  }
}

void BrowserWindow::EnterSidebarFolder(uint64_t folder_id) {
  const SidebarFolder* folder = FindSidebarFolder(folder_id);
  if (!folder || folder->parent_id != current_sidebar_folder_id_) {
    return;
  }
  current_sidebar_folder_id_ = folder_id;
  sidebar_selected_item_ = {SidebarItemType::kParent, 0};
  sidebar_visual_anchor_ = {};
  sidebar_pending_keys_.clear();
  SaveState();
  if (RefreshSidebar()) {
    Layout();
  }
}

void BrowserWindow::LeaveSidebarFolder() {
  const SidebarFolder* folder = FindSidebarFolder(current_sidebar_folder_id_);
  if (!folder) {
    current_sidebar_folder_id_ = 0;
    EnsureSidebarSelection();
  } else {
    const uint64_t leaving = folder->id;
    current_sidebar_folder_id_ = folder->parent_id;
    sidebar_selected_item_ = {SidebarItemType::kFolder, leaving};
  }
  sidebar_visual_anchor_ = {};
  sidebar_pending_keys_.clear();
  SaveState();
  if (RefreshSidebar()) {
    Layout();
  }
}

void BrowserWindow::ToggleSidebarVisualSelection() {
  if (sidebar_selected_item_.type != SidebarItemType::kFolder &&
      sidebar_selected_item_.type != SidebarItemType::kTab) {
    return;
  }
  sidebar_visual_anchor_ = sidebar_visual_anchor_.type == SidebarItemType::kNone
                               ? sidebar_selected_item_
                               : SidebarItemRef{};
  sidebar_pending_keys_.clear();
  RefreshSidebar();
}

void BrowserWindow::ToggleSelectedSidebarItemPinned() {
  if (sidebar_selected_item_.type == SidebarItemType::kFolder) {
    const SidebarFolder* folder = FindSidebarFolder(sidebar_selected_item_.id);
    if (folder) {
      SetFolderPinned(folder->id, !folder->pinned);
    }
    return;
  }
  if (sidebar_selected_item_.type == SidebarItemType::kTab) {
    const std::optional<size_t> selected_index =
        tabs_.Find(sidebar_selected_item_.id);
    if (selected_index) {
      SetTabPinned(sidebar_selected_item_.id, !tabs_[*selected_index].pinned);
    }
  }
}

bool BrowserWindow::SetSidebarItemPinned(const SidebarItemRef& item,
                                         bool pinned) {
  uint64_t parent_id = 0;
  uint64_t* selected_order = nullptr;
  bool* selected_pinned = nullptr;
  if (item.type == SidebarItemType::kFolder) {
    SidebarFolder* folder = FindSidebarFolder(item.id);
    if (!folder) {
      return false;
    }
    parent_id = folder->parent_id;
    selected_order = &folder->sort_order;
    selected_pinned = &folder->pinned;
  } else if (item.type == SidebarItemType::kTab) {
    const std::optional<size_t> index = tabs_.Find(item.id);
    if (!index) {
      return false;
    }
    parent_id = tabs_[*index].folder_id;
    selected_order = &tabs_[*index].sidebar_sort_order;
    selected_pinned = &tabs_[*index].pinned;
  } else {
    return false;
  }
  if (*selected_pinned == pinned) {
    return true;
  }

  struct Sibling {
    uint64_t order = 0;
    uint64_t* order_ref = nullptr;
    SidebarItemRef item;
  };
  if (pinned) {
    uint64_t bottom = 0;
    for (const SidebarFolder& folder : persisted_.sidebar_folders) {
      if (!(item.type == SidebarItemType::kFolder && folder.id == item.id) &&
          folder.parent_id == parent_id && folder.pinned) {
        bottom = std::max(bottom, folder.sort_order);
      }
    }
    for (const Tab& tab : tabs_) {
      if (!(item.type == SidebarItemType::kTab && tab.id == item.id) &&
          tab.folder_id == parent_id && tab.pinned) {
        bottom = std::max(bottom, tab.sidebar_sort_order);
      }
    }
    *selected_pinned = true;
    *selected_order = bottom <= std::numeric_limits<uint64_t>::max() - 1024
                          ? bottom + 1024
                          : bottom;
  } else {
    std::vector<Sibling> siblings;
    for (SidebarFolder& folder : persisted_.sidebar_folders) {
      if (!(item.type == SidebarItemType::kFolder && folder.id == item.id) &&
          folder.parent_id == parent_id && !folder.pinned) {
        siblings.push_back({folder.sort_order,
                            &folder.sort_order,
                            {SidebarItemType::kFolder, folder.id}});
      }
    }
    for (Tab& tab : tabs_) {
      if (!(item.type == SidebarItemType::kTab && tab.id == item.id) &&
          tab.folder_id == parent_id && !tab.pinned) {
        siblings.push_back({tab.sidebar_sort_order,
                            &tab.sidebar_sort_order,
                            {SidebarItemType::kTab, tab.id}});
      }
    }
    std::sort(siblings.begin(), siblings.end(),
              [](const Sibling& a, const Sibling& b) {
                if (a.order != b.order)
                  return a.order < b.order;
                if (a.item.type != b.item.type) {
                  return a.item.type == SidebarItemType::kFolder;
                }
                return a.item.id < b.item.id;
              });
    *selected_pinned = false;
    *selected_order = 1024;
    for (size_t i = 0; i < siblings.size(); ++i) {
      *siblings[i].order_ref = (i + 2) * 1024;
    }
  }
  SaveState();
  if (RefreshSidebar()) {
    Layout();
  }
  return true;
}

bool BrowserWindow::SetTabPinned(uint64_t tab_id, bool pinned) {
  return SetSidebarItemPinned({SidebarItemType::kTab, tab_id}, pinned);
}

bool BrowserWindow::SetFolderPinned(uint64_t folder_id, bool pinned) {
  return SetSidebarItemPinned({SidebarItemType::kFolder, folder_id}, pinned);
}

bool BrowserWindow::IsSidebarSearchMode() const {
  return mode_ == Mode::kSidebarSearchForward ||
         mode_ == Mode::kSidebarSearchBackward;
}

std::string BrowserWindow::ActiveSidebarSearchQuery() const {
  if (IsSidebarSearchMode()) {
    const std::string input =
        command_text_.size() > 1 ? command_text_.substr(1) : std::string();
    if (!input.empty()) {
      return input;
    }
  }
  return sidebar_search_highlights_visible_ ? sidebar_search_query_
                                            : std::string();
}

std::optional<BrowserWindow::SidebarItemRef>
BrowserWindow::FindSidebarSearchMatch(const std::string& query,
                                      const SidebarItemRef& from,
                                      bool forward) const {
  if (query.empty()) {
    return std::nullopt;
  }
  const auto entries =
      sidebar::OrderedItems(tabs_, persisted_.sidebar_folders, std::nullopt);
  if (entries.empty()) {
    return std::nullopt;
  }
  const auto origin = std::find_if(
      entries.begin(), entries.end(),
      [&](const sidebar::Entry& entry) { return entry.item == from; });
  int index = origin == entries.end()
                  ? (forward ? -1 : static_cast<int>(entries.size()))
                  : static_cast<int>(origin - entries.begin());
  for (size_t step = 1; step <= entries.size(); ++step) {
    index = forward ? (index + 1) % static_cast<int>(entries.size())
                    : (index - 1 + static_cast<int>(entries.size())) %
                          static_cast<int>(entries.size());
    if (MatchesSidebarSearch(entries[static_cast<size_t>(index)], query)) {
      return entries[static_cast<size_t>(index)].item;
    }
  }
  return std::nullopt;
}

void BrowserWindow::BeginSidebarSearch(bool forward) {
  sidebar_search_saved_item_ = sidebar_selected_item_;
  sidebar_search_saved_folder_id_ = current_sidebar_folder_id_;
  sidebar_search_saved_scroll_offset_ = sidebar_scroll_offset_;
  sidebar_search_forward_ = forward;
  sidebar_visual_anchor_ = {};
  BeginCommandText(forward ? "/" : "?");
  mode_ = forward ? Mode::kSidebarSearchForward : Mode::kSidebarSearchBackward;
  ClearCommandAutocomplete();
  UpdateSidebarSearchLive();
  Layout();
}

void BrowserWindow::RestoreSidebarSearchOrigin() {
  current_sidebar_folder_id_ =
      SidebarFolderExists(sidebar_search_saved_folder_id_)
          ? sidebar_search_saved_folder_id_
          : 0;
  sidebar_selected_item_ = sidebar_search_saved_item_;
  sidebar_scroll_offset_ = sidebar_search_saved_scroll_offset_;
  EnsureSidebarSelection();
}

void BrowserWindow::UpdateSidebarSearchLive() {
  if (!IsSidebarSearchMode()) {
    return;
  }
  const std::string input =
      command_text_.size() > 1 ? command_text_.substr(1) : std::string();
  if (input.empty()) {
    RestoreSidebarSearchOrigin();
    RefreshSidebar();
    return;
  }
  if (const std::optional<SidebarItemRef> match = FindSidebarSearchMatch(
          input, sidebar_search_saved_item_, sidebar_search_forward_)) {
    sidebar_selected_item_ = *match;
  }
  RefreshSidebar();
}

void BrowserWindow::CommitSidebarSearch() {
  if (!IsSidebarSearchMode()) {
    return;
  }
  const std::string input =
      command_text_.size() > 1 ? command_text_.substr(1) : std::string();
  if (!input.empty()) {
    sidebar_search_query_ = input;
    sidebar_search_highlights_visible_ = true;
    UpdateSidebarSearchLive();
  }
  sidebar_search_committing_ = true;
  CancelCommand();
  sidebar_search_committing_ = false;
  RefreshSidebar();
}

bool BrowserWindow::JumpSidebarSearch(bool forward) {
  if (sidebar_search_query_.empty()) {
    return false;
  }
  const std::optional<SidebarItemRef> match = FindSidebarSearchMatch(
      sidebar_search_query_, sidebar_selected_item_, forward);
  if (!match) {
    return false;
  }
  sidebar_search_highlights_visible_ = true;
  sidebar_selected_item_ = *match;
  sidebar_visual_anchor_ = {};
  RefreshSidebar();
  return true;
}

void BrowserWindow::ClearSidebarSearchHighlights() {
  if (!sidebar_search_highlights_visible_) {
    return;
  }
  sidebar_search_highlights_visible_ = false;
  sidebar_visual_anchor_ = {};
  if (sidebar_selected_item_.type == SidebarItemType::kFolder) {
    if (const SidebarFolder* folder =
            FindSidebarFolder(sidebar_selected_item_.id)) {
      current_sidebar_folder_id_ = folder->parent_id;
    }
  } else if (sidebar_selected_item_.type == SidebarItemType::kTab) {
    if (const std::optional<size_t> index =
            tabs_.Find(sidebar_selected_item_.id)) {
      current_sidebar_folder_id_ = tabs_[*index].folder_id;
    }
  }
  EnsureSidebarSelection();
  RefreshSidebar();
}

std::vector<BrowserWindow::SidebarItemRef>
BrowserWindow::SelectedSidebarItems() const {
  if (!sidebar_selected_item_.movable()) return {};
  if (!sidebar_visual_anchor_.movable()) return {sidebar_selected_item_};

  const auto rows = BuildSidebarDisplayRows();
  const sidebar::VisualRange visual(rows, sidebar_visual_anchor_,
                                    sidebar_selected_item_);
  if (!visual.end) return {sidebar_selected_item_};
  std::vector<SidebarItemRef> selected;
  for (size_t i = visual.first; i < visual.end; ++i) {
    if (rows[i].item.movable()) selected.push_back(rows[i].item);
  }
  return sidebar::Outermost(tabs_, persisted_.sidebar_folders, selected);
}

// The cursor stays in the removed block's place: the row below it in the same
// section and folder, else the one above. Only an emptied section lets it cross.
BrowserWindow::SidebarItemRef
BrowserWindow::SidebarFocusTargetAfterRemovingItems(
    const std::vector<SidebarItemRef>& items) const {
  const auto rows = BuildSidebarDisplayRows();
  const bool flat = !ActiveSidebarSearchQuery().empty();
  const auto listed = [&](const SidebarItemRef& item) {
    return std::find(items.begin(), items.end(), item) != items.end();
  };
  // Rows inside a removed folder go with it.
  const auto leaves = [&](const SidebarDisplayRow& row) {
    if (listed(row.item)) return true;
    uint64_t folder = row.item.movable() ? SidebarItemFolder(row.item) : 0;
    for (size_t steps = 0;
         folder && steps <= persisted_.sidebar_folders.size(); ++steps) {
      if (listed({SidebarItemType::kFolder, folder})) return true;
      folder = SidebarItemFolder({SidebarItemType::kFolder, folder});
    }
    return false;
  };
  const auto section = [&](const SidebarDisplayRow& row) -> std::optional<bool> {
    if (row.item.type == SidebarItemType::kFolder) {
      return persisted_.sidebar_folders[row.index].pinned;
    }
    if (row.item.type == SidebarItemType::kTab) return tabs_[row.index].pinned;
    return std::nullopt;
  };
  const auto removed = std::find_if(rows.begin(), rows.end(), [&](const auto& row) {
    return row.kind == SidebarRowKind::kEntry && listed(row.item);
  });
  SidebarItemRef below, above;
  if (removed == rows.end()) {
    for (const auto& row : rows) {
      if (row.kind == SidebarRowKind::kEntry && !leaves(row)) return row.item;
    }
    return {};
  }
  const auto same = [&](const SidebarDisplayRow& row) {
    return section(row) == section(*removed) &&
           (flat || row.parent == removed->parent);
  };
  for (auto row = removed + 1; row != rows.end(); ++row) {
    if (row->kind != SidebarRowKind::kEntry || leaves(*row)) continue;
    if (same(*row)) return row->item;
    if (below.type == SidebarItemType::kNone) below = row->item;
  }
  for (auto row = removed; row != rows.begin();) {
    --row;
    if (row->kind != SidebarRowKind::kEntry || leaves(*row)) continue;
    if (same(*row)) return row->item;
    if (above.type == SidebarItemType::kNone) above = row->item;
  }
  return above.type != SidebarItemType::kNone ? above : below;
}

void BrowserWindow::BeginCreateFolderPrompt() {
  sidebar_prompt_ = {SidebarPromptPurpose::kCreateFolder, 0,
                     sidebar_visual_anchor_.type == SidebarItemType::kNone
                         ? std::vector<SidebarItemRef>{}
                         : SelectedSidebarItems()};
  sidebar_pending_keys_.clear();
  BeginCommandText(":folder-create ");
}

void BrowserWindow::BeginMoveSidebarItemsPrompt() {
  const std::vector<SidebarItemRef> items = SelectedSidebarItems();
  if (items.empty()) {
    return;
  }
  sidebar_prompt_ = {SidebarPromptPurpose::kMoveItems, 0, items};
  sidebar_pending_keys_.clear();
  BeginCommandText(":folder-move ");
}

void BrowserWindow::BeginRenameFolderPrompt() {
  if (sidebar_selected_item_.type != SidebarItemType::kFolder ||
      !SidebarFolderExists(sidebar_selected_item_.id)) {
    return;
  }
  sidebar_prompt_ = {
      SidebarPromptPurpose::kRenameFolder, sidebar_selected_item_.id, {}};
  sidebar_pending_keys_.clear();
  BeginCommandText(":folder-rename ");
}

void BrowserWindow::AppendFolderDestinationMatches(
    const std::string& prefix, const std::vector<SidebarItemRef>& moving_items,
    std::vector<CompletionItem>& matches) const {
  const std::string folded = ToLowerAscii(Trim(prefix));
  auto matches_prefix = [&](const std::string& value) {
    return folded.empty() || StartsWithCaseInsensitive(value, folded) ||
           ContainsCaseInsensitive(value, "/" + folded);
  };
  // Where the items already are is no destination.
  std::optional<uint64_t> common;
  for (size_t i = 0; i < moving_items.size(); ++i) {
    const uint64_t folder = SidebarItemFolder(moving_items[i]);
    if (i && common != folder) {
      common.reset();
      break;
    }
    common = folder;
  }
  std::vector<CompletionItem> folders, nearby;
  for (const SidebarFolder& folder : persisted_.sidebar_folders) {
    bool valid = true;
    for (const SidebarItemRef& item : moving_items) {
      if (item.type == SidebarItemType::kFolder &&
          (item.id == folder.id ||
           SidebarFolderIsDescendantOf(folder.id, item.id))) {
        valid = false;
        break;
      }
    }
    const std::string path = SidebarFolderPath(folder.id);
    if (!valid || folder.id == common || !matches_prefix(path)) {
      continue;
    }
    const std::string parent_path = SidebarFolderPath(folder.parent_id);
    (folder.parent_id == current_sidebar_folder_id_ ? nearby : folders).push_back(
        {path, parent_path.empty() ? "top-level" : "in " + parent_path});
  }
  for (auto* list : {&nearby, &folders}) {
    std::sort(list->begin(), list->end(),
              [](const CompletionItem& a, const CompletionItem& b) {
                return ToLowerAscii(a.name) < ToLowerAscii(b.name);
              });
    matches.insert(matches.end(), list->begin(), list->end());
  }
  if (current_sidebar_folder_id_ != 0 && matches_prefix("..")) {
    matches.push_back({"..", "parent folder"});
  }
  if (common != uint64_t{0} && matches_prefix("/")) {
    matches.push_back({"/", "root folder"});
  }
}

bool BrowserWindow::CommitSidebarFolderCommand(const std::string& command,
                                               const std::string& args) {
  if (command != ":folder-create" && command != ":folder-move" &&
      command != ":folder-rename") {
    return false;
  }

  const SidebarPromptContext prompt = sidebar_prompt_;
  sidebar_prompt_ = {};
  const std::string value = Trim(args);
  if (command == ":folder-create") {
    const std::vector<SidebarItemRef> items =
        prompt.purpose == SidebarPromptPurpose::kCreateFolder
            ? prompt.items
            : std::vector<SidebarItemRef>{};
    CancelCommand();
    if (CreateSidebarFolder(value, current_sidebar_folder_id_, items) == 0) {
      SetStatusOutput("invalid or duplicate folder name");
    }
    return true;
  }
  if (command == ":folder-rename") {
    const uint64_t folder_id =
        prompt.purpose == SidebarPromptPurpose::kRenameFolder
            ? prompt.folder_id
            : (sidebar_selected_item_.type == SidebarItemType::kFolder
                   ? sidebar_selected_item_.id
                   : 0);
    CancelCommand();
    if (!RenameSidebarFolder(folder_id, value)) {
      SetStatusOutput("invalid or duplicate folder name");
    }
    return true;
  }

  const std::vector<SidebarItemRef> items =
      prompt.purpose == SidebarPromptPurpose::kMoveItems
          ? prompt.items
          : SelectedSidebarItems();
  if (value.empty() || value == "/" || value == "..") {
    CancelCommand();
    MoveSidebarItemsOut(items, /*to_top_level=*/value != "..");
    return true;
  }
  const std::optional<uint64_t> destination =
      ResolveSidebarFolderDestination(value, items);
  CancelCommand();
  if (!destination || !MoveSidebarItems(items, *destination)) {
    SetStatusOutput("unknown or invalid folder destination");
  }
  return true;
}

uint64_t
BrowserWindow::CreateSidebarFolder(std::string name, uint64_t parent_id,
                                   const std::vector<SidebarItemRef>& items) {
  name = Trim(std::move(name));
  if (!ValidFolderName(name) ||
      (parent_id != 0 && !SidebarFolderExists(parent_id))) {
    return 0;
  }
  for (const SidebarFolder& folder : persisted_.sidebar_folders) {
    if (folder.parent_id == parent_id &&
        ToLowerAscii(folder.name) == ToLowerAscii(name)) {
      return 0;
    }
  }

  uint64_t shell_sort_order = NextSidebarSortOrder(parent_id);
  for (const SidebarItemRef& item : items) {
    if (item.type == SidebarItemType::kFolder) {
      const SidebarFolder* folder = FindSidebarFolder(item.id);
      if (folder && folder->parent_id == parent_id) {
        shell_sort_order = std::min(shell_sort_order, folder->sort_order);
      }
    } else if (item.type == SidebarItemType::kTab) {
      const std::optional<size_t> index = tabs_.Find(item.id);
      if (index && tabs_[*index].folder_id == parent_id) {
        shell_sort_order =
            std::min(shell_sort_order, tabs_[*index].sidebar_sort_order);
      }
    }
  }
  const uint64_t id = next_folder_id_++;
  persisted_.sidebar_folders.push_back(
      {id, parent_id, shell_sort_order, std::move(name)});
  if (!items.empty()) {
    MoveSidebarItems(items, id);
  }
  current_sidebar_folder_id_ = parent_id;
  sidebar_selected_item_ = {SidebarItemType::kFolder, id};
  sidebar_visual_anchor_ = {};
  SaveState();
  if (RefreshSidebar()) {
    Layout();
  }
  return id;
}

bool BrowserWindow::RenameSidebarFolder(uint64_t folder_id, std::string name) {
  SidebarFolder* folder = FindSidebarFolder(folder_id);
  name = Trim(std::move(name));
  if (!folder || !ValidFolderName(name)) {
    return false;
  }
  for (const SidebarFolder& sibling : persisted_.sidebar_folders) {
    if (sibling.id != folder_id && sibling.parent_id == folder->parent_id &&
        ToLowerAscii(sibling.name) == ToLowerAscii(name)) {
      return false;
    }
  }
  folder->name = std::move(name);
  SaveState();
  RefreshSidebar();
  return true;
}

bool BrowserWindow::MoveSidebarItems(const std::vector<SidebarItemRef>& items,
                                     uint64_t destination_folder_id) {
  if (items.empty() || (destination_folder_id != 0 &&
                        !SidebarFolderExists(destination_folder_id))) {
    return false;
  }

  std::vector<SidebarItemRef> unique_items;
  for (const SidebarItemRef& item : items) {
    if ((item.type != SidebarItemType::kFolder &&
         item.type != SidebarItemType::kTab) ||
        std::find(unique_items.begin(), unique_items.end(), item) !=
            unique_items.end()) {
      continue;
    }
    if (item.type == SidebarItemType::kFolder) {
      const SidebarFolder* folder = FindSidebarFolder(item.id);
      if (!folder || item.id == destination_folder_id ||
          SidebarFolderIsDescendantOf(destination_folder_id, item.id)) {
        return false;
      }
    } else if (!tabs_.Find(item.id)) {
      return false;
    }
    unique_items.push_back(item);
  }
  if (unique_items.empty()) {
    return false;
  }

  const bool selected_moves_out_of_view =
      ActiveSidebarSearchQuery().empty() &&
      (sidebar_tree_ ? !IsSidebarFolderOpen(destination_folder_id)
                     : destination_folder_id != current_sidebar_folder_id_) &&
      std::find(unique_items.begin(), unique_items.end(),
                sidebar_selected_item_) != unique_items.end();
  const SidebarItemRef focus_after_move =
      selected_moves_out_of_view
          ? SidebarFocusTargetAfterRemovingItems(unique_items)
          : SidebarItemRef{};

  uint64_t order = NextSidebarSortOrder(destination_folder_id);
  for (const SidebarItemRef& item : unique_items) {
    if (item.type == SidebarItemType::kFolder) {
      SidebarFolder* folder = FindSidebarFolder(item.id);
      folder->parent_id = destination_folder_id;
      folder->sort_order = order;
    } else {
      const std::optional<size_t> index = tabs_.Find(item.id);
      tabs_[*index].folder_id = destination_folder_id;
      tabs_[*index].sidebar_sort_order = order;
    }
    order += 1024;
  }
  sidebar_visual_anchor_ = {};
  if (selected_moves_out_of_view) {
    sidebar_selected_item_ = focus_after_move;
  }
  EnsureSidebarSelection();
  SaveState();
  if (RefreshSidebar()) {
    Layout();
  }
  return true;
}

bool BrowserWindow::MoveSelectedSidebarItem(int delta, bool to_end) {
  if (delta == 0 || !ActiveSidebarSearchQuery().empty()) return false;
  const std::vector<SidebarItemRef> moving = SelectedSidebarItems();
  if (moving.empty()) return false;
  const uint64_t parent = SidebarItemFolder(moving.front());
  auto siblings =
      sidebar::OrderedItems(tabs_, persisted_.sidebar_folders, parent);
  const auto is_moving = [&](const sidebar::Entry& entry) {
    return std::find(moving.begin(), moving.end(), entry.item) != moving.end();
  };
  const auto first = std::find_if(siblings.begin(), siblings.end(), is_moving);
  const auto last = std::find_if_not(first, siblings.end(), is_moving);
  // One block inside one folder and one section.
  if (static_cast<size_t>(last - first) != moving.size() ||
      std::any_of(first, last, [&](const auto& entry) {
        return entry.pinned != first->pinned;
      })) {
    return false;
  }
  const bool pinned = first->pinned;
  if (delta < 0) {
    if (first == siblings.begin() || (first - 1)->pinned != pinned) return false;
    auto target = first - 1;
    while (to_end && target != siblings.begin() &&
           (target - 1)->pinned == pinned) {
      --target;
    }
    std::rotate(target, first, last);
  } else {
    if (last == siblings.end() || last->pinned != pinned) return false;
    auto target = last + 1;
    while (to_end && target != siblings.end() && target->pinned == pinned) {
      ++target;
    }
    std::rotate(first, last, target);
  }
  uint64_t order = 0;
  for (const sidebar::Entry& entry : siblings) {
    SetSidebarItemOrder(entry, order += 1024);
  }
  SaveState();
  RefreshSidebar();
  return true;
}

// Out of the folder that lists them, to just above it.
bool BrowserWindow::MoveSidebarItemsOut(
    const std::vector<SidebarItemRef>& items, bool to_top_level) {
  if (items.empty()) return false;
  const SidebarFolder* from = FindSidebarFolder(SidebarItemFolder(items.front()));
  if (!from) return false;
  for (size_t steps = persisted_.sidebar_folders.size(); to_top_level && steps;
       --steps) {
    const SidebarFolder* above = FindSidebarFolder(from->parent_id);
    if (!above) break;
    from = above;
  }
  const uint64_t folder_id = from->id, parent = from->parent_id;
  if (!MoveSidebarItems(items, parent)) return false;

  auto siblings =
      sidebar::OrderedItems(tabs_, persisted_.sidebar_folders, parent);
  const auto moved_end = std::stable_partition(
      siblings.begin(), siblings.end(), [&](const sidebar::Entry& entry) {
        return std::find(items.begin(), items.end(), entry.item) != items.end();
      });
  const auto folder = std::find_if(
      moved_end, siblings.end(), [&](const sidebar::Entry& entry) {
        return entry.item == SidebarItemRef{SidebarItemType::kFolder, folder_id};
      });
  std::rotate(siblings.begin(), moved_end, folder);
  uint64_t order = 0;
  for (const sidebar::Entry& entry : siblings) {
    SetSidebarItemOrder(entry, order += 1024);
  }
  SaveState();
  RefreshSidebar();
  return true;
}

bool BrowserWindow::DeleteSidebarFolder(uint64_t folder_id, bool unwrap) {
  const SidebarFolder* folder_ptr = FindSidebarFolder(folder_id);
  if (!folder_ptr) {
    return false;
  }
  const uint64_t parent_id = folder_ptr->parent_id;

  std::unordered_set<uint64_t> deleted_folders;
  if (!unwrap) {
    deleted_folders.insert(folder_id);
    bool changed = true;
    while (changed) {
      changed = false;
      for (const SidebarFolder& folder : persisted_.sidebar_folders) {
        if (deleted_folders.contains(folder.parent_id) &&
            deleted_folders.insert(folder.id).second) {
          changed = true;
        }
      }
    }
  }

  auto recursively_removed = [&](const SidebarItemRef& item) {
    if (unwrap) {
      return item.type == SidebarItemType::kFolder && item.id == folder_id;
    }
    if (item.type == SidebarItemType::kFolder) {
      return deleted_folders.contains(item.id);
    }
    if (item.type == SidebarItemType::kTab) {
      const std::optional<size_t> index = tabs_.Find(item.id);
      return index && deleted_folders.contains(tabs_[*index].folder_id);
    }
    return false;
  };
  std::vector<SidebarItemRef> removed_items;
  for (const SidebarDisplayRow& row : BuildSidebarDisplayRows()) {
    if (row.kind == SidebarRowKind::kEntry && recursively_removed(row.item)) {
      removed_items.push_back(row.item);
    }
  }
  const bool selected_removed = recursively_removed(sidebar_selected_item_);
  SidebarItemRef focus_after_delete =
      selected_removed ? SidebarFocusTargetAfterRemovingItems(removed_items)
                       : SidebarItemRef{};

  if (unwrap && selected_removed) {
    struct ChildEntry {
      bool pinned = false;
      uint64_t order = 0;
      SidebarItemRef item;
    };
    std::vector<ChildEntry> children;
    for (const SidebarFolder& folder : persisted_.sidebar_folders) {
      if (folder.parent_id == folder_id) {
        children.push_back({folder.pinned,
                            folder.sort_order,
                            {SidebarItemType::kFolder, folder.id}});
      }
    }
    for (const Tab& tab : tabs_) {
      if (tab.folder_id == folder_id) {
        children.push_back({tab.pinned,
                            tab.sidebar_sort_order,
                            {SidebarItemType::kTab, tab.id}});
      }
    }
    std::sort(children.begin(), children.end(),
              [](const ChildEntry& a, const ChildEntry& b) {
                if (a.pinned != b.pinned)
                  return a.pinned;
                if (a.order != b.order)
                  return a.order < b.order;
                if (a.item.type != b.item.type) {
                  return a.item.type == SidebarItemType::kFolder;
                }
                return a.item.id < b.item.id;
              });
    if (!children.empty()) {
      focus_after_delete = children.front().item;
    }
  }

  if (unwrap) {
    struct OrderedItem {
      uint64_t order = 0;
      SidebarItemRef item;
    };
    auto ordered_less = [](const OrderedItem& a, const OrderedItem& b) {
      if (a.order != b.order) {
        return a.order < b.order;
      }
      if (a.item.type != b.item.type) {
        return a.item.type == SidebarItemType::kFolder;
      }
      return a.item.id < b.item.id;
    };
    std::vector<OrderedItem> parent_items;
    std::vector<OrderedItem> children;
    for (const SidebarFolder& folder : persisted_.sidebar_folders) {
      if (folder.parent_id == parent_id) {
        parent_items.push_back(
            {folder.sort_order, {SidebarItemType::kFolder, folder.id}});
      }
      if (folder.parent_id == folder_id) {
        children.push_back(
            {folder.sort_order, {SidebarItemType::kFolder, folder.id}});
      }
    }
    for (const Tab& tab : tabs_) {
      if (tab.folder_id == parent_id) {
        parent_items.push_back(
            {tab.sidebar_sort_order, {SidebarItemType::kTab, tab.id}});
      }
      if (tab.folder_id == folder_id) {
        children.push_back(
            {tab.sidebar_sort_order, {SidebarItemType::kTab, tab.id}});
      }
    }
    std::sort(parent_items.begin(), parent_items.end(), ordered_less);
    std::sort(children.begin(), children.end(), ordered_less);

    std::vector<SidebarItemRef> replacement_order;
    for (const OrderedItem& parent_item : parent_items) {
      if (parent_item.item.type == SidebarItemType::kFolder &&
          parent_item.item.id == folder_id) {
        for (const OrderedItem& child : children) {
          replacement_order.push_back(child.item);
        }
      } else {
        replacement_order.push_back(parent_item.item);
      }
    }

    for (const OrderedItem& child : children) {
      const SidebarItemRef& item = child.item;
      if (item.type == SidebarItemType::kFolder) {
        SidebarFolder* child_folder = FindSidebarFolder(item.id);
        child_folder->parent_id = parent_id;
      } else if (const std::optional<size_t> tab = tabs_.Find(item.id)) {
        tabs_[*tab].folder_id = parent_id;
      }
    }
    persisted_.sidebar_folders.erase(std::remove_if(persisted_.sidebar_folders.begin(),
                                          persisted_.sidebar_folders.end(),
                                          [&](const SidebarFolder& folder) {
                                            return folder.id == folder_id;
                                          }),
                           persisted_.sidebar_folders.end());
    for (size_t i = 0; i < replacement_order.size(); ++i) {
      const SidebarItemRef& item = replacement_order[i];
      const uint64_t order = (i + 1) * 1024;
      if (item.type == SidebarItemType::kFolder) {
        if (SidebarFolder* sibling = FindSidebarFolder(item.id)) {
          sibling->sort_order = order;
        }
      } else if (const std::optional<size_t> tab = tabs_.Find(item.id)) {
        tabs_[*tab].sidebar_sort_order = order;
      }
    }
  } else {
    const bool joined = closing_together_;
    ClosedGroup& group = ClosingGroup();
    closing_together_ = true;
    for (const SidebarFolder& folder : persisted_.sidebar_folders) {
      if (deleted_folders.contains(folder.id)) group.folders.push_back(folder);
    }
    persisted_.sidebar_folders.erase(
        std::remove_if(persisted_.sidebar_folders.begin(), persisted_.sidebar_folders.end(),
                       [&](const SidebarFolder& folder) {
                         return deleted_folders.contains(folder.id);
                       }),
        persisted_.sidebar_folders.end());
    if (deleted_folders.contains(current_sidebar_folder_id_)) {
      current_sidebar_folder_id_ =
          SidebarFolderExists(parent_id) ? parent_id : 0;
    }
    CloseTabsInDeletedSidebarFolders(deleted_folders);
    closing_together_ = joined;
  }

  if (current_sidebar_folder_id_ == folder_id) {
    current_sidebar_folder_id_ = SidebarFolderExists(parent_id) ? parent_id : 0;
  }
  if (selected_removed) {
    sidebar_selected_item_ = focus_after_delete;
  }
  sidebar_visual_anchor_ = {};
  EnsureSidebarSelection();
  SaveState();
  if (RefreshSidebar()) {
    Layout();
  }
  return true;
}

void BrowserWindow::DeleteSelectedSidebarItems() {
  const std::vector<SidebarItemRef> selected_items = SelectedSidebarItems();
  if (selected_items.empty()) {
    sidebar_pending_keys_.clear();
    return;
  }
  const bool includes_folder =
      std::any_of(selected_items.begin(), selected_items.end(),
                  [](const SidebarItemRef& item) {
                    return item.type == SidebarItemType::kFolder;
                  });
  if (includes_folder && sidebar_pending_keys_ != "d") {
    // The rows turn red until the second key.
    sidebar_pending_keys_ = "d";
    const uint64_t generation = ++sidebar_delete_generation_;
    RefreshSidebar();
    CefRefPtr<BrowserWindow> self = this;
    CefPostDelayedTask(
        TID_UI,
        base::BindOnce(&BrowserWindow::ClearSidebarDeleteConfirmation, self,
                       generation),
        kSidebarDeleteConfirmationMs);
    return;
  }
  reopened_groups_.clear();
  CloseSidebarItems(selected_items);
}

void BrowserWindow::CloseSidebarItems(
    const std::vector<SidebarItemRef>& selected_items) {
  const SidebarItemRef focus_after_delete =
      SidebarFocusTargetAfterRemovingItems(selected_items);
  const uint64_t original_folder_id = current_sidebar_folder_id_;
  const uint64_t original_active_tab_id = tabs_.active_id();
  sidebar_pending_keys_.clear();
  ++sidebar_delete_generation_;
  // The page that takes over for a closed one must not open its folders.
  std::unordered_set<uint64_t> expanded;
  for (const SidebarFolder& folder : persisted_.sidebar_folders) {
    if (folder.expanded) expanded.insert(folder.id);
  }
  auto reopened = std::exchange(reopened_groups_, {});
  ClosingGroup();
  closing_together_ = true;

  // Delete folder shells first; recursive folder deletion also closes all tabs
  // below those shells. Keep IDs, not vector indexes, because each deletion can
  // reshape both collections.
  for (const SidebarItemRef& item : selected_items) {
    if (item.type == SidebarItemType::kFolder) {
      DeleteSidebarFolder(item.id, false);
    }
  }

  std::vector<size_t> tab_indexes;
  for (const SidebarItemRef& item : selected_items) {
    if (item.type != SidebarItemType::kTab) {
      continue;
    }
    if (const std::optional<size_t> index = tabs_.Find(item.id)) {
      tab_indexes.push_back(*index);
    }
  }
  std::sort(tab_indexes.begin(), tab_indexes.end(), std::greater<size_t>());
  for (size_t index : tab_indexes) {
    if (index < tabs_.size()) {
      CloseTabAtIndex(index, CloseFocus::kPreviousTab);
    }
  }
  closing_together_ = false;
  reopened_groups_ = std::move(reopened);
  if (closed_groups_.back().folders.empty() && closed_groups_.back().tabs.empty()) {
    closed_groups_.pop_back();
  }

  for (SidebarFolder& folder : persisted_.sidebar_folders) {
    folder.expanded = expanded.contains(folder.id);
  }
  if (SidebarFolderExists(original_folder_id)) {
    current_sidebar_folder_id_ = original_folder_id;
  }
  if (!tabs_.Find(original_active_tab_id) &&
      focus_after_delete.type == SidebarItemType::kTab) {
    if (const std::optional<size_t> index =
            tabs_.Find(focus_after_delete.id)) {
      ActivateTab(*index);
    }
  }
  sidebar_selected_item_ = focus_after_delete;
  sidebar_visual_anchor_ = {};
  EnsureSidebarSelection();
  SaveState();
  if (RefreshSidebar()) {
    Layout();
  }
}

void BrowserWindow::ClearSidebarDeleteConfirmation(uint64_t generation) {
  if (generation == sidebar_delete_generation_ &&
      sidebar_pending_keys_ == "d") {
    sidebar_pending_keys_.clear();
    RefreshSidebar();
  }
}

void BrowserWindow::UnwrapSelectedSidebarFolder() {
  if (sidebar_selected_item_.type == SidebarItemType::kFolder) {
    DeleteSidebarFolder(sidebar_selected_item_.id, true);
  }
  sidebar_pending_keys_.clear();
}

void BrowserWindow::OnSidebarPointer(bool right_press, double x, double y) {
  if (!window_ || !sidebar_visible_ || native_context_menu_ ||
      active_media_permission_ || mode_ != Mode::kNormal) {
    return;
  }
  const size_t row = static_cast<size_t>(
      std::max(0.0, y * window_->GetBounds().height) / kSidebarRowHeight);
  if (x * window_->GetBounds().width >= kSidebarContentWidth ||
      row >= sidebar_rows_.size()) {
    return;
  }
  const SidebarItemRef item = sidebar_rows_[row].item;
  if (item.type == SidebarItemType::kNone) return;
  if (right_press) {
    sidebar_selected_item_ = item;
    SetFocusArea(FocusArea::kTabSidebar);
    OpenSidebarMenu();
  } else if (focus_area_ == FocusArea::kTabSidebar &&
             sidebar_selected_item_ != item) {
    sidebar_selected_item_ = item;
    sidebar_pending_keys_.clear();
    RefreshSidebar();
  }
}

// The cursor follows the pointer only in the focused sidebar, so a mouse that
// crosses it on the way to the page changes nothing.
void BrowserWindow::UpdateSidebarPointer() {
  if (!window_ || a26_shell_) return;
  const double width = std::max(1, window_->GetBounds().width);
  const double height = std::max(1, window_->GetBounds().height);
  const int rows = static_cast<int>(sidebar_rows_.size());
  sidebar_pointer_.SetArea(
      sidebar_visible_ ? kSidebarContentWidth / width : 0,
      rows * kSidebarRowHeight / height, kSidebarRowHeight / height);
  sidebar_pointer_.FollowMotion(sidebar_visible_ && mode_ == Mode::kNormal &&
                                focus_area_ == FocusArea::kTabSidebar);
}

const BrowserWindow::SidebarFolder*
BrowserWindow::FindSidebarFolder(uint64_t folder_id) const {
  if (folder_id == 0) {
    return nullptr;
  }
  const auto folder =
      std::find_if(persisted_.sidebar_folders.begin(), persisted_.sidebar_folders.end(),
                   [&](const SidebarFolder& candidate) {
                     return candidate.id == folder_id;
                   });
  return folder == persisted_.sidebar_folders.end() ? nullptr : &*folder;
}

BrowserWindow::SidebarFolder*
BrowserWindow::FindSidebarFolder(uint64_t folder_id) {
  return const_cast<SidebarFolder*>(
      std::as_const(*this).FindSidebarFolder(folder_id));
}

bool BrowserWindow::SidebarFolderExists(uint64_t folder_id) const {
  return folder_id == 0 || FindSidebarFolder(folder_id) != nullptr;
}

bool BrowserWindow::SidebarFolderIsDescendantOf(uint64_t folder_id,
                                                uint64_t ancestor_id) const {
  if (folder_id == 0 || ancestor_id == 0) {
    return false;
  }
  std::unordered_set<uint64_t> seen;
  while (folder_id != 0 && seen.insert(folder_id).second) {
    if (folder_id == ancestor_id) {
      return true;
    }
    const SidebarFolder* folder = FindSidebarFolder(folder_id);
    folder_id = folder ? folder->parent_id : 0;
  }
  return false;
}

std::string BrowserWindow::SidebarFolderPath(uint64_t folder_id) const {
  std::vector<std::string> names;
  std::unordered_set<uint64_t> seen;
  while (folder_id != 0 && seen.insert(folder_id).second) {
    const SidebarFolder* folder = FindSidebarFolder(folder_id);
    if (!folder) {
      break;
    }
    names.push_back(folder->name);
    folder_id = folder->parent_id;
  }
  std::reverse(names.begin(), names.end());
  std::string path;
  for (const std::string& name : names) {
    if (!path.empty()) {
      path.push_back('/');
    }
    path += name;
  }
  return path;
}

std::optional<uint64_t> BrowserWindow::ResolveSidebarFolderDestination(
    const std::string& text,
    const std::vector<SidebarItemRef>& moving_items) const {
  std::string normalized = Trim(text);
  while (normalized.size() > 1 && normalized.back() == '/') {
    normalized.pop_back();
  }
  if (normalized.empty()) {
    return std::nullopt;
  }
  if (normalized == "/") {
    return uint64_t{0};
  }
  if (normalized == "..") {
    const SidebarFolder* current =
        FindSidebarFolder(current_sidebar_folder_id_);
    return current ? current->parent_id : uint64_t{0};
  }

  const std::string folded = ToLowerAscii(normalized);
  const SidebarFolder* destination = nullptr;
  for (const SidebarFolder& folder : persisted_.sidebar_folders) {
    if (ToLowerAscii(SidebarFolderPath(folder.id)) == folded) {
      destination = &folder;
      break;
    }
  }
  if (!destination) {
    for (const SidebarFolder& folder : persisted_.sidebar_folders) {
      if (folder.parent_id == current_sidebar_folder_id_ &&
          ToLowerAscii(folder.name) == folded) {
        destination = &folder;
        break;
      }
    }
  }
  if (!destination) {
    for (const SidebarFolder& folder : persisted_.sidebar_folders) {
      if (ToLowerAscii(folder.name) == folded) {
        if (destination) {
          return std::nullopt;
        }
        destination = &folder;
      }
    }
  }
  if (!destination) {
    return std::nullopt;
  }
  for (const SidebarItemRef& item : moving_items) {
    if (item.type == SidebarItemType::kFolder &&
        (item.id == destination->id ||
         SidebarFolderIsDescendantOf(destination->id, item.id))) {
      return std::nullopt;
    }
  }
  return destination->id;
}

uint64_t BrowserWindow::NextSidebarSortOrder(uint64_t parent_id) const {
  uint64_t largest = 0;
  for (const SidebarFolder& folder : persisted_.sidebar_folders) {
    if (folder.parent_id == parent_id) {
      largest = std::max(largest, folder.sort_order);
    }
  }
  for (const Tab& tab : tabs_) {
    if (tab.folder_id == parent_id) {
      largest = std::max(largest, tab.sidebar_sort_order);
    }
  }
  return largest > std::numeric_limits<uint64_t>::max() - 1024 ? largest
                                                               : largest + 1024;
}

uint64_t BrowserWindow::SidebarSortOrderAfterItem(const SidebarItemRef& item) {
  struct OrderedRef {
    SidebarItemRef item;
    uint64_t* order = nullptr;
  };
  uint64_t parent_id = 0;
  if (item.type == SidebarItemType::kFolder) {
    SidebarFolder* folder = FindSidebarFolder(item.id);
    if (!folder) {
      return 0;
    }
    parent_id = folder->parent_id;
  } else if (item.type == SidebarItemType::kTab) {
    const std::optional<size_t> index = tabs_.Find(item.id);
    if (!index) {
      return 0;
    }
    parent_id = tabs_[*index].folder_id;
  } else {
    return 0;
  }

  std::vector<OrderedRef> siblings;
  for (SidebarFolder& folder : persisted_.sidebar_folders) {
    if (folder.parent_id == parent_id) {
      siblings.push_back(
          {{SidebarItemType::kFolder, folder.id}, &folder.sort_order});
    }
  }
  for (Tab& tab : tabs_) {
    if (tab.folder_id == parent_id) {
      siblings.push_back(
          {{SidebarItemType::kTab, tab.id}, &tab.sidebar_sort_order});
    }
  }
  std::sort(siblings.begin(), siblings.end(),
            [](const OrderedRef& a, const OrderedRef& b) {
              if (*a.order != *b.order) {
                return *a.order < *b.order;
              }
              if (a.item.type != b.item.type) {
                return a.item.type == SidebarItemType::kFolder;
              }
              return a.item.id < b.item.id;
            });
  auto current = std::find_if(
      siblings.begin(), siblings.end(),
      [&](const OrderedRef& sibling) { return sibling.item == item; });
  if (current == siblings.end()) {
    return 0;
  }
  const size_t index = static_cast<size_t>(current - siblings.begin());
  if (index + 1 == siblings.size()) {
    return *current->order <= std::numeric_limits<uint64_t>::max() - 1024
               ? *current->order + 1024
               : 0;
  }
  const uint64_t next_order = *siblings[index + 1].order;
  if (next_order > *current->order && next_order - *current->order > 1) {
    return *current->order + (next_order - *current->order) / 2;
  }

  for (size_t i = 0; i < siblings.size(); ++i) {
    *siblings[i].order = (i + 1) * 1024;
  }
  return *siblings[index].order + 512;
}

// First below the pinned entries of a folder.
uint64_t BrowserWindow::SidebarSortOrderAtTop(uint64_t folder_id) {
  auto entries =
      sidebar::OrderedItems(tabs_, persisted_.sidebar_folders, folder_id);
  std::erase_if(entries, [](const sidebar::Entry& entry) { return entry.pinned; });
  if (entries.empty() || entries.front().sort_order > 1) {
    return entries.empty() ? 1024 : entries.front().sort_order / 2;
  }
  for (size_t i = 0; i < entries.size(); ++i) {
    SetSidebarItemOrder(entries[i], (i + 2) * 1024);
  }
  return 1024;
}

void BrowserWindow::SetSidebarItemOrder(const sidebar::Entry& entry,
                                        uint64_t order) {
  if (entry.item.type == SidebarItemType::kFolder) {
    persisted_.sidebar_folders[entry.index].sort_order = order;
  } else {
    tabs_[entry.index].sidebar_sort_order = order;
  }
}

uint64_t BrowserWindow::NewTabFolderId() const {
  if (sidebar_visible_ || focus_area_ == FocusArea::kTabSidebar) {
    if (const uint64_t folder = SidebarDestinationFolder();
        SidebarFolderExists(folder)) {
      return folder;
    }
  }
  if (tabs_.active_index() < tabs_.size() &&
      SidebarFolderExists(tabs_[tabs_.active_index()].folder_id)) {
    return tabs_[tabs_.active_index()].folder_id;
  }
  return 0;
}

std::string BrowserWindow::SidebarJson() const {
  auto append_item_type = [](std::string& out, SidebarItemType type) {
    switch (type) {
      case SidebarItemType::kParent:
        AppendJsonString(out, "parent");
        break;
      case SidebarItemType::kFolder:
        AppendJsonString(out, "folder");
        break;
      case SidebarItemType::kTab:
        AppendJsonString(out, "tab");
        break;
      case SidebarItemType::kNone:
        AppendJsonString(out, "none");
        break;
    }
  };
  auto append_row_kind = [](std::string& out, SidebarRowKind kind) {
    switch (kind) {
      case SidebarRowKind::kFolderHeader:
        AppendJsonString(out, "folder_header");
        break;
      case SidebarRowKind::kSectionLabel:
        AppendJsonString(out, "section_label");
        break;
      case SidebarRowKind::kSeparator:
        AppendJsonString(out, "separator");
        break;
      case SidebarRowKind::kEntry:
        AppendJsonString(out, "entry");
        break;
    }
  };

  const std::string active_query = ActiveSidebarSearchQuery();
  const std::vector<SidebarDisplayRow> rows = BuildSidebarDisplayRows();
  std::string out;
  out.reserve(256 + rows.size() * 128);
  out += "{\"visible\":";
  AppendJsonBool(out, sidebar_visible_);
  out += ",\"focused\":";
  AppendJsonBool(out, focus_area_ == FocusArea::kTabSidebar);
  out += ",\"current_folder_id\":";
  AppendJsonNumber(out, SidebarDestinationFolder());
  out += ",\"folder_view\":";
  AppendJsonString(out, sidebar_tree_ ? "tree" : "navigate");
  out += ",\"selected_type\":";
  append_item_type(out, sidebar_selected_item_.type);
  out += ",\"selected_id\":";
  AppendJsonNumber(out, sidebar_selected_item_.id);
  out += ",\"scroll_offset\":";
  AppendJsonNumber(out, sidebar_scroll_offset_);
  out += ",\"viewport_rows\":";
  AppendJsonNumber(out, SidebarViewportRowCapacity(
                            SidebarFixedRowCount(rows)));
  out += ",\"search_bar_open\":";
  AppendJsonBool(out, IsSidebarSearchMode());
  out += ",\"search_filter_active\":";
  AppendJsonBool(out, !active_query.empty());
  out += ",\"search_direction\":";
  AppendJsonString(out, sidebar_search_forward_ ? "forward" : "backward");
  out += ",\"search_query\":";
  AppendJsonString(out, active_query);
  out += ",\"rows\":[";
  for (size_t i = 0; i < rows.size(); ++i) {
    if (i > 0) {
      out.push_back(',');
    }
    const SidebarDisplayRow& row = rows[i];
    out += "{\"kind\":";
    append_row_kind(out, row.kind);
    out += ",\"item_type\":";
    append_item_type(out, row.item.type);
    out += ",\"item_id\":";
    AppendJsonNumber(out, row.item.id);
    out += ",\"selected\":";
    AppendJsonBool(out, row.selected);
    out += ",\"active\":";
    AppendJsonBool(out, row.active);
    out += ",\"text\":";
    AppendJsonString(out, row.Text(tabs_, persisted_.sidebar_folders));
    if (row.item.type == SidebarItemType::kFolder) {
      out += ",\"pinned\":";
      AppendJsonBool(out, persisted_.sidebar_folders[row.index].pinned);
      out += ",\"expanded\":";
      AppendJsonBool(out, row.expanded);
    } else if (row.item.type == SidebarItemType::kTab &&
               row.index < tabs_.size()) {
      out += ",\"tab_index\":";
      AppendJsonNumber(out, row.index);
      out += ",\"pinned\":";
      AppendJsonBool(out, tabs_[row.index].pinned);
      out += ",\"starred\":";
      AppendJsonBool(out, row.starred);
    }
    if (row.item.movable()) {
      out += ",\"parent_id\":";
      AppendJsonNumber(out, row.parent);
      out += ",\"depth\":";
      AppendJsonNumber(out, row.depth);
    }
    out.push_back('}');
  }
  out += "]}";
  return out;
}

std::string BrowserWindow::FoldersJson() const {
  std::string out = "{\"current_folder_id\":";
  AppendJsonNumber(out, SidebarDestinationFolder());
  out += ",\"folders\":[";
  for (size_t i = 0; i < persisted_.sidebar_folders.size(); ++i) {
    if (i > 0) {
      out.push_back(',');
    }
    const SidebarFolder& folder = persisted_.sidebar_folders[i];
    out += "{\"id\":";
    AppendJsonNumber(out, folder.id);
    out += ",\"parent_id\":";
    AppendJsonNumber(out, folder.parent_id);
    out += ",\"sort_order\":";
    AppendJsonNumber(out, folder.sort_order);
    out += ",\"pinned\":";
    AppendJsonBool(out, folder.pinned);
    out += ",\"name\":";
    AppendJsonString(out, folder.name);
    out += ",\"path\":";
    AppendJsonString(out, SidebarFolderPath(folder.id));
    out.push_back('}');
  }
  out += "]}";
  return out;
}

} // namespace vimbrowser
