// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Set GN_ARGUMENTS=--root-pattern=//:vimbrowser_prefs_check and
// CEF_TARGET=vimbrowser_prefs_check when running scripts/build-chromium-cef.sh.
// Then run the resulting standalone executable, e.g.
// backend/chromium/out/Release_GN_x64/vimbrowser_prefs_check

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/time/time.h"
#include "base/values.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_store.h"

namespace {
using Type = PrefRegistry::RegisteredPrefType;

constexpr auto kNames = std::to_array<std::string_view>(
    {"font.greek", "font.latin", "font.symbol"});

class Observer final : public PrefStore::Observer {
 public:
  void OnPrefValueChanged(std::string_view key) override {
    CHECK(key == "font.greek");
    ++count;
  }
  int count = 0;
};

void CheckTypes(const PrefRegistry& registry) {
  CHECK(!registry.GetRegisteredPrefType("font.unknown"));
  CHECK(!registry.GetRegisteredPrefType("font"));
  CHECK(registry.GetRegisteredPrefType("a.time") == Type::kTime);
  CHECK(registry.GetRegisteredPrefType("z.count") == Type::kInt64);
  CHECK(registry.GetRegisteredPrefType("ordinary") == Type::kOther);
  CHECK(registry.GetRegistrationFlags("ordinary") == PrefRegistry::LOSSY_PREF);
  for (auto name : kNames) {
    CHECK(registry.GetRegisteredPrefType(name) == Type::kOther);
    CHECK(registry.GetRegistrationFlags(name) ==
          PrefRegistry::NO_REGISTRATION_FLAGS);
  }
}

}  // namespace

int main() {
  auto first = base::MakeRefCounted<PrefRegistrySimple>();
  auto second = base::MakeRefCounted<PrefRegistrySimple>();
  CHECK(!first->GetRegisteredPrefType("font.latin"));
  first->RegisterTimePref("a.time", base::Time());
  first->RegisterStringPref("font.latin", "Localized");
  first->RegisterSharedEmptyStringPrefs(kNames);
  first->RegisterBooleanPref("ordinary", false, PrefRegistry::LOSSY_PREF);
  first->RegisterInt64Pref("z.count", 12);
  second->RegisterSharedEmptyStringPrefs(kNames);
  CheckTypes(*first);
  CHECK(!second->GetRegisteredPrefType("ordinary"));

  auto store = first->defaults();
  auto dict = store->GetValues();
  const auto* latin = dict.FindStringByDottedPath("font.latin");
  const auto* symbol = dict.FindStringByDottedPath("font.symbol");
  CHECK(latin && *latin == "Localized");
  CHECK(symbol && symbol->empty());
  const base::Value* value = nullptr;
  CHECK(second->defaults()->GetValue("font.latin", &value));
  CHECK(value->GetString().empty());
  CHECK(!store->GetValue("font.unknown", &value));
  CHECK(value && value->GetString().empty());

  Observer observer;
  store->AddObserver(&observer);
  first->SetDefaultPrefValue("font.greek", base::Value(""));
  CHECK(observer.count == 0);
  first->SetDefaultPrefValue("font.greek", base::Value("Greek"));
  first->SetDefaultPrefValue("font.greek", base::Value("Greek"));
  CHECK(observer.count == 1);
  CHECK(second->defaults()->GetValue("font.greek", &value));
  CHECK(value->GetString().empty());

  // Enumerating after an override must preserve key order and local values.
  std::vector<std::string> names;
  for (const auto& entry : *first) {
    names.push_back(entry.first);
  }
  const std::vector<std::string> expected = {"a.time",     "font.greek",
                                             "font.latin", "font.symbol",
                                             "ordinary",   "z.count"};
  CHECK(names == expected);
  CheckTypes(*first);
  CHECK(store->GetValue("font.greek", &value));
  CHECK(value->GetString() == "Greek");
  first->SetDefaultPrefValue("font.greek", base::Value(""));
  CHECK(observer.count == 2);
  store->RemoveObserver(&observer);
}
