// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SYNC_PREFERENCES_SYNCABLE_PREFS_DATABASE_H_
#define COMPONENTS_SYNC_PREFERENCES_SYNCABLE_PREFS_DATABASE_H_

#include <stdint.h>

#include <optional>
#include <string_view>

namespace sync_preferences {

// Rules for reading values saved by a previous account session. Only the
// history-sensitive and optional priority groups require explicit opt-in.
// Priority exemptions have the same read semantics as ordinary preferences.
enum class AccountPrefAccess : uint8_t {
  kStandard,
  kRequiresHistory,
  kRequiresPreferencesForPriority,
};

enum class MergeBehavior : uint8_t {
  // The account value wins. This is the default behavior. Any pref update is
  // applied to both - the local value as well as the account value.
  kNone,
  // For dictionary values, all entries in `account_value` and `local_value` are
  // merged recursively. In case of a conflict, the entry from `account_value`
  // wins. With a DualLayerUserPrefStore, pref updates are split between the
  // account value and the local value and only the relevant updates are applied
  // to each.
  kMergeableDict,
  // For list values, all entries of `account_value` come first, followed by all
  // entries in the `local_value`. Any repeating entry in `local_value` is
  // omitted. Any pref update overwrites both - the local value as well as the
  // account value.
  kMergeableListWithRewriteOnUpdate,
  // Preserve the larger integer when both layers contain a high score.
  kMaximumInteger
};

class SyncablePrefMetadata {
 public:
  constexpr SyncablePrefMetadata(AccountPrefAccess access,
                                 MergeBehavior merge = MergeBehavior::kNone)
      : access_(access), merge_behavior_(merge) {}

  AccountPrefAccess access() const { return access_; }
  MergeBehavior merge_behavior() const { return merge_behavior_; }

 private:
  AccountPrefAccess access_;
  MergeBehavior merge_behavior_;
};

// Read-only rules for interpreting existing account-scoped preferences.
class SyncablePrefsDatabase {
 public:
  SyncablePrefsDatabase() = default;
  virtual ~SyncablePrefsDatabase() = default;
  SyncablePrefsDatabase(const SyncablePrefsDatabase&) = delete;
  SyncablePrefsDatabase& operator=(const SyncablePrefsDatabase&) = delete;

  // Returns the metadata associated to the pref and null if `pref_name` is not
  // syncable.
  virtual std::optional<SyncablePrefMetadata> GetSyncablePrefMetadata(
      std::string_view pref_name) const = 0;

  // Returns true if `pref_name` is part of the allowlist of syncable
  // preferences.
  bool IsPreferenceSyncable(std::string_view pref_name) const;

  // Return true if `pref_name` is a mergeable syncable preference.
  // Note: `pref_name` must be syncable.
  bool IsPreferenceMergeable(std::string_view pref_name) const;
};

}  // namespace sync_preferences

#endif  // COMPONENTS_SYNC_PREFERENCES_SYNCABLE_PREFS_DATABASE_H_
