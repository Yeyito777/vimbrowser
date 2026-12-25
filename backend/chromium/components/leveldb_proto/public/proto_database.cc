// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/leveldb_proto/public/proto_database.h"

#include "base/check.h"
#include "base/logging.h"
#include "base/system/sys_info.h"
#include "base/task/thread_pool.h"
#include "third_party/leveldatabase/env_chromium.h"
#include "third_party/leveldatabase/leveldb_chrome.h"
#include "third_party/leveldatabase/src/include/leveldb/db.h"
#include "third_party/leveldatabase/src/include/leveldb/env.h"
#include "third_party/leveldatabase/src/include/leveldb/iterator.h"
#include "third_party/leveldatabase/src/include/leveldb/slice.h"
#include "third_party/leveldatabase/src/include/leveldb/status.h"
#include "third_party/leveldatabase/src/include/leveldb/write_batch.h"

namespace leveldb_proto {

LevelDBStore::LevelDBStore(const base::FilePath& dir)
    // USER_VISIBLE because the interrupted downloads are read from here at
    // startup.
    : base::RefCountedDeleteOnSequence<LevelDBStore>(
          base::ThreadPool::CreateSequencedTaskRunner(
              {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
               base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN})),
      dir_(dir) {}

LevelDBStore::~LevelDBStore() = default;

bool LevelDBStore::Open() {
  DCHECK(task_runner()->RunsTasksInCurrentSequence());
  if (open_attempted_) {
    return !!db_;
  }
  open_attempted_ = true;

  leveldb_env::Options options;
  options.create_if_missing = true;
  options.max_open_files = 0;  // Use minimum.
  options.write_buffer_size =
      base::SysInfo::IsLowEndDeviceOrPartialLowEndModeEnabled() ? 128 * 1024
                                                                : 512 * 1024;
  if (dir_.empty()) {
    memory_env_ = leveldb_chrome::NewMemEnv("LevelDB");
    options.env = memory_env_.get();
  }

  const std::string path = dir_.AsUTF8Unsafe();
  leveldb::Status status = leveldb_env::OpenDB(options, path, &db_);
  if (status.IsCorruption()) {
    LOG(WARNING) << "Replacing corrupt " << path << ": " << status.ToString();
    status = leveldb::DestroyDB(path, options);
    if (status.ok()) {
      status = leveldb_env::OpenDB(options, path, &db_);
    }
  }
  if (!status.ok()) {
    LOG(WARNING) << "Unable to open " << path << ": " << status.ToString();
    db_.reset();
  }
  return !!db_;
}

bool LevelDBStore::Write(const KeyValueVector& entries_to_save,
                         const std::vector<std::string>& keys_to_remove) {
  DCHECK(task_runner()->RunsTasksInCurrentSequence());
  if (!db_) {
    return false;
  }
  leveldb::WriteBatch updates;
  for (const auto& [key, value] : entries_to_save) {
    updates.Put(key, value);
  }
  for (const std::string& key : keys_to_remove) {
    updates.Delete(key);
  }
  return db_->Write(leveldb::WriteOptions(), &updates).ok();
}

bool LevelDBStore::RemoveKeysWithPrefix(const std::string& prefix) {
  DCHECK(task_runner()->RunsTasksInCurrentSequence());
  if (!db_) {
    return false;
  }
  leveldb::WriteBatch updates;
  std::unique_ptr<leveldb::Iterator> iterator(
      db_->NewIterator(leveldb::ReadOptions()));
  for (iterator->Seek(prefix);
       iterator->Valid() && iterator->key().starts_with(prefix);
       iterator->Next()) {
    updates.Delete(iterator->key());
  }
  return db_->Write(leveldb::WriteOptions(), &updates).ok();
}

bool LevelDBStore::Get(const std::string& key,
                       std::optional<std::string>& value) {
  DCHECK(task_runner()->RunsTasksInCurrentSequence());
  if (!db_) {
    return false;
  }
  std::string found;
  const leveldb::Status status = db_->Get(leveldb::ReadOptions(), key, &found);
  if (status.ok()) {
    value = std::move(found);
  }
  return status.ok() || status.IsNotFound();
}

bool LevelDBStore::LoadKeysWithPrefix(const std::string& prefix,
                                      KeyValueMap& entries) {
  DCHECK(task_runner()->RunsTasksInCurrentSequence());
  if (!db_) {
    return false;
  }
  std::unique_ptr<leveldb::Iterator> iterator(
      db_->NewIterator(leveldb::ReadOptions()));
  for (iterator->Seek(prefix);
       iterator->Valid() && iterator->key().starts_with(prefix);
       iterator->Next()) {
    entries.emplace(iterator->key().ToString(), iterator->value().ToString());
  }
  return true;
}

}  // namespace leveldb_proto
