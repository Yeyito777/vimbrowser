// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_LEVELDB_PROTO_PUBLIC_PROTO_DATABASE_PROVIDER_H_
#define COMPONENTS_LEVELDB_PROTO_PUBLIC_PROTO_DATABASE_PROVIDER_H_

#include <memory>

#include "base/component_export.h"
#include "base/files/file_path.h"
#include "base/memory/scoped_refptr.h"
#include "components/leveldb_proto/public/proto_database.h"

namespace leveldb_proto {

// Hands out the ProtoDatabases of a storage partition. Get it from the
// StoragePartition, so that there is only one for each directory.
class COMPONENT_EXPORT(LEVELDB_PROTO) ProtoDatabaseProvider {
 public:
  ProtoDatabaseProvider(const base::FilePath& partition_dir, bool is_in_memory);

  ProtoDatabaseProvider(const ProtoDatabaseProvider&) = delete;
  ProtoDatabaseProvider& operator=(const ProtoDatabaseProvider&) = delete;

  ~ProtoDatabaseProvider();

  template <typename P>
  std::unique_ptr<ProtoDatabase<P>> GetDB(ProtoDbType db_type) {
    return std::make_unique<ProtoDatabase<P>>(store_, db_type);
  }

 private:
  const scoped_refptr<LevelDBStore> store_;
};

}  // namespace leveldb_proto

#endif  // COMPONENTS_LEVELDB_PROTO_PUBLIC_PROTO_DATABASE_PROVIDER_H_
