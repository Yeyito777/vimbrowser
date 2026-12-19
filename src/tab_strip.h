#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vimbrowser {

// One owner of persistent tab ids, order and selection. The selected tab can
// lead the displayed surface while keyboard navigation is coalesced. Structural
// changes must keep both identities stable until the window commits a switch.
// T contains the session record, plus renderer resources in a live window.
template <class T>
class TabStrip {
 public:
  explicit TabStrip(uint64_t next_id = 1) : next_id_(next_id) {}

  bool empty() const { return tabs_.empty(); }
  size_t size() const { return tabs_.size(); }
  T& operator[](size_t index) { return tabs_[index]; }
  const T& operator[](size_t index) const { return tabs_[index]; }
  auto begin() { return tabs_.begin(); }
  auto begin() const { return tabs_.begin(); }
  auto end() { return tabs_.end(); }
  auto end() const { return tabs_.end(); }
  const T& back() const { return tabs_.back(); }
  uint64_t next_id() const { return next_id_; }
  size_t active_index() const { return active_; }
  size_t visible_index() const { return visible_; }
  uint64_t active_id() const { return empty() ? 0 : tabs_[active_].id; }
  uint64_t visible_id() const { return visible_ == kNone ? 0 : tabs_[visible_].id; }

  void reserve(size_t count) {
    tabs_.reserve(count);
    positions_.reserve(count);
  }

  void clear() {
    positions_.clear();
    tabs_.clear();
    active_ = 0;
    visible_ = kNone;
  }

  void Select(size_t index) {
    assert(index < size());
    active_ = index;
  }

  void ShowSelected() {
    assert(!empty());
    visible_ = active_;
  }

  void Hide() { visible_ = kNone; }

  std::optional<size_t> Find(uint64_t id) const {
    const auto it = positions_.find(id);
    if (it == positions_.end()) return std::nullopt;
    return it->second;
  }

  void Insert(size_t index, T tab) {
    assert(index <= size());
    // The session parser repairs stale allocator values and duplicate ids
    // across the *whole* input before allocating ids for any legacy records.
    if (!tab.id) {
      if (next_id_ == 0) std::abort();  // Never reuse an exhausted id.
      tab.id = next_id_++;
    } else if (next_id_ && tab.id >= next_id_) {
      next_id_ = tab.id + 1;
    }
    if (!positions_.emplace(tab.id, index).second) std::abort();
    if (!empty() && index <= active_) ++active_;
    if (visible_ != kNone && index <= visible_) ++visible_;
    tabs_.insert(begin() + index, std::move(tab));
    Reindex(index + 1, size());
  }

  void Swap(size_t a, size_t b) {
    assert(a < size() && b < size());
    if (a == b) return;
    std::swap(tabs_[a], tabs_[b]);
    std::swap(positions_.at(tabs_[a].id), positions_.at(tabs_[b].id));
    auto exchanged = [a, b](size_t index) {
      return index == a ? b : index == b ? a : index;
    };
    active_ = exchanged(active_);
    visible_ = exchanged(visible_);
  }

  void Move(size_t from, size_t to) {
    assert(from < size() && to < size());
    if (from == to) return;
    const uint64_t selected = active_id(), shown = visible_id();
    if (from < to) {
      std::rotate(begin() + from, begin() + from + 1, begin() + to + 1);
    } else {
      std::rotate(begin() + to, begin() + from, begin() + from + 1);
    }
    Reindex(std::min(from, to), std::max(from, to) + 1);
    active_ = positions_.at(selected);
    visible_ = shown ? positions_.at(shown) : kNone;
  }

  // Return ownership so that any renderer teardown callbacks see the final
  // selection and cannot rediscover a tab that is already being closed.
  T Take(size_t index, bool select_next) {
    assert(index < size());
    T removed = std::move(tabs_[index]);
    positions_.erase(removed.id);
    tabs_.erase(begin() + index);
    Reindex(index, size());
    if (visible_ == index) {
      visible_ = kNone;
    } else if (visible_ != kNone && visible_ > index) {
      --visible_;
    }
    if (active_ > index ||
        (active_ == index && index && (!select_next || index == size()))) {
      --active_;
    }
    return removed;
  }

  struct Removed {
    size_t index;
    T tab;
  };

  // A folder deletion compacts in one pass. If selection is deleted, select
  // the nearest preceding survivor, or the first remaining tab.
  template <class Predicate>
  std::vector<Removed> TakeIf(Predicate matches) {
    std::vector<Removed> removed;
    const uint64_t selected = active_id(), shown = visible_id();
    size_t kept = 0, before = 0;
    for (size_t i = 0; i < size(); ++i) {
      if (matches(tabs_[i])) {
        positions_.erase(tabs_[i].id);
        removed.push_back({i, std::move(tabs_[i])});
      } else {
        before += i < active_;
        if (i != kept) {
          tabs_[kept] = std::move(tabs_[i]);
          positions_.at(tabs_[kept].id) = kept;
        }
        ++kept;
      }
    }
    tabs_.erase(begin() + kept, end());
    active_ = Find(selected).value_or(before ? before - 1 : 0);
    visible_ = Find(shown).value_or(kNone);
    return removed;
  }

 private:
  void Reindex(size_t first, size_t end_index) {
    for (size_t i = first; i < end_index; ++i) {
      positions_.at(tabs_[i].id) = i;
    }
  }

  static constexpr size_t kNone = std::numeric_limits<size_t>::max();
  std::vector<T> tabs_;
  std::unordered_map<uint64_t, size_t> positions_;
  uint64_t next_id_;
  size_t active_ = 0;
  size_t visible_ = kNone;
};

}  // namespace vimbrowser
