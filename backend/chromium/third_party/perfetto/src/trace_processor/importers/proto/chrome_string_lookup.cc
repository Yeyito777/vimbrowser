/*
 * Copyright (C) 2020 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "src/trace_processor/importers/proto/chrome_string_lookup.h"

#include "perfetto/ext/base/utils.h"
#include "protos/third_party/chromium/chrome_enums.pbzero.h"
#include "src/trace_processor/importers/proto/chrome_names.h"
#include "src/trace_processor/storage/trace_storage.h"

namespace chrome_enums = ::perfetto::protos::chrome_enums::pbzero;

namespace perfetto {
namespace trace_processor {

ChromeStringLookup::ChromeStringLookup(
    TraceStorage* storage,
    bool ignore_predefined_names_for_testing) {
  for (int32_t i = chrome_enums::ProcessType_MIN;
       i <= chrome_enums::ProcessType_MAX; ++i) {
    const char* name =
        ChromeProcessName(i, ignore_predefined_names_for_testing);
    chrome_process_name_ids_[i] =
        name ? storage->InternString(name) : kNullStringId;
  }

  for (int32_t i = chrome_enums::ThreadType_MIN;
       i <= chrome_enums::ThreadType_MAX; ++i) {
    const char* name =
        ChromeThreadName(i, ignore_predefined_names_for_testing);
    chrome_thread_name_ids_[i] =
        name ? storage->InternString(name) : kNullStringId;
  }
}

StringId ChromeStringLookup::GetProcessName(int32_t process_type) const {
  auto process_name_it = chrome_process_name_ids_.find(process_type);
  if (process_name_it != chrome_process_name_ids_.end())
    return process_name_it->second;

  PERFETTO_DLOG("GetProcessName error: Unknown Chrome process type %u",
                process_type);
  return kNullStringId;
}

StringId ChromeStringLookup::GetThreadName(int32_t thread_type) const {
  auto thread_name_it = chrome_thread_name_ids_.find(thread_type);
  if (thread_name_it != chrome_thread_name_ids_.end())
    return thread_name_it->second;

  PERFETTO_DLOG("GetThreadName error: Unknown Chrome thread type %u",
                thread_type);
  return kNullStringId;
}

}  // namespace trace_processor
}  // namespace perfetto
