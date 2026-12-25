// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_INDEXED_DB_INDEXED_DB_REPORTING_H_
#define CONTENT_BROWSER_INDEXED_DB_INDEXED_DB_REPORTING_H_

#include <cmath>
#include <string>

#include "base/logging.h"
#include "base/memory/raw_ref.h"
#include "base/metrics/histogram_functions.h"
#include "base/strings/strcat.h"
#include "base/time/time.h"
#include "content/browser/indexed_db/status.h"
#include "net/base/net_errors.h"
#include "third_party/leveldatabase/src/include/leveldb/status.h"

namespace storage {
struct BucketLocator;
}  // namespace storage

namespace content::indexed_db {
// These values are persisted to logs. Entries should not be renumbered and
// numeric values should never be reused.
enum BackingStoreErrorSource {
  // 0 - 2 are no longer used.
  FIND_KEY_IN_INDEX = 3,
  GET_IDBDATABASE_METADATA = 4,
  GET_INDEXES = 5,
  GET_KEY_GENERATOR_CURRENT_NUMBER = 6,
  GET_OBJECT_STORES = 7,
  GET_RECORD = 8,
  KEY_EXISTS_IN_OBJECT_STORE = 9,
  LOAD_CURRENT_ROW = 10,
  SET_UP_METADATA = 11,
  GET_PRIMARY_KEY_VIA_INDEX = 12,
  KEY_EXISTS_IN_INDEX = 13,
  VERSION_EXISTS = 14,
  DELETE_OBJECT_STORE = 15,
  SET_MAX_OBJECT_STORE_ID = 16,
  SET_MAX_INDEX_ID = 17,
  GET_NEW_DATABASE_ID = 18,
  GET_NEW_VERSION_NUMBER = 19,
  CREATE_IDBDATABASE_METADATA = 20,
  DELETE_DATABASE = 21,
  TRANSACTION_COMMIT_METHOD = 22,  // TRANSACTION_COMMIT is a WinNT.h macro
  GET_DATABASE_NAMES = 23,
  DELETE_INDEX = 24,
  CLEAR_OBJECT_STORE = 25,
  READ_BLOB_JOURNAL = 26,
  DECODE_BLOB_JOURNAL = 27,
  GET_BLOB_KEY_GENERATOR_CURRENT_NUMBER = 28,
  GET_BLOB_INFO_FOR_RECORD = 29,
  UPGRADING_SCHEMA_CORRUPTED_BLOBS = 30,
  // REVERT_SCHEMA_TO_V2 = 31,
  CREATE_ITERATOR = 32,
  INTERNAL_ERROR_MAX,
};

// Accumulates the elapsed time between construction and destruction into
// `duration`.
class ScopedTimeAccumulator {
 public:
  explicit ScopedTimeAccumulator(base::TimeDelta& duration)
      : duration_(duration), start_time_(base::TimeTicks::Now()) {}
  ~ScopedTimeAccumulator() {
    *duration_ += base::TimeTicks::Now() - start_time_;
  }

  ScopedTimeAccumulator(const ScopedTimeAccumulator&) = delete;
  ScopedTimeAccumulator& operator=(const ScopedTimeAccumulator&) = delete;
  ScopedTimeAccumulator(ScopedTimeAccumulator&&) = delete;
  ScopedTimeAccumulator& operator=(ScopedTimeAccumulator&&) = delete;

 private:
  const raw_ref<base::TimeDelta> duration_;
  base::TimeTicks start_time_;
};

void ReportInternalError(const char* type, BackingStoreErrorSource location);

void ReportLevelDBError(const std::string& histogram_name,
                        const leveldb::Status& s);

// Logs `duration` to `histogram_name` concatenated with `histogram_suffix`.
inline void LogDuration(const base::TimeDelta& duration,
                        std::string_view histogram_name,
                        std::string_view histogram_suffix) {
}

// Logs `status` to `histogram_name` concatenated with `histogram_suffix`.
inline Status LogStatus(Status status,
                        std::string_view histogram_name,
                        std::string_view histogram_suffix) {
  status.Log(base::StrCat({histogram_name, histogram_suffix}));
  return status;
}

// Logs the `net::Error` `result` to `histogram_name` concatenated with
// `histogram_suffix`.
inline void LogNetError(std::string_view histogram_name,
                        std::string_view histogram_suffix,
                        net::Error result) {
}

// Performs `action` and logs its result (expected to be a `StatusOr<>`) to
// `histogram_name` concatenated with `histogram_suffix`.
#define LOG_RESULT(action, histogram_name, histogram_suffix)                  \
  [&](std::string_view _histogram_name, std::string_view _histogram_suffix) { \
    auto _result = action;                                                    \
    LogStatus(_result.error_or(Status::OK()), _histogram_name,                \
              _histogram_suffix);                                             \
    return _result;                                                           \
  }(histogram_name, histogram_suffix)

// Use to signal conditions caused by data corruption.
// A macro is used instead of an inline function so that the assert and log
// report the line number.
#define REPORT_ERROR(type, location)                      \
  do {                                                    \
    LOG(ERROR) << "IndexedDB " type " Error: " #location; \
    ::content::indexed_db::ReportInternalError(           \
        type, ::content::indexed_db::location);           \
  } while (0)

#define INTERNAL_READ_ERROR(location) REPORT_ERROR("Read", location)
#define INTERNAL_CONSISTENCY_ERROR(location) \
  REPORT_ERROR("Consistency", location)
#define INTERNAL_WRITE_ERROR(location) REPORT_ERROR("Write", location)

}  // namespace content::indexed_db

#endif  // CONTENT_BROWSER_INDEXED_DB_INDEXED_DB_REPORTING_H_
