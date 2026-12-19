#include "config.h"
#include "tab_strip.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

namespace {

using Strip = vimbrowser::TabStrip<vimbrowser::SavedTab>;

void TestRestoredIdentities() {
  Strip tabs(800);
  tabs.Insert(0, {.id = 701, .context = "isolated"});
  tabs.Insert(1, {.id = 66});
  tabs.Select(1);
  tabs.ShowSelected();
  tabs.Select(0);
  tabs.Insert(0, {});
  assert(tabs.active_id() == 701 && tabs.visible_id() == 66);
  assert(tabs[0].id == 800 && tabs.next_id() == 801);
  tabs.Swap(1, 2);
  tabs.Move(0, 1);
  assert(tabs.active_id() == 701 && tabs.visible_id() == 66);
  assert(tabs[tabs.active_index()].context == "isolated");
  auto closed = tabs.Take(tabs.visible_index(), true);
  assert(closed.id == 66 && !tabs.Find(66));
  assert(tabs.active_id() == 701 && !tabs.visible_id());
  tabs.clear();
  tabs.Insert(0, {});
  assert(tabs.active_id() == 801);

  Strip last(std::numeric_limits<uint64_t>::max());
  last.Insert(0, {});
  assert(last[0].id == std::numeric_limits<uint64_t>::max());
  assert(last.next_id() == 0);
  last.Insert(0, {.id = 5});
  assert(last.next_id() == 0);
}

// A small reference model tracks identities alone. Check every cached index
// after each operation, including delayed foreground selection and bulk close.
void TestEdits() {
  Strip tabs;
  std::vector<uint64_t> ids;
  uint64_t active = 0, visible = 0, next = 1;
  std::mt19937 random(19920621);
  for (int step = 0; step < 40000; ++step) {
    const size_t n = ids.size();
    const size_t i = n ? random() % n : 0;
    const size_t j = n ? random() % n : 0;
    switch (!n ? 0 : random() % 10) {
      case 0:
      case 1:
      case 2: {
        const size_t index = random() % (n + 1);
        tabs.Insert(index, {.folder_id = next % 7});
        if (!active) active = next;
        ids.insert(ids.begin() + index, next++);
        break;
      }
      case 3:
        tabs.Select(i);
        active = ids[i];
        break;
      case 4:
        tabs.ShowSelected();
        visible = active;
        break;
      case 5: {
        const auto moved = ids[i];
        ids.erase(ids.begin() + i);
        ids.insert(ids.begin() + j, moved);
        tabs.Move(i, j);
        break;
      }
      case 6:
        tabs.Swap(i, j);
        std::swap(ids[i], ids[j]);
        break;
      case 7: {
        const size_t folder = ids[i] % 7;
        auto removed = tabs.TakeIf([&](const auto& tab) {
          return tab.folder_id == folder;
        });
        std::vector<uint64_t> kept;
        size_t count = 0;
        for (size_t k = 0; k < ids.size(); ++k) {
          if (ids[k] % 7 == folder) {
            assert(removed.at(count).index == k);
            assert(removed.at(count).tab.id == ids[k]);
            ++count;
            if (active == ids[k]) active = kept.empty() ? 0 : kept.back();
            if (visible == ids[k]) visible = 0;
          } else {
            kept.push_back(ids[k]);
          }
        }
        assert(count == removed.size());
        ids = std::move(kept);
        if (!active && !ids.empty()) active = ids.front();
        break;
      }
      default: {
        const bool forward = random() % 2;
        const uint64_t id = ids[i];
        auto closed = tabs.Take(i, forward);
        ids.erase(ids.begin() + i);
        assert(closed.id == id && !tabs.Find(id));
        if (id == visible) visible = 0;
        if (id == active) {
          const size_t candidate = forward || !i ? i : i - 1;
          active = ids.empty() ? 0 : ids[std::min(candidate, ids.size() - 1)];
        }
      }
    }
    assert(tabs.active_id() == active && tabs.visible_id() == visible);
    assert(tabs.next_id() == next && !tabs.Find(0) && !tabs.Find(next));
    assert(tabs.size() == ids.size());
    for (size_t k = 0; k < ids.size(); ++k) {
      assert(tabs.Find(ids[k]) == k && tabs[k].id == ids[k]);
    }
  }
}

}  // namespace

int main() {
  TestRestoredIdentities();
  TestEdits();
}
