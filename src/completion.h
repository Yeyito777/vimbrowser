#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstring>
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

struct FoldedHash {
  // Setting the ASCII case bit gives both cases of a letter one hash. Other
  // bytes it merges are told apart by EqualFolded.
  size_t operator()(std::string_view text) const {
    uint64_t hash = text.size();
    const auto mix = [&hash](uint64_t word) {
      hash = (hash ^ (word | 0x2020202020202020)) * 0x9E3779B97F4A7C15;
      hash ^= hash >> 32;
    };
    uint64_t word = 0;
    for (; text.size() >= sizeof(word); text.remove_prefix(sizeof(word))) {
      std::memcpy(&word, text.data(), sizeof(word));
      mix(word);
    }
    word = 0;
    std::memcpy(&word, text.data(), text.size());
    mix(word);
    return static_cast<size_t>(hash);
  }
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
