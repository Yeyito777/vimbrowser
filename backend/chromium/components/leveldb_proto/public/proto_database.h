// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_LEVELDB_PROTO_PUBLIC_PROTO_DATABASE_H_
#define COMPONENTS_LEVELDB_PROTO_PUBLIC_PROTO_DATABASE_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/component_export.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/memory/ref_counted_delete_on_sequence.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"

namespace leveldb {
class DB;
class Env;
}  // namespace leveldb

namespace leveldb_proto {

// The values are part of the keys on disk. Never change or reuse one.
enum class ProtoDbType {
  DOWNLOAD_DB = 21,
  VIDEO_DECODE_STATS_DB = 22,
  WEBRTC_VIDEO_STATS_DB = 43,
};

// The LevelDB of a storage partition. All ProtoDatabases of the partition keep
// their entries in it. Created on any sequence, used and destroyed on
// task_runner().
class COMPONENT_EXPORT(LEVELDB_PROTO) LevelDBStore
    : public base::RefCountedDeleteOnSequence<LevelDBStore> {
 public:
  using KeyValueVector = std::vector<std::pair<std::string, std::string>>;
  using KeyValueMap = std::map<std::string, std::string>;

  // If `dir` is empty the data is only kept in memory.
  explicit LevelDBStore(const base::FilePath& dir);

  LevelDBStore(const LevelDBStore&) = delete;
  LevelDBStore& operator=(const LevelDBStore&) = delete;

  base::SequencedTaskRunner* task_runner() { return owning_task_runner(); }

  // Opens the database unless that was done already, and returns if it is
  // usable. A corrupt database is replaced by an empty one.
  bool Open();

  // The functions below return if they succeeded. They fail when the database
  // is not open.
  bool Write(const KeyValueVector& entries_to_save,
             const std::vector<std::string>& keys_to_remove);
  bool RemoveKeysWithPrefix(const std::string& prefix);
  // `value` is empty if there is no such key.
  bool Get(const std::string& key, std::optional<std::string>& value);
  bool LoadKeysWithPrefix(const std::string& prefix, KeyValueMap& entries);

 private:
  friend class base::RefCountedDeleteOnSequence<LevelDBStore>;
  friend class base::DeleteHelper<LevelDBStore>;

  ~LevelDBStore();

  const base::FilePath dir_;
  bool open_attempted_ = false;
  std::unique_ptr<leveldb::Env> memory_env_;
  std::unique_ptr<leveldb::DB> db_;
};

// Stores protocol buffers of type P by string keys. The callbacks run on the
// sequence of the caller, also after the ProtoDatabase was destroyed.
template <typename P>
class ProtoDatabase {
 public:
  using ResultCallback = base::OnceCallback<void(bool success)>;
  using GetCallback =
      base::OnceCallback<void(bool success, std::unique_ptr<P> entry)>;
  using LoadCallback =
      base::OnceCallback<void(bool success,
                              std::unique_ptr<std::map<std::string, P>>)>;
  using KeyEntryVector = std::vector<std::pair<std::string, P>>;

  ProtoDatabase(scoped_refptr<LevelDBStore> store, ProtoDbType db_type)
      : store_(std::move(store)),
        prefix_(base::NumberToString(static_cast<int>(db_type)) + "_") {}

  ProtoDatabase(const ProtoDatabase&) = delete;
  ProtoDatabase& operator=(const ProtoDatabase&) = delete;

  ~ProtoDatabase() = default;

  // Must be called before the other functions.
  void Init(ResultCallback callback) {
    store_->task_runner()->PostTaskAndReplyWithResult(
        FROM_HERE, base::BindOnce(&LevelDBStore::Open, store_),
        std::move(callback));
  }

  void UpdateEntries(KeyEntryVector entries_to_save,
                     std::vector<std::string> keys_to_remove,
                     ResultCallback callback) {
    store_->task_runner()->PostTaskAndReplyWithResult(
        FROM_HERE,
        base::BindOnce(&ProtoDatabase::UpdateOnStoreSequence, store_, prefix_,
                       std::move(entries_to_save), std::move(keys_to_remove)),
        std::move(callback));
  }

  // Removes all entries.
  void Clear(ResultCallback callback) {
    store_->task_runner()->PostTaskAndReplyWithResult(
        FROM_HERE,
        base::BindOnce(&LevelDBStore::RemoveKeysWithPrefix, store_, prefix_),
        std::move(callback));
  }

  // Runs `callback` with success and a nullptr if there is no such entry.
  void GetEntry(const std::string& key, GetCallback callback) {
    store_->task_runner()->PostTaskAndReplyWithResult(
        FROM_HERE,
        base::BindOnce(&ProtoDatabase::GetOnStoreSequence, store_,
                       prefix_ + key),
        base::BindOnce(&RunWithPair<std::unique_ptr<P>>, std::move(callback)));
  }

  // Loads the entries whose key starts with `key_prefix`.
  void LoadEntriesWithPrefix(const std::string& key_prefix,
                             LoadCallback callback) {
    store_->task_runner()->PostTaskAndReplyWithResult(
        FROM_HERE,
        base::BindOnce(&ProtoDatabase::LoadOnStoreSequence, store_, prefix_,
                       key_prefix),
        base::BindOnce(&RunWithPair<std::unique_ptr<std::map<std::string, P>>>,
                       std::move(callback)));
  }

 private:
  template <typename T>
  static void RunWithPair(base::OnceCallback<void(bool, T)> callback,
                          std::pair<bool, T> result) {
    std::move(callback).Run(result.first, std::move(result.second));
  }

  static bool UpdateOnStoreSequence(scoped_refptr<LevelDBStore> store,
                                    const std::string& prefix,
                                    const KeyEntryVector& entries_to_save,
                                    std::vector<std::string> keys_to_remove) {
    LevelDBStore::KeyValueVector values;
    for (const auto& [key, entry] : entries_to_save) {
      values.emplace_back(prefix + key, entry.SerializeAsString());
    }
    for (std::string& key : keys_to_remove) {
      key.insert(0, prefix);
    }
    return store->Write(values, keys_to_remove);
  }

  static std::pair<bool, std::unique_ptr<P>> GetOnStoreSequence(
      scoped_refptr<LevelDBStore> store,
      const std::string& key) {
    std::optional<std::string> value;
    if (!store->Get(key, value)) {
      return {false, nullptr};
    }
    if (!value) {
      return {true, nullptr};
    }
    auto entry = std::make_unique<P>();
    if (!entry->ParseFromString(*value)) {
      return {false, nullptr};
    }
    return {true, std::move(entry)};
  }

  static std::pair<bool, std::unique_ptr<std::map<std::string, P>>>
  LoadOnStoreSequence(scoped_refptr<LevelDBStore> store,
                      const std::string& prefix,
                      const std::string& key_prefix) {
    LevelDBStore::KeyValueMap values;
    if (!store->LoadKeysWithPrefix(prefix + key_prefix, values)) {
      return {false, nullptr};
    }
    auto entries = std::make_unique<std::map<std::string, P>>();
    for (const auto& [key, value] : values) {
      P& entry = (*entries)[key.substr(prefix.size())];
      if (!entry.ParseFromString(value)) {
        entry = P();
      }
    }
    return {true, std::move(entries)};
  }

  const scoped_refptr<LevelDBStore> store_;
  // Starts the keys of this database in `store_`.
  const std::string prefix_;
};

}  // namespace leveldb_proto

#endif  // COMPONENTS_LEVELDB_PROTO_PUBLIC_PROTO_DATABASE_H_
