// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/sync/base/user_selectable_type.h"

#include <optional>
#include <ostream>
#include <string_view>
#include <vector>

#include "base/containers/fixed_flat_map.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"

namespace syncer {

namespace {

constexpr char kBookmarksTypeName[] = "bookmarks";
constexpr char kPreferencesTypeName[] = "preferences";
constexpr char kPasswordsTypeName[] = "passwords";
constexpr char kAutofillTypeName[] = "autofill";
constexpr char kThemesTypeName[] = "themes";
// Note: The type name for History is "typedUrls" for historic reasons. This
// name is used in JS (sync settings) and in the SyncTypesListDisabled policy,
// so it's fairly hard to change.
constexpr char kHistoryTypeName[] = "typedUrls";
constexpr char kExtensionsTypeName[] = "extensions";
constexpr char kAppsTypeName[] = "apps";
constexpr char kReadingListTypeName[] = "readingList";
constexpr char kTabsTypeName[] = "tabs";
constexpr char kSavedTabGroupsTypeName[] = "savedTabGroups";
constexpr char kPaymentsTypeName[] = "payments";
constexpr char kProductComparisonTypeName[] = "productComparison";
constexpr char kCookiesTypeName[] = "cookies";

}  // namespace

const char* GetUserSelectableTypeName(UserSelectableType type) {
  switch (type) {
    case UserSelectableType::kBookmarks:
      return kBookmarksTypeName;
    case UserSelectableType::kPreferences:
      return kPreferencesTypeName;
    case UserSelectableType::kPasswords:
      return kPasswordsTypeName;
    case UserSelectableType::kAutofill:
      return kAutofillTypeName;
    case UserSelectableType::kThemes:
      return kThemesTypeName;
    case UserSelectableType::kHistory:
      return kHistoryTypeName;
    case UserSelectableType::kExtensions:
      return kExtensionsTypeName;
    case UserSelectableType::kApps:
      return kAppsTypeName;
    case UserSelectableType::kReadingList:
      return kReadingListTypeName;
    case UserSelectableType::kTabs:
      return kTabsTypeName;
    case UserSelectableType::kSavedTabGroups:
      return kSavedTabGroupsTypeName;
    case UserSelectableType::kPayments:
      return kPaymentsTypeName;
    case UserSelectableType::kProductComparison:
      return kProductComparisonTypeName;
    case UserSelectableType::kCookies:
      return kCookiesTypeName;
  }
  NOTREACHED();
}

std::optional<UserSelectableType> GetUserSelectableTypeFromString(
    const std::string& type) {
  constexpr auto kTypeMap =
      base::MakeFixedFlatMap<std::string_view, UserSelectableType>({
          {kBookmarksTypeName, UserSelectableType::kBookmarks},
          {kPreferencesTypeName, UserSelectableType::kPreferences},
          {kPasswordsTypeName, UserSelectableType::kPasswords},
          {kAutofillTypeName, UserSelectableType::kAutofill},
          {kThemesTypeName, UserSelectableType::kThemes},
          {kHistoryTypeName, UserSelectableType::kHistory},
          {kExtensionsTypeName, UserSelectableType::kExtensions},
          {kAppsTypeName, UserSelectableType::kApps},
          {kReadingListTypeName, UserSelectableType::kReadingList},
          {kTabsTypeName, UserSelectableType::kTabs},
          {kSavedTabGroupsTypeName, UserSelectableType::kSavedTabGroups},
          {kProductComparisonTypeName, UserSelectableType::kProductComparison},
          {kCookiesTypeName, UserSelectableType::kCookies},
      });
  if (auto it = kTypeMap.find(type); it != kTypeMap.end()) {
    return it->second;
  }
  return std::nullopt;
}

std::string UserSelectableTypeSetToString(UserSelectableTypeSet types) {
  std::vector<std::string> type_names;
  type_names.reserve(types.size());
  for (UserSelectableType type : types) {
    type_names.push_back(GetUserSelectableTypeName(type));
  }
  return base::JoinString(type_names, ", ");
}

syncer::UserSelectableTypeSet ValueListToUserSelectableTypeSet(
    const base::ListValue& value_list) {
  syncer::UserSelectableTypeSet user_selected_types;
  for (const base::Value& value : value_list) {
    if (!value.is_string()) {
      continue;
    }
    if (std::optional<syncer::UserSelectableType> type =
            syncer::GetUserSelectableTypeFromString(value.GetString())) {
      user_selected_types.Put(type.value());
    }
  }
  return user_selected_types;
}

std::ostream& operator<<(std::ostream& stream, const UserSelectableType& type) {
  return stream << GetUserSelectableTypeName(type);
}

std::ostream& operator<<(std::ostream& stream,
                         const UserSelectableTypeSet& types) {
  return stream << UserSelectableTypeSetToString(types);
}

}  // namespace syncer
