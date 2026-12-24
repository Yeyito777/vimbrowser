/*
 * Copyright (C) 2026 The Android Open Source Project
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

#ifndef INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_TRACE_TO_JSON_H_
#define INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_TRACE_TO_JSON_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "perfetto/base/export.h"

namespace perfetto::trace_processor {

// Turns the proto trace this browser records into the JSON trace event format,
// for chrome://tracing, CDP Tracing and the DevTools performance panel.
//
// It writes what trace_processor's JSON export wrote, without its tables: the
// trace is kept as it came, with one small record per event, and the arguments
// of an event are only decoded while that event is written. It knows the
// packets this browser produces (track events and descriptors, memory
// snapshots, process stats, chrome_events metadata, clock snapshots, trace
// stats) and ignores all others.
class PERFETTO_EXPORT_COMPONENT TraceToJson {
 public:
  // |has_more| is false for the last piece, which can be empty.
  using Output = std::function<void(std::string json, bool has_more)>;

  TraceToJson();
  ~TraceToJson();
  TraceToJson(const TraceToJson&) = delete;
  TraceToJson& operator=(const TraceToJson&) = delete;

  // |packets| is a piece of a serialized Trace: any number of whole packets.
  // A corrupt packet is skipped.
  void Append(std::string packets);

  // Writes everything appended so far; call it once. |label| is empty for a
  // whole JSON file, or "traceEvents" for just the comma-separated events.
  void Write(const std::string& label, const Output& output);

  // The serialized FileDescriptorSet of Chromium's own track event fields.
  static std::pair<const uint8_t*, size_t> ChromeTrackEventDescriptor();

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace perfetto::trace_processor

#endif  // INCLUDE_PERFETTO_EXT_TRACE_PROCESSOR_TRACE_TO_JSON_H_
