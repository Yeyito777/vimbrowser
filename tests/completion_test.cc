#include "completion.h"

#include <cassert>
#include <random>

namespace {

using namespace vimbrowser;
using Entries = std::vector<std::string>;

std::string Fold(std::string text) {
  for (char& c : text) c = std::tolower(static_cast<unsigned char>(c));
  return text;
}

Entries Names(const Entries& entries, std::string_view prefix,
              std::vector<CompletionItem> rows = {}) {
  const size_t before = rows.size();
  AppendHistoryMatches(entries, prefix, "source", rows);
  Entries names;
  for (size_t i = before; i < rows.size(); ++i) {
    assert(rows[i].history && rows[i].description == "source");
    names.push_back(rows[i].name);
  }
  return names;
}

void TestRules() {
  const Entries entries = {"GitHub.com", "tab",      "", "github.com/a",
                           "github.com", "gitlab.com", "x"};
  // Newest spelling of a duplicate, shortest first, then most recent.
  assert((Names(entries, "") ==
          Entries{"x", "tab", "gitlab.com", "github.com", "github.com/a"}));
  assert((Names(entries, "GITHUB") == Entries{"github.com", "github.com/a"}));
  assert((Names(entries, "T", {{"tab", "static"}}).empty()));
  assert(Names(entries, "github.com/ab").empty());

  // Long text is kept whole, even when it differs only at the end.
  const std::string url = "https://example.com/" + std::string(5000, 'q');
  assert((Names({url + "1", url + "2"}, "HTTPS") == Entries{url + "2", url + "1"}));

  Entries history = {"One", "two", "ONE", "three"};
  assert(EraseHistory(history, "one") && history == (Entries{"two", "three"}));
  assert(!EraseHistory(history, "one"));
  RecordHistory(history, "");
  RecordHistory(history, "TWO");
  assert((history == Entries{"three", "TWO"}));
  for (size_t i = 0; i < kMaxOpenHistoryEntries; ++i) {
    RecordHistory(history, "entry " + std::to_string(i));
  }
  assert(history.size() == kMaxOpenHistoryEntries &&
         history.front() == "entry 0");
}

void TestRandomHistories() {
  std::mt19937 random(23);
  const auto text = [&](size_t max) {
    std::string value(random() % (max + 1), 0);
    for (char& c : value) c = "aAbB@`[{\xc3\xe3"[random() % 10];
    return value;
  };
  for (int round = 0; round < 20000; ++round) {
    Entries entries(random() % 24);
    for (auto& entry : entries) {
      entry = (random() % 2 ? "https://" : "") + text(3);
    }
    const std::string prefix = text(2);
    Entries expected;
    for (auto entry = entries.rbegin(); entry != entries.rend(); ++entry) {
      if (!entry->empty() && Fold(*entry).starts_with(Fold(prefix)) &&
          std::none_of(expected.begin(), expected.end(), [&](const auto& other) {
            return Fold(other) == Fold(*entry);
          })) {
        expected.push_back(*entry);
      }
    }
    std::stable_sort(expected.begin(), expected.end(),
                     [](const auto& a, const auto& b) { return a.size() < b.size(); });
    assert(Names(entries, prefix) == expected);
  }
}

}  // namespace

int main() {
  TestRules();
  TestRandomHistories();
}
