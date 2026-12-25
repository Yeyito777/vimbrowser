// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/leveldb_proto/public/proto_database_provider.h"

namespace leveldb_proto {

ProtoDatabaseProvider::ProtoDatabaseProvider(
    const base::FilePath& partition_dir,
    bool is_in_memory)
    : store_(base::MakeRefCounted<LevelDBStore>(
          is_in_memory ? base::FilePath()
                       : partition_dir.AppendASCII("shared_proto_db"))) {}

ProtoDatabaseProvider::~ProtoDatabaseProvider() = default;

}  // namespace leveldb_proto
