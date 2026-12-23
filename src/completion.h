#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "config.h"

namespace vimbrowser {

struct CompletionItem {
  std::string name;
  std::string description;
  // Deletable, and only ellipsized when a row is drawn.
  bool history = false;
};

inline bool EqualFolded(std::string_view a, std::string_view b) {
  return a.size() == b.size() &&
         std::equal(a.begin(), a.end(), b.begin(),
                    [](unsigned char x, unsigned char y) {
                      return x == y || std::tolower(x) == std::tolower(y);
                    });
}

// Folds through the same tolower() as EqualFolded, so equal text always hashes
// equal. The table makes long URLs cheap; build one per search.
struct FoldedHash {
  FoldedHash() {
    for (size_t i = 0; i < lower.size(); ++i) {
      lower[i] = static_cast<unsigned char>(std::tolower(static_cast<int>(i)));
    }
  }
  size_t operator()(std::string_view text) const {
    uint64_t hash = text.size();
    for (size_t i = 0; i < text.size();) {
      uint64_t word = 0;
      do {
        word = word << 8 | lower[static_cast<unsigned char>(text[i])];
      } while (++i % 8 != 0 && i < text.size());
      hash = (hash ^ word) * 0x9E3779B97F4A7C15;
      hash ^= hash >> 32;
    }
    return static_cast<size_t>(hash);
  }
  std::array<unsigned char, 256> lower;
};

inline bool EraseHistory(std::vector<std::string>& entries,
                         std::string_view entry) {
  return std::erase_if(entries, [&](const std::string& existing) {
           return EqualFolded(existing, entry);
         }) != 0;
}

// Entries run oldest to newest, one per folded spelling.
inline void RecordHistory(std::vector<std::string>& entries,
                          std::string entry) {
  if (entry.empty()) return;
  EraseHistory(entries, entry);
  entries.push_back(std::move(entry));
  if (entries.size() > kMaxOpenHistoryEntries) {
    entries.erase(entries.begin(),
                  entries.end() - std::ptrdiff_t{kMaxOpenHistoryEntries});
  }
}

// Appends the newest spelling of each entry that starts with prefix and is not
// already in matches, shortest first, then most recent. The rows own their
// text because an IPC open can change the history while they are on screen.
inline void AppendHistoryMatches(const std::vector<std::string>& entries,
                                 std::string_view prefix,
                                 const std::string& description,
                                 std::vector<CompletionItem>& matches) {
  std::unordered_set<std::string_view, FoldedHash, decltype(&EqualFolded)> seen(
      0, FoldedHash{}, &EqualFolded);
  for (const CompletionItem& item : matches) seen.insert(item.name);

  std::vector<std::pair<size_t, size_t>> order;  // Length, then age.
  for (size_t age = 0; age < entries.size(); ++age) {
    const std::string_view entry = entries[entries.size() - 1 - age];
    if (!entry.empty() && EqualFolded(entry.substr(0, prefix.size()), prefix) &&
        seen.insert(entry).second) {
      order.emplace_back(entry.size(), age);
    }
  }
  std::sort(order.begin(), order.end());

  matches.reserve(matches.size() + order.size());
  for (const auto& [length, age] : order) {
    matches.push_back({entries[entries.size() - 1 - age], description, true});
  }
}

}  // namespace vimbrowser
