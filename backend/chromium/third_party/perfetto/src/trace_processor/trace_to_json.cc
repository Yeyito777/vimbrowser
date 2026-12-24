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

// How it works:
//
//  1. Append() walks the packets in the order they were written. It keeps the
//     state of each writer sequence (interned strings, defaults, incremental
//     counters), converts timestamps to the trace clock, reserves the tracks,
//     and leaves one Event record per track event.
//  2. Import() goes through the events in time order and builds the processes,
//     threads, tracks, slices and flows. It looks at names, categories and ids
//     but not at arguments.
//  3. Write() prints the slices, flows and other events. The arguments of an
//     event are decoded here, one event at a time.
//
// The rules (which events nest, which end closes which begin, pid reuse, order
// of the output) are those of trace_processor's importers and export_json.cc.
// tests/trace_json_test.py in the browser's repository compares the two.

#include "perfetto/ext/trace_processor/trace_to_json.h"

#include <algorithm>
#include <cinttypes>
#include <cstdint>
#include <cstring>
#include <deque>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "perfetto/base/logging.h"
#include "perfetto/ext/base/base64.h"
#include "perfetto/ext/base/murmur_hash.h"
#include "perfetto/ext/base/string_utils.h"
#include "perfetto/ext/trace_processor/importers/memory_tracker/graph_processor.h"
#include "perfetto/protozero/proto_decoder.h"
#include "perfetto/trace_processor/trace_blob.h"
#include "perfetto/trace_processor/trace_blob_view.h"
#include "src/trace_processor/importers/proto/chrome_names.h"
#include "src/trace_processor/importers/proto/chrome_track_event_extension.descriptor.h"
#include "src/trace_processor/importers/proto/track_event.descriptor.h"
#include "src/trace_processor/util/clock_synchronizer.h"
#include "src/trace_processor/util/debug_annotation_parser.h"
#include "src/trace_processor/util/descriptors.h"
#include "src/trace_processor/util/interned_message_view.h"
#include "src/trace_processor/util/json_parser.h"
#include "src/trace_processor/util/json_serializer.h"
#include "src/trace_processor/util/json_value.h"
#include "src/trace_processor/util/proto_to_args_parser.h"

#include "protos/perfetto/common/builtin_clock.pbzero.h"
#include "protos/perfetto/common/trace_stats.pbzero.h"
#include "protos/perfetto/trace/chrome/chrome_trace_event.pbzero.h"
#include "protos/perfetto/trace/clock_snapshot.pbzero.h"
#include "protos/perfetto/trace/extension_descriptor.pbzero.h"
#include "protos/perfetto/trace/interned_data/interned_data.pbzero.h"
#include "protos/perfetto/trace/memory_graph.pbzero.h"
#include "protos/perfetto/trace/profiling/profile_common.pbzero.h"
#include "protos/perfetto/trace/ps/process_stats.pbzero.h"
#include "protos/perfetto/trace/trace.pbzero.h"
#include "protos/perfetto/trace/trace_packet.pbzero.h"
#include "protos/perfetto/trace/trace_packet_defaults.pbzero.h"
#include "protos/perfetto/trace/track_event/chrome_active_processes.pbzero.h"
#include "protos/perfetto/trace/track_event/chrome_histogram_sample.pbzero.h"
#include "protos/perfetto/trace/track_event/chrome_process_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/chrome_thread_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/counter_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/debug_annotation.pbzero.h"
#include "protos/perfetto/trace/track_event/log_message.pbzero.h"
#include "protos/perfetto/trace/track_event/process_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/source_location.pbzero.h"
#include "protos/perfetto/trace/track_event/task_execution.pbzero.h"
#include "protos/perfetto/trace/track_event/thread_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/track_descriptor.pbzero.h"
#include "protos/perfetto/trace/track_event/track_event.pbzero.h"
#include "protos/third_party/chromium/chrome_enums.pbzero.h"

namespace perfetto::trace_processor {
namespace {

using json::Dom;
using json::JsonSerializer;
using json::Type;
using protos::pbzero::InternedData;
using protos::pbzero::TracePacket;
using protos::pbzero::TrackDescriptor;
using protos::pbzero::TrackEvent;
using protozero::ConstBytes;
using protozero::ConstChars;
using protozero::ProtoDecoder;
using LegacyEvent = TrackEvent::LegacyEvent;
using Key = util::ProtoToArgsParser::Key;

constexpr uint32_t kNone = std::numeric_limits<uint32_t>::max();
constexpr size_t kChunkSize = 100 * 1024;
constexpr int64_t kPending = -1;
constexpr size_t kMaxDepth = 512;

// Fields of TrackEvent that become arguments as they are. Extension fields
// always do.
constexpr uint32_t kReflectFields[] = {24, 25, 26, 27, 28, 29, 32, 33, 34,
                                       35, 38, 39, 40, 41, 43, 49, 50};

int64_t SyntheticTid(int64_t tid, int64_t pid) {
  return (pid << 32) | tid;
}

bool IsSyntheticTid(int64_t tid) {
  return tid & static_cast<int64_t>(0xffffffff00000000);
}

std::string_view View(ConstChars s) {
  return {s.data, s.size};
}

// Strings go up to the first NUL.
std::string_view CStr(std::string_view s) {
  return s.substr(0, s.find('\0'));
}

std::string WithForwardSlashes(ConstChars path) {
  std::string s(CStr(View(path)));
  std::replace(s.begin(), s.end(), '\\', '/');
  return s;
}

// Ids for strings, so that names compare fast. 0 is "no string", which is not
// the empty string.
class Strings {
 public:
  using Id = uint32_t;

  // The characters of |s| must outlive this object.
  Id Add(std::string_view s) {
    if (!s.data())
      return 0;
    auto [it, inserted] = ids_.emplace(s, static_cast<Id>(strings_.size()));
    if (inserted)
      strings_.push_back(s);
    return it->second;
  }
  Id AddOwned(std::string s) {
    if (auto it = ids_.find(s); it != ids_.end())
      return it->second;
    owned_.push_back(std::move(s));
    return Add(owned_.back());
  }
  std::string_view Raw(Id id) const { return strings_[id]; }
  std::string_view Get(Id id) const { return CStr(strings_[id]); }

 private:
  std::unordered_map<std::string_view, Id> ids_;
  std::vector<std::string_view> strings_{std::string_view()};
  std::deque<std::string> owned_;
};

struct Interned {
  ConstBytes message;
  // The string in field 2 (event names and categories), once it was needed.
  Strings::Id name = kNone;
  std::unique_ptr<InternedMessageView> view;
};

struct InternedId {
  uint32_t field;
  uint64_t iid;
  bool operator==(const InternedId& o) const {
    return field == o.field && iid == o.iid;
  }
};

struct InternedIdHash {
  size_t operator()(const InternedId& id) const {
    return static_cast<size_t>(base::MurmurHashCombine(id.field, id.iid));
  }
};

using InternedTable = std::unordered_map<InternedId, Interned, InternedIdHash>;

// What the packets of a sequence refer to until its incremental state is
// cleared or it gets new defaults.
struct Generation {
  uint32_t index = 0;
  std::shared_ptr<InternedTable> interned = std::make_shared<InternedTable>();
  uint32_t timestamp_clock_id = 0;
  std::optional<protos::pbzero::TrackEventDefaults::Decoder> event_defaults;

  // From the thread descriptor of the sequence.
  bool has_thread = false;
  bool synthetic_tid = false;
  int32_t raw_pid = 0;
  int32_t raw_tid = 0;

  std::unordered_map<uint64_t, double> counters;

  uint32_t pid() const { return static_cast<uint32_t>(raw_pid); }
  int64_t tid() const {
    return synthetic_tid ? SyntheticTid(raw_tid, raw_pid) : raw_tid;
  }

  Interned* Find(uint32_t field, uint64_t iid) const {
    auto it = interned->find({field, iid});
    return it == interned->end() ? nullptr : &it->second;
  }

  template <typename T>
  std::optional<typename T::Decoder> Decode(uint32_t field,
                                            uint64_t iid) const {
    const Interned* entry = Find(field, iid);
    if (!entry)
      return std::nullopt;
    return std::make_optional<typename T::Decoder>(entry->message);
  }
};

struct Sequence {
  Generation* generation = nullptr;
  bool valid = false;
  uint32_t packets_dropped = 0;
  uint32_t needs_state = 0;
  uint32_t skipped = 0;
};

// A track event, in the trace.
struct Event {
  int64_t ts;
  const uint8_t* data;
  uint32_t size;
  uint32_t generation;
  int64_t thread_ts;
  bool has_thread_ts;

  ConstBytes bytes() const { return {data, size}; }
};

// Any other packet that matters for the output.
struct Packet {
  int64_t ts;
  ConstBytes bytes;
};

struct Process {
  explicit Process(int64_t process_id) : pid(process_id) {}

  int64_t pid;
  Strings::Id name = 0;
  uint8_t name_priority = 0;
  std::optional<int64_t> start_ts;
  bool has_private_footprint = false;
  bool has_peak_rss = false;
  std::optional<bool> peak_rss_resettable;
};

struct Thread {
  int64_t tid;
  uint32_t upid = kNone;
  Strings::Id name = 0;
  uint8_t name_priority = 0;
};

// Higher ones win.
enum ProcessNamePriority : uint8_t {
  kProcessType = 1,
  kProcessDescriptor = 2,
  kRendererType = 3,
};
enum ThreadNamePriority : uint8_t {
  kThreadType = 3,
  kThreadDescriptor = 4,
  kIdleThread,
};

struct Track {
  uint32_t utid = kNone;
  uint32_t upid = kNone;
  // Under the main track of a thread or process, or under no such track.
  bool is_child = false;
  // For legacy async events, which are identified by an id of their own.
  bool is_legacy_async = false;
  bool id_is_process_local = false;
  uint32_t id_upid = 0;
  Strings::Id id_scope = 0;

  std::vector<uint32_t> open_slices;
};

// Tracks that show as one: an async slice goes to the first that is free.
struct TrackSet {
  struct Entry {
    int64_t cookie;
    uint32_t nesting = 0;
    uint32_t track = kNone;
  };
  std::vector<Entry> tracks;
};

struct Reservation {
  uint64_t parent_uuid = 0;
  std::optional<int64_t> pid;
  std::optional<int64_t> tid;
  Strings::Id name = 0;
  bool separate_track = false;
  bool synthetic_tid = false;

  bool is_counter = false;
  Strings::Id counter_category = 0;
  Strings::Id counter_y_axis = 0;
  int32_t counter_type = 0;
  int64_t unit_multiplier = 0;
  bool is_incremental = false;

  enum Merge : uint32_t { kByName, kNever, kByKey };
  Merge merge = kByName;
  Strings::Id merge_key = 0;

  bool SameTrack(const Reservation& o) const {
    return std::tie(parent_uuid, pid, tid, is_counter, counter_category,
                    counter_y_axis, counter_type, unit_multiplier,
                    is_incremental, merge, merge_key) ==
           std::tie(o.parent_uuid, o.pid, o.tid, o.is_counter,
                    o.counter_category, o.counter_y_axis, o.counter_type,
                    o.unit_multiplier, o.is_incremental, o.merge, o.merge_key);
  }
};

// What a track descriptor stands for.
struct DescriptorTrack {
  Reservation reservation;

  enum Scope : uint8_t { kUnresolved, kThread, kProcess, kGlobal };
  Scope scope = kUnresolved;
  bool is_root = false;
  uint32_t id = 0;  // utid or upid

  // One of the two once an event used it.
  uint32_t track = kNone;
  TrackSet* set = nullptr;
  Track set_track;
};

struct Slice {
  int64_t ts;
  int64_t dur;
  int64_t thread_ts = 0;
  int64_t thread_dur = 0;
  uint32_t track;
  Strings::Id category;
  Strings::Id name;
  uint32_t begin_event = kNone;
  uint32_t end_event = kNone;
  uint32_t passthrough_utid = kNone;
  bool has_thread_ts = false;
  bool has_thread_dur = false;
  // Set if the old phase has to show ('S', 'T', 'p', 'R').
  char phase = 0;
};

struct Flow {
  uint32_t out;
  uint32_t in;
  // Of a flow made with 's', 't' and 'f' events.
  uint32_t legacy_id;
};

struct LegacyFlow {
  Strings::Id category;
  Strings::Id name;
};

// An event that is printed with its old phase and fields as they were.
struct RawEvent {
  uint32_t event;
  uint32_t utid;
  Strings::Id category;
  Strings::Id name;
  int64_t thread_ts;
  bool has_thread_ts;
};

struct MemorySnapshot {
  int64_t ts = -1;
  std::vector<ConstBytes> parts;
  // The upids of the processes in it, by pid, and at the end that of pid 0.
  std::vector<uint32_t> processes;
};

struct ProcessCounter {
  int64_t ts;
  uint32_t upid;
  bool is_peak_rss;
  uint64_t value;
};

int64_t SourceId(const LegacyEvent::Decoder& legacy) {
  if (legacy.has_unscoped_id())
    return static_cast<int64_t>(legacy.unscoped_id());
  if (legacy.has_global_id())
    return static_cast<int64_t>(legacy.global_id());
  return static_cast<int64_t>(legacy.local_id());
}

bool IsLegacyAsync(int32_t phase) {
  switch (phase) {
    case 'b':
    case 'e':
    case 'n':
    case 'S':
    case 'T':
    case 'p':
    case 'F':
      return true;
  }
  return false;
}

// Builds the "args" of an event. A key is a path like "task.list[2].name".
class Args : public util::ProtoToArgsParser::Delegate {
 public:
  void Reset() {
    root_ = Dom(Type::kObject);
    array_sizes_.clear();
    has_null_ = false;
  }

  void set_generation(const Generation* generation) {
    generation_ = generation;
  }

  // Later values replace earlier ones. A value that doesn't fit what is there
  // already (a member of a number) is dropped.
  void Set(std::string_view path, Dom value) {
    if (Dom* target = Walk(&root_, path))
      *target = std::move(value);
  }
  void SetString(std::string_view path, std::string_view value) {
    Set(path, Dom(CStr(value)));
  }

  // The finished arguments.
  Dom& Finish() {
    if (has_null_)
      FillNulls(root_);
    Tidy(root_);
    return root_;
  }

  // ProtoToArgsParser::Delegate:
  void AddInteger(const Key& key, int64_t value) override {
    Set(key.key, Dom(value));
  }
  void AddUnsignedInteger(const Key& key, uint64_t value) override {
    Set(key.key, Dom(value));
  }
  void AddString(const Key& key, const ConstChars& value) override {
    SetString(key.key, View(value));
  }
  void AddString(const Key& key, const std::string& value) override {
    SetString(key.key, value);
  }
  void AddDouble(const Key& key, double value) override {
    Set(key.key, Dom(value));
  }
  void AddPointer(const Key& key, uint64_t value) override {
    Set(key.key, Dom(base::Uint64ToHexString(value)));
  }
  void AddBoolean(const Key& key, bool value) override {
    Set(key.key, Dom(value));
  }
  void AddBytes(const Key& key, const ConstBytes& value) override {
    Set(key.key, Dom(base::Base64Encode(value.data, value.size)));
  }
  void AddNull(const Key& key) override {
    has_null_ = true;
    Set(key.key, Dom());
  }
  bool AddJson(const Key& key, const ConstChars& value) override;

  size_t GetArrayEntryIndex(const std::string& key) override {
    return array_sizes_[key];
  }
  size_t IncrementArrayEntryIndex(const std::string& key) override {
    return ++array_sizes_[key];
  }
  PacketSequenceStateGeneration* seq_state() override { return nullptr; }

 protected:
  InternedMessageView* GetInternedMessageView(uint32_t field,
                                              uint64_t iid) override {
    Interned* entry = generation_->Find(field, iid);
    if (!entry)
      return nullptr;
    if (!entry->view) {
      entry->view = std::make_unique<InternedMessageView>(TraceBlobView(
          TraceBlob::CopyFrom(entry->message.data, entry->message.size)));
    }
    return entry->view.get();
  }

 private:
  Dom* Member(Dom* target, std::string_view name) {
    if (target->IsNull())
      *target = Dom(Type::kObject);
    auto* object = target->GetMutableObject();
    return object ? &(*object)[std::string(name)] : nullptr;
  }
  Dom* Element(Dom* target, size_t index) {
    if (target->IsNull())
      *target = Dom(Type::kArray);
    auto* array = target->GetMutableArray();
    if (!array)
      return nullptr;
    if (index > array->size())
      has_null_ = true;
    if (index >= array->size())
      array->resize(index + 1);
    return &(*array)[index];
  }

  Dom* Walk(Dom* target, std::string_view path) {
    while (target && !path.empty()) {
      size_t dot = path.find('.');
      std::string_view part = path.substr(0, dot);
      path = dot == std::string_view::npos ? "" : path.substr(dot + 1);
      if (part.empty())
        continue;
      size_t bracket = part.find('[');
      target = Member(target, part.substr(0, bracket));
      while (target && bracket != std::string_view::npos) {
        size_t end = part.find(']', bracket);
        std::optional<uint32_t> index = base::StringViewToUInt32(
            base::StringView(part.substr(bracket + 1, end - bracket - 1)));
        if (!index) {
          has_null_ = true;
          return nullptr;
        }
        target = Element(target, *index);
        bracket = part.find('[', bracket + 1);
      }
    }
    return target;
  }

  static void FillNulls(Dom& value) {
    if (value.IsNull()) {
      value = Dom("0x0");
    } else if (auto* array = value.GetMutableArray()) {
      for (Dom& element : *array)
        FillNulls(element);
    } else if (auto* object = value.GetMutableObject()) {
      for (auto& member : *object)
        FillNulls(member.second);
    }
  }

  static void Tidy(Dom& args);

  Dom root_;
  std::unordered_map<std::string, size_t> array_sizes_;
  bool has_null_ = false;
  const Generation* generation_ = nullptr;
  json::Iterator json_;
};

// Adds the numbers, strings and booleans of a JSON value. Nulls, empty objects
// and empty arrays leave nothing.
bool Args::AddJson(const Key& key, const ConstChars& text) {
  auto leaf = [](const json::JsonValue& value) {
    if (auto* v = std::get_if<double>(&value))
      return Dom(*v);
    if (auto* v = std::get_if<int64_t>(&value))
      return Dom(*v);
    if (auto* v = std::get_if<bool>(&value))
      return Dom(*v);
    return Dom(CStr(std::get<std::string_view>(value)));
  };

  const char* end = text.data + text.size;
  json_.Reset(text.data, end);
  if (!json_.ParseStart()) {
    json::JsonValue value;
    std::string unescaped;
    base::Status status;
    const char* start = text.data;
    if (start != end &&
        json::ParseValue(start, end, value, unescaped, status) ==
            json::ReturnCode::kOk &&
        !std::holds_alternative<json::Null>(value)) {
      Set(key.key, leaf(value));
    }
    return false;
  }

  // An object or array that is open. It gets its place in the arguments with
  // the first value inside.
  struct Frame {
    std::string name;        // Path below the parent, unless it is an element.
    size_t index = 0;        // Element of the parent.
    size_t* size = nullptr;  // For an array.
    Dom* place = nullptr;
    size_t path_size = 0;
    bool failed = false;
  };
  std::vector<Frame> stack;
  std::string path = key.key;
  auto array_size = [&] {
    return json_.parse_stack().back() == json::Iterator::ParseType::kArray
               ? &array_sizes_[path]
               : nullptr;
  };
  stack.push_back({key.key, 0, array_size(), nullptr, path.size(), false});

  auto child = [&](Frame& frame, std::string_view name, size_t index) -> Dom* {
    if (frame.size)
      return Element(frame.place, index);
    // Without dots and brackets in it, the name is the whole path.
    if (!name.empty() && name.find_first_of(".[") == std::string_view::npos)
      return Member(frame.place, name);
    return Walk(frame.place, name);
  };
  auto open = [&](size_t depth) -> Dom* {
    size_t i = depth;
    while (i > 0 && !stack[i].place && !stack[i].failed)
      --i;
    for (; i <= depth; ++i) {
      Frame& frame = stack[i];
      if (!frame.place && !frame.failed) {
        frame.place = i == 0 ? Walk(&root_, frame.name)
                      : stack[i - 1].failed
                          ? nullptr
                          : child(stack[i - 1], frame.name, frame.index);
        frame.failed = !frame.place;
      }
    }
    return stack[depth].place;
  };

  while (true) {
    json::ReturnCode code = json_.ParseAndRecurse();
    if (code == json::ReturnCode::kEndOfScope) {
      stack.pop_back();
      if (stack.empty())
        return true;
      continue;
    }
    if (code != json::ReturnCode::kOk)
      return false;

    const json::JsonValue& value = json_.value();
    if (std::holds_alternative<json::Null>(value))
      continue;
    Frame& frame = stack.back();
    size_t index = frame.size ? (*frame.size)++ : 0;
    if (std::holds_alternative<json::Object>(value) ||
        std::holds_alternative<json::Array>(value)) {
      path.resize(frame.path_size);
      if (frame.size) {
        path += "[" + std::to_string(index) + "]";
      } else {
        path += ".";
        path += json_.key();
      }
      stack.push_back({frame.size ? std::string() : std::string(json_.key()),
                       index, array_size(), nullptr, path.size(), false});
      continue;
    }
    if (open(stack.size() - 1)) {
      if (Dom* target = child(stack.back(), json_.key(), index))
        *target = leaf(value);
    }
  }
}

// Gives the arguments the names that they had before they came as protos.
void Args::Tidy(Dom& args) {
  if (args.HasMember("debug")) {
    Dom debug = std::move(args["debug"]);
    args.RemoveMember("debug");
    if (auto* members = debug.GetMutableObject()) {
      for (auto& [name, value] : *members)
        args[name] = std::move(value);
    }
  }
  if (args.HasMember("task")) {
    Dom& task = args["task"];
    if (task.HasMember("posted_from")) {
      Dom posted_from = std::move(task["posted_from"]);
      task.RemoveMember("posted_from");
      if (posted_from.HasMember("function_name")) {
        args["src_func"] = std::move(posted_from["function_name"]);
        args["src_file"] = std::move(posted_from["file_name"]);
        args["src_line"] = std::move(posted_from["line_number"]);
      } else if (posted_from.HasMember("file_name")) {
        args["src"] = std::move(posted_from["file_name"]);
      }
    }
    if (args["task"].empty())
      args.RemoveMember("task");
  }
  if (args.HasMember("source") && args["source"].HasMember("function_name")) {
    Dom source = std::move(args["source"]);
    args.RemoveMember("source");
    args["function_name"] = std::move(source["function_name"]);
    args["file_name"] = std::move(source["file_name"]);
    args["line_number"] = std::move(source["line_number"]);
  }
}

}  // namespace

class TraceToJson::Impl {
 public:
  Impl();
  void Append(std::string packets);
  void Write(const std::string& label, const Output& output);

 private:
  class ClockListener : public ClockSynchronizerListener {
   public:
    explicit ClockListener(Impl* impl) : impl_(impl) {}
    base::Status OnClockSyncCacheMiss() override { return base::OkStatus(); }
    base::Status OnInvalidClockSnapshot() override {
      impl_->Count("invalid_clock_snapshots");
      return base::OkStatus();
    }
    void RecordConversionError(ClockSyncErrorType,
                               ClockId,
                               ClockId,
                               int64_t,
                               std::optional<size_t>) override {
      impl_->Count("clock_sync_failure");
    }

   private:
    Impl* const impl_;
  };

  void Count(const char* stat) { ++stats_[stat]; }

  // Reading the packets.
  bool ReadPacket(ConstBytes bytes);
  void ReadTimedPacket(ConstBytes bytes);
  void ReadInternedData(Sequence& sequence, ConstBytes bytes);
  void ReadClockSnapshot(ConstBytes bytes, uint32_t sequence_id);
  void ReadTraceStats(ConstBytes bytes);
  bool ReadTrackDescriptor(Sequence& sequence, ConstBytes bytes);
  void ReadTrackEvent(Sequence& sequence, ConstBytes bytes, int64_t ts);
  void Reserve(uint64_t uuid, const Reservation& reservation);
  void NewGeneration(Sequence& sequence, bool keep_interned);
  void AddGeneration(Sequence& sequence, std::unique_ptr<Generation>);
  std::optional<double> CounterValue(Generation& generation,
                                     uint64_t uuid,
                                     double value);
  template <typename T>
  bool ReadExtraCounters(
      Generation& generation,
      protozero::RepeatedFieldIterator<T> value,
      protozero::RepeatedFieldIterator<uint64_t> uuid,
      protozero::RepeatedFieldIterator<uint64_t> default_uuid,
      size_t& index,
      Event& event);
  std::optional<int64_t> ToTraceTime(ClockId clock, int64_t ts) {
    if (!conversions_++) {
      // Without a snapshot so far, the time of the trace is the boot time.
      auto boottime = ClockId::Machine(protos::pbzero::BUILTIN_CLOCK_BOOTTIME);
      if (boottime != trace_time_.clock_id && !clocks_.HasClock(boottime))
        (void)clocks_.AddSnapshot({{boottime, 0}, {trace_time_.clock_id, 0}});
    }
    return clocks_.Convert(clock, ts, trace_time_.clock_id, std::nullopt);
  }

  // Going through the events in time order.
  void Import();
  void ImportPacket(const Packet& packet);
  void ImportTrackDescriptor(ConstBytes bytes);
  void ImportProcessStats(int64_t ts, ConstBytes bytes);
  void ImportMemorySnapshot(int64_t ts, ConstBytes bytes);
  void FinishMemorySnapshot();
  void ImportMetadata(ConstBytes bytes);

  struct EventContext;
  // How an event uses its track. kPlain ones can't be on a TrackSet.
  enum class Use { kBegin, kEnd, kInstant, kPlain };
  bool ImportEvent(uint32_t index);
  bool FindThreadAndProcess(EventContext& e);
  bool ImportThreadSlice(const EventContext& e, char phase);
  bool ImportAsync(const EventContext& e, char phase);
  bool ImportLegacyFlow(const EventContext& e, char phase);
  bool ImportName(const EventContext& e);
  bool AddRawEvent(const EventContext& e);
  Slice NewSlice(const EventContext& e, int64_t dur);
  bool AddSlice(const EventContext& e,
                Slice slice,
                Use use,
                bool has_flows = true);
  bool FinishSlice(const EventContext& e, uint32_t& id);
  void ImportFlows(const EventContext& e, uint32_t slice);
  void ImportActiveProcesses(const EventContext& e);
  Strings::Id Category(const Generation& generation,
                       const TrackEvent::Decoder& event);
  Strings::Id InternedName(Interned& entry);

  // Processes and threads.
  uint32_t NewThread(int64_t tid);
  std::optional<uint32_t> FindThread(int64_t tid, int64_t pid);
  uint32_t GetProcess(int64_t pid);
  uint32_t GetThread(int64_t tid, int64_t pid);
  uint32_t RestartProcess(int64_t pid);
  void NameProcess(uint32_t upid, Strings::Id name, uint8_t priority);
  void NameThread(uint32_t utid, Strings::Id name, uint8_t priority);
  Strings::Id AddName(const char* name) {
    return name ? strings_.Add(name) : 0;
  }

  // Tracks.
  // Scope, utid or upid, uuid of the parent, and how and by what they merge.
  using SetKey = std::tuple<uint32_t, uint32_t, uint64_t, uint32_t, uint32_t>;
  // Scopes besides those of DescriptorTrack.
  enum : uint32_t { kLocalAsync = 10, kGlobalAsync };
  uint32_t NewTrack(const Track& track) {
    tracks_.push_back(track);
    return static_cast<uint32_t>(tracks_.size() - 1);
  }
  uint32_t ThreadTrack(uint32_t utid);
  uint32_t GlobalInstantTrack();
  std::optional<uint32_t> TrackFor(const EventContext& e, Use use);
  std::optional<uint32_t> LegacyAsyncTrack(const EventContext& e);
  uint32_t TrackInSet(TrackSet& set,
                      const Track& track,
                      Use use,
                      int64_t cookie);
  DescriptorTrack* Resolve(uint64_t uuid);
  bool HasValidParents(uint64_t uuid);
  DescriptorTrack* UseDescriptorTrack(uint64_t uuid, Strings::Id event_name);
  std::optional<uint32_t> DescriptorTrackId(uint64_t uuid,
                                            Strings::Id event_name,
                                            Use use);

  // Slices and flows.
  bool CloseSlices(int64_t ts, int64_t dur, std::vector<uint32_t>& stack);
  uint32_t BeginSlice(const Slice& slice);
  uint32_t EndSlice(int64_t ts,
                    uint32_t track,
                    Strings::Id category,
                    Strings::Id name);
  void BeginFlow(uint32_t slice, uint64_t id);
  void StepFlow(uint32_t slice, uint64_t id);
  void EndFlow(uint32_t slice, uint64_t id, bool close);
  void AddFlow(uint64_t id, uint32_t from, uint32_t to);

  // Writing.
  void NumberProcessesAndThreads();
  struct JsonEvent;
  void DecodeArgs(uint32_t index, bool has_thread);
  bool DecodeLogMessage(const Generation& generation, ConstBytes bytes);
  const Dom& SliceArgs(const Slice& slice);
  void WriteNames();
  void WriteSlices();
  void WriteAsyncSlice(const Slice& slice, bool is_end);
  void WriteAsyncSlices();
  void WriteFlows();
  void WriteRawEvents();
  void WriteMemorySnapshots();
  void WriteMetadata();
  void WriteEvent(const JsonEvent& event, const Dom& args);
  void PrintEvent();
  void Print(std::string_view text);
  std::pair<int, int> PidAndPassthroughTid(uint32_t upid,
                                           const Slice& slice) const;
  std::pair<int, int> PidAndTid(uint32_t utid) const {
    return {static_cast<int>(out_tids_[utid].first),
            static_cast<int>(out_tids_[utid].second)};
  }
  int PidOf(uint32_t upid) const { return static_cast<int>(out_pids_[upid]); }

  std::deque<std::string> chunks_;
  Strings strings_;
  std::map<std::string, int64_t> stats_;
  Dom service_stats_;

  std::vector<std::unique_ptr<Generation>> generations_;
  std::unordered_map<uint32_t, Sequence> sequences_;
  std::vector<Event> events_;
  std::vector<Packet> packets_;
  std::vector<ConstBytes> deferred_;
  bool at_end_ = false;
  int64_t latest_ts_ = 0;

  TraceTimeState trace_time_{ClockId::TraceFile(0)};
  ClockSynchronizer clocks_{&trace_time_,
                            std::make_unique<ClockListener>(this)};
  uint32_t default_clock_ = 0;
  uint32_t conversions_ = 0;

  std::vector<Process> processes_;
  std::vector<Thread> threads_;
  std::unordered_map<int64_t, uint32_t> pids_;
  std::unordered_map<int64_t, std::vector<uint32_t>> tids_;

  std::deque<Track> tracks_;
  std::unordered_map<uint32_t, uint32_t> thread_tracks_;
  std::unordered_map<uint64_t, DescriptorTrack> descriptor_tracks_;
  std::unordered_set<uint32_t> described_threads_;
  std::unordered_set<uint32_t> described_processes_;
  std::map<SetKey, TrackSet> track_sets_;
  std::map<std::pair<uint32_t, int64_t>, Strings::Id> async_names_;
  uint32_t global_instant_track_ = kNone;
  std::unordered_map<uint32_t, uint32_t> process_instant_tracks_;

  std::vector<Slice> slices_;
  // Indices of those that print as separate begins and ends.
  std::vector<uint32_t> async_begins_;
  std::vector<uint32_t> async_instants_;
  std::vector<uint32_t> async_ends_;
  std::vector<Flow> flows_;
  std::unordered_map<uint64_t, uint32_t> open_flows_;
  std::vector<LegacyFlow> legacy_flows_;
  std::map<std::tuple<uint64_t, uint32_t, uint32_t>, uint32_t> legacy_flow_ids_;
  std::vector<RawEvent> raw_events_;
  std::vector<MemorySnapshot> snapshots_;
  std::vector<ProcessCounter> process_counters_;
  Dom metadata_{Type::kObject};

  DescriptorPool descriptors_;
  util::ProtoToArgsParser args_parser_{descriptors_};
  std::vector<uint32_t> reflect_fields_;
  Args args_;
  std::map<std::string, uint32_t> mappings_;

  // As printed: a second process with the same pid gets a made-up one.
  std::vector<int64_t> out_pids_;
  std::vector<std::pair<int64_t, int64_t>> out_tids_;

  const Output* output_ = nullptr;
  std::string buffer_;
  JsonSerializer json_;
  bool first_event_ = true;
};

TraceToJson::Impl::Impl() {
  // Process and thread 0, the idle thread.
  processes_.emplace_back(0);
  threads_.push_back({0, 0});
  pids_[0] = 0;
  tids_[0] = {0};
  NameThread(0, AddName("swapper"), kIdleThread);

  descriptors_.AddFromFileDescriptorSet(kTrackEventDescriptor.data(),
                                        kTrackEventDescriptor.size());
  descriptors_.AddFromFileDescriptorSet(
      kChromeTrackEventExtensionDescriptor.data(),
      kChromeTrackEventExtensionDescriptor.size());

  reflect_fields_.assign(std::begin(kReflectFields), std::end(kReflectFields));
  args_parser_.AddParsingOverrideForType(
      ".perfetto.protos.DebugAnnotation",
      [this](util::ProtoToArgsParser::ScopedNestedKeyContext& key,
             const ConstBytes& data,
             util::ProtoToArgsParser::Delegate& delegate) {
        key.RemoveFieldSuffix();
        return util::DebugAnnotationParser(args_parser_).Parse(data, delegate);
      });

  for (const char* prefix :
       {"begin_impl_frame_args.current_args", "begin_impl_frame_args.last_args",
        "begin_frame_observer_state.last_begin_frame_args",
        "chrome_memory_pressure_notification"}) {
    std::string name(prefix);
    bool is_creation = name == "chrome_memory_pressure_notification";
    args_parser_.AddParsingOverrideForField(
        name +
            (is_creation ? ".creation_location_iid" : ".source_location_iid"),
        [name](const protozero::Field& field,
               util::ProtoToArgsParser::Delegate& delegate)
            -> std::optional<base::Status> {
          auto* location = delegate.GetInternedMessage(
              InternedData::kSourceLocations, field.as_uint64());
          if (!location)
            return std::nullopt;
          delegate.AddString(Key(name + ".file_name"),
                             WithForwardSlashes(location->file_name()));
          delegate.AddString(Key(name + ".function_name"),
                             location->function_name());
          if (location->has_line_number()) {
            delegate.AddInteger(Key(name + ".line_number"),
                                location->line_number());
          }
          return base::OkStatus();
        });
  }

  // The method of a mojo message is an address in a library. The library gets
  // a number, the same one for the same library.
  args_parser_.AddParsingOverrideForField(
      "chrome_mojo_event_info.mojo_interface_method_iid",
      [this](const protozero::Field& field,
             util::ProtoToArgsParser::Delegate& delegate)
          -> std::optional<base::Status> {
        auto* location = delegate.GetInternedMessage(
            InternedData::kUnsymbolizedSourceLocations, field.as_uint64());
        if (!location)
          return std::nullopt;
        auto* mapping = delegate.GetInternedMessage(InternedData::kMappings,
                                                    location->mapping_id());
        if (!mapping)
          return std::nullopt;
        std::string library;
        if (mapping->build_id()) {
          auto* build_id = delegate.GetInternedMessage(InternedData::kBuildIds,
                                                       mapping->build_id());
          if (!build_id)
            return std::nullopt;
          library = build_id->str().ToStdString();
        }
        for (uint64_t number :
             {mapping->start(), mapping->end(), mapping->exact_offset(),
              mapping->start_offset(), mapping->load_bias()}) {
          library += "/" + std::to_string(number);
        }
        for (auto it = mapping->path_string_ids(); it; ++it) {
          auto* path =
              delegate.GetInternedMessage(InternedData::kMappingPaths, *it);
          if (!path)
            break;
          library += "/" + path->str().ToStdString();
        }
        uint32_t id =
            mappings_.emplace(library, static_cast<uint32_t>(mappings_.size()))
                .first->second;
        const std::string prefix =
            "chrome_mojo_event_info.mojo_interface_method.native_symbol";
        delegate.AddUnsignedInteger(Key(prefix + ".mapping_id"), id);
        delegate.AddUnsignedInteger(Key(prefix + ".rel_pc"),
                                    location->rel_pc());
        return base::OkStatus();
      });
}

// -----------------------------------------------------------------------------
// Reading the packets

void TraceToJson::Impl::Append(std::string packets) {
  chunks_.push_back(std::move(packets));
  const std::string& chunk = chunks_.back();
  ProtoDecoder decoder(chunk.data(), chunk.size());
  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    if (field.id() != protos::pbzero::Trace::kPacketFieldNumber)
      continue;
    if (!ReadPacket(field.as_bytes()))
      Count("tokenizer_skipped_packets");
  }
}

void TraceToJson::Impl::NewGeneration(Sequence& sequence, bool keep_interned) {
  const Generation& old = *sequence.generation;
  auto generation = std::make_unique<Generation>();
  if (keep_interned)
    generation->interned = old.interned;
  generation->has_thread = old.has_thread;
  generation->synthetic_tid = old.synthetic_tid;
  generation->raw_pid = old.raw_pid;
  generation->raw_tid = old.raw_tid;
  AddGeneration(sequence, std::move(generation));
}

void TraceToJson::Impl::AddGeneration(Sequence& sequence,
                                      std::unique_ptr<Generation> generation) {
  generation->index = static_cast<uint32_t>(generations_.size());
  sequence.generation = generation.get();
  generations_.push_back(std::move(generation));
}

bool TraceToJson::Impl::ReadPacket(ConstBytes bytes) {
  TracePacket::Decoder packet(bytes);
  if (packet.bytes_left())
    return false;

  uint32_t sequence_id = packet.trusted_packet_sequence_id();
  auto [it, is_new] = sequences_.try_emplace(sequence_id);
  Sequence& sequence = it->second;
  if (is_new) {
    AddGeneration(sequence, std::make_unique<Generation>());
  } else if (sequence_id && packet.previous_packet_dropped()) {
    ++sequence.packets_dropped;
  }

  if (sequence_id) {
    if (packet.incremental_state_cleared() ||
        packet.sequence_flags() & TracePacket::SEQ_INCREMENTAL_STATE_CLEARED) {
      NewGeneration(sequence, /*keep_interned=*/false);
      sequence.valid = true;
    } else if (packet.previous_packet_dropped()) {
      sequence.valid = false;
    }
    if (packet.has_trace_packet_defaults()) {
      NewGeneration(sequence, /*keep_interned=*/true);
      protos::pbzero::TracePacketDefaults::Decoder defaults(
          packet.trace_packet_defaults());
      sequence.generation->timestamp_clock_id = defaults.timestamp_clock_id();
      if (defaults.has_track_event_defaults())
        sequence.generation->event_defaults.emplace(
            defaults.track_event_defaults());
    }
    if (packet.has_interned_data())
      ReadInternedData(sequence, packet.interned_data());
  }

  if (packet.has_clock_snapshot()) {
    ReadClockSnapshot(packet.clock_snapshot(), sequence_id);
    return true;
  }
  if (packet.has_trace_stats())
    ReadTraceStats(packet.trace_stats());
  if (packet.has_service_event())
    return true;
  if (packet.has_extension_descriptor()) {
    protos::pbzero::ExtensionDescriptor::Decoder extension(
        packet.extension_descriptor());
    if (extension.has_extension_set()) {
      ConstBytes set = extension.extension_set();
      descriptors_.AddFromFileDescriptorSet(set.data, set.size,
                                            /*skip_prefixes=*/{},
                                            /*merge_existing_messages=*/true);
    }
    return true;
  }

  if (packet.sequence_flags() & TracePacket::SEQ_NEEDS_INCREMENTAL_STATE) {
    if (!sequence_id)
      return false;
    ++sequence.needs_state;
    if (!sequence.valid) {
      ++sequence.skipped;
      Count("packet_skipped_seq_needs_incremental_state_invalid");
      return true;
    }
  }
  ReadTimedPacket(bytes);
  return true;
}

void TraceToJson::Impl::ReadInternedData(Sequence& sequence, ConstBytes bytes) {
  if (!sequence.valid) {
    Count("interned_data_skipped_incremental_state_invalid");
    return;
  }
  InternedTable& table = *sequence.generation->interned;
  ProtoDecoder decoder(bytes);
  for (auto field = decoder.ReadField(); field.valid();
       field = decoder.ReadField()) {
    ConstBytes message = field.as_bytes();
    // Every interned message has its id in field 1.
    auto iid = ProtoDecoder(message).FindField(1);
    if (iid.valid())
      table.try_emplace({field.id(), iid.as_uint64()},
                        Interned{message, kNone, nullptr});
  }
}

void TraceToJson::Impl::ReadClockSnapshot(ConstBytes bytes,
                                          uint32_t sequence_id) {
  protos::pbzero::ClockSnapshot::Decoder snapshot(bytes);
  std::vector<ClockTimestamp> clocks;
  bool has_boottime = false;
  bool has_trace_file = false;
  for (auto it = snapshot.clocks(); it; ++it) {
    protos::pbzero::ClockSnapshot::Clock::Decoder clock(*it);
    uint32_t id = clock.clock_id();
    bool is_local = ClockId::IsSequenceClock(id);
    if (is_local && !sequence_id)
      return;
    has_boottime |= id == protos::pbzero::BUILTIN_CLOCK_BOOTTIME;
    has_trace_file |= id == protos::pbzero::BUILTIN_CLOCK_TRACE_FILE;
    clocks.emplace_back(
        is_local ? ClockId::Sequence(0, sequence_id, id) : ClockId::Machine(id),
        static_cast<int64_t>(clock.timestamp()),
        clock.unit_multiplier_ns()
            ? static_cast<int64_t>(clock.unit_multiplier_ns())
            : 1,
        clock.is_incremental());
  }

  uint32_t primary = static_cast<uint32_t>(snapshot.primary_trace_clock());
  if (!primary && has_boottime && !has_trace_file)
    primary = protos::pbzero::BUILTIN_CLOCK_BOOTTIME;
  if (primary) {
    default_clock_ = primary;
    // Too late once a timestamp was converted.
    if (!conversions_)
      trace_time_.clock_id = ClockId::Machine(primary);
  }
  if (!clocks_.AddSnapshot(clocks).ok())
    return;
  // An incremental clock counts from the last time it was converted.
  for (const ClockTimestamp& clock : clocks) {
    ToTraceTime(clock.clock.id,
                clock.clock.is_incremental ? 0 : clock.timestamp);
  }
}

void TraceToJson::Impl::ReadTraceStats(ConstBytes bytes) {
  using Stats = protos::pbzero::TraceStats;
  Stats::Decoder stats(bytes);
  Dom& out = service_stats_;
  auto set = [](Dom& target, const char* name, uint64_t value) {
    target[name] = static_cast<int64_t>(value);
  };
  set(out, "traced_producers_connected", stats.producers_connected());
  set(out, "traced_producers_seen", stats.producers_seen());
  set(out, "traced_data_sources_registered", stats.data_sources_registered());
  set(out, "traced_data_sources_seen", stats.data_sources_seen());
  set(out, "traced_tracing_sessions", stats.tracing_sessions());
  set(out, "traced_total_buffers", stats.total_buffers());
  set(out, "traced_chunks_discarded", stats.chunks_discarded());
  set(out, "traced_patches_discarded", stats.patches_discarded());
  set(out, "traced_flushes_requested", stats.flushes_requested());
  set(out, "traced_flushes_succeeded", stats.flushes_succeeded());
  set(out, "traced_flushes_failed", stats.flushes_failed());
  if (stats.final_flush_outcome() == Stats::FINAL_FLUSH_SUCCEEDED)
    Count("traced_final_flush_succeeded");
  if (stats.final_flush_outcome() == Stats::FINAL_FLUSH_FAILED)
    Count("traced_final_flush_failed");

  Dom& buffers = out["traced_buf"];
  int index = 0;
  for (auto it = stats.buffer_stats(); it; ++it, ++index) {
    Stats::BufferStats::Decoder buffer(*it);
    Dom& b = buffers[index];
    set(b, "abi_violations", buffer.abi_violations());
    set(b, "buffer_size", buffer.buffer_size());
    set(b, "bytes_overwritten", buffer.bytes_overwritten());
    set(b, "bytes_read", buffer.bytes_read());
    set(b, "bytes_written", buffer.bytes_written());
    set(b, "chunks_committed_out_of_order",
        buffer.chunks_committed_out_of_order());
    set(b, "chunks_discarded", buffer.chunks_discarded());
    set(b, "chunks_overwritten", buffer.chunks_overwritten());
    set(b, "chunks_read", buffer.chunks_read());
    set(b, "chunks_rewritten", buffer.chunks_rewritten());
    set(b, "chunks_written", buffer.chunks_written());
    set(b, "padding_bytes_cleared", buffer.padding_bytes_cleared());
    set(b, "padding_bytes_written", buffer.padding_bytes_written());
    set(b, "patches_failed", buffer.patches_failed());
    set(b, "patches_succeeded", buffer.patches_succeeded());
    set(b, "readaheads_failed", buffer.readaheads_failed());
    set(b, "readaheads_succeeded", buffer.readaheads_succeeded());
    set(b, "trace_writer_packet_loss", buffer.trace_writer_packet_loss());
    set(b, "write_wrap_count", buffer.write_wrap_count());
  }

  struct Loss {
    uint32_t packets = 0;
    uint32_t sequences = 0;
  };
  std::map<int, Loss> losses;
  for (auto it = stats.writer_stats(); it; ++it) {
    Stats::WriterStats::Decoder writer(*it);
    auto sequence =
        sequences_.find(static_cast<uint32_t>(writer.sequence_id()));
    if (sequence == sequences_.end())
      continue;
    const Sequence& s = sequence->second;
    Loss& loss = losses[static_cast<int>(writer.buffer())];
    loss.packets += s.packets_dropped;
    loss.sequences += s.skipped > 0 && s.skipped == s.needs_state;
  }
  for (const auto& [buffer, loss] : losses) {
    set(buffers[buffer], "sequence_packet_loss", loss.packets);
    set(buffers[buffer], "incremental_sequences_dropped", loss.sequences);
  }
}

void TraceToJson::Impl::ReadTimedPacket(ConstBytes bytes) {
  TracePacket::Decoder packet(bytes);
  uint32_t sequence_id = packet.trusted_packet_sequence_id();
  Sequence& sequence = sequences_[sequence_id];

  // Without a time it goes after everything before it.
  int64_t ts = latest_ts_;
  if (packet.has_timestamp()) {
    ts = static_cast<int64_t>(packet.timestamp());
    uint32_t clock = packet.timestamp_clock_id();
    if (!clock)
      clock = sequence.generation->timestamp_clock_id;
    if (!clock)
      clock = default_clock_;

    if ((packet.has_chrome_events() || packet.has_chrome_metadata()) &&
        (!clock || clock == protos::pbzero::BUILTIN_CLOCK_MONOTONIC)) {
      ts = ToTraceTime(
               ClockId::Machine(protos::pbzero::BUILTIN_CLOCK_MONOTONIC), ts)
               .value_or(ts);
    } else if (clock) {
      bool is_local = ClockId::IsSequenceClock(clock);
      if (is_local && !sequence_id) {
        Count("tokenizer_skipped_packets");
        return;
      }
      auto trace_ts =
          ToTraceTime(is_local ? ClockId::Sequence(0, sequence_id, clock)
                               : ClockId::Machine(clock),
                      ts);
      if (!trace_ts) {
        // The clock snapshot may still come.
        if (!at_end_)
          deferred_.push_back(bytes);
        return;
      }
      ts = *trace_ts;
    }
  }
  latest_ts_ = std::max(ts, latest_ts_);

  if (packet.has_track_event()) {
    if (packet.has_timestamp() && sequence_id)
      ReadTrackEvent(sequence, packet.track_event(), ts);
    return;
  }
  if (packet.has_track_descriptor() &&
      !ReadTrackDescriptor(sequence, packet.track_descriptor())) {
    return;
  }
  if (ts >= 0 &&
      (packet.has_track_descriptor() || packet.has_process_stats() ||
       packet.has_memory_tracker_snapshot() || packet.has_chrome_events())) {
    packets_.push_back({ts, bytes});
  }
}

// Returns whether the descriptor also has a use later, in time order.
bool TraceToJson::Impl::ReadTrackDescriptor(Sequence& sequence,
                                            ConstBytes bytes) {
  TrackDescriptor::Decoder track(bytes);
  if (!track.has_uuid())
    return false;

  Reservation reservation;
  reservation.parent_uuid = track.parent_uuid();
  switch (track.sibling_merge_behavior()) {
    case TrackDescriptor::SIBLING_MERGE_BEHAVIOR_NONE:
      reservation.merge = Reservation::kNever;
      break;
    case TrackDescriptor::SIBLING_MERGE_BEHAVIOR_BY_SIBLING_MERGE_KEY:
      reservation.merge = Reservation::kByKey;
      if (track.has_sibling_merge_key()) {
        reservation.merge_key = strings_.Add(View(track.sibling_merge_key()));
      } else if (track.has_sibling_merge_key_int()) {
        reservation.merge_key =
            strings_.AddOwned("sibling_merge_key_int:" +
                              std::to_string(track.sibling_merge_key_int()));
      }
      break;
    default:
      break;
  }
  if (track.has_name())
    reservation.name = strings_.Add(View(track.name()));
  else if (track.has_static_name())
    reservation.name = strings_.Add(View(track.static_name()));

  if (track.has_thread()) {
    protos::pbzero::ThreadDescriptor::Decoder thread(track.thread());
    if (!thread.has_pid() || !thread.has_tid())
      return false;
    reservation.pid = thread.pid();
    reservation.tid = thread.tid();
    reservation.separate_track = track.disallow_merging_with_system_tracks();
    if (track.has_chrome_thread()) {
      reservation.synthetic_tid =
          protos::pbzero::ChromeThreadDescriptor::Decoder(track.chrome_thread())
              .is_sandboxed_tid();
    }
    if (sequence.valid) {
      Generation& generation = *sequence.generation;
      generation.has_thread = true;
      generation.raw_pid = thread.pid();
      generation.raw_tid = static_cast<int32_t>(thread.tid());
      generation.synthetic_tid = reservation.synthetic_tid;
    }
  } else if (track.has_process()) {
    protos::pbzero::ProcessDescriptor::Decoder process(track.process());
    if (!process.has_pid())
      return false;
    reservation.pid = static_cast<uint32_t>(process.pid());
  } else if (track.has_counter()) {
    protos::pbzero::CounterDescriptor::Decoder counter(track.counter());
    std::string categories;
    for (auto it = counter.categories(); it; ++it) {
      if (!categories.empty())
        categories += ",";
      categories += View(*it);
    }
    if (!categories.empty())
      reservation.counter_category = strings_.AddOwned(std::move(categories));
    reservation.is_counter = true;
    reservation.counter_type = counter.type();
    if (!reservation.name &&
        counter.type() ==
            protos::pbzero::CounterDescriptor::COUNTER_THREAD_TIME_NS) {
      reservation.name = strings_.Add("thread_time");
    }
    reservation.is_incremental = counter.is_incremental();
    reservation.unit_multiplier = counter.unit_multiplier();
    if (counter.has_y_axis_share_key()) {
      reservation.counter_y_axis =
          strings_.Add(View(counter.y_axis_share_key()));
    }
  }
  Reserve(track.uuid(), reservation);
  return true;
}

void TraceToJson::Impl::Reserve(uint64_t uuid, const Reservation& reservation) {
  if (!uuid && reservation.parent_uuid)
    return;
  auto [it, inserted] = descriptor_tracks_.try_emplace(uuid);
  Reservation& known = it->second.reservation;
  if (inserted) {
    known = reservation;
    return;
  }
  // The first descriptor counts. A repeated one can add a name, or change it
  // if the name isn't what the track is known by.
  if (!known.SameTrack(reservation)) {
    Count("track_descriptor_conflicting_reservation");
  } else if (reservation.name &&
             (!known.name || reservation.merge == Reservation::kNever)) {
    known.name = reservation.name;
  }
}

std::optional<double> TraceToJson::Impl::CounterValue(Generation& generation,
                                                      uint64_t uuid,
                                                      double value) {
  auto it = descriptor_tracks_.find(uuid);
  if (it == descriptor_tracks_.end() || !it->second.reservation.is_counter)
    return std::nullopt;
  const Reservation& counter = it->second.reservation;
  if (counter.unit_multiplier > 0)
    value *= static_cast<double>(counter.unit_multiplier);
  return counter.is_incremental ? generation.counters[uuid] += value : value;
}

template <typename T>
bool TraceToJson::Impl::ReadExtraCounters(
    Generation& generation,
    protozero::RepeatedFieldIterator<T> value,
    protozero::RepeatedFieldIterator<uint64_t> uuid,
    protozero::RepeatedFieldIterator<uint64_t> default_uuid,
    size_t& index,
    Event& event) {
  constexpr size_t kMaxExtraCounters = 8;
  if (!value)
    return true;
  if (!uuid)
    uuid = default_uuid;
  for (; value; ++value, ++uuid, ++index) {
    if (!uuid || !*uuid || index >= kMaxExtraCounters)
      return false;
    auto absolute =
        CounterValue(generation, *uuid, static_cast<double>(*value));
    if (!absolute)
      return false;
    if (strings_.Get(descriptor_tracks_[*uuid].reservation.name) ==
        "thread_time") {
      event.thread_ts = static_cast<int64_t>(*absolute);
      event.has_thread_ts = true;
    }
  }
  return true;
}

void TraceToJson::Impl::ReadTrackEvent(Sequence& sequence,
                                       ConstBytes bytes,
                                       int64_t ts) {
  TrackEvent::Decoder track_event(bytes);
  Generation& generation = *sequence.generation;
  const auto& defaults = generation.event_defaults;
  Event event = {};
  event.ts = ts;
  event.data = bytes.data;
  event.size = static_cast<uint32_t>(bytes.size);

  bool ok = true;
  if (track_event.type() == TrackEvent::TYPE_COUNTER) {
    uint64_t uuid = track_event.has_track_uuid() ? track_event.track_uuid()
                    : defaults                   ? defaults->track_uuid()
                                                 : 0;
    double value = track_event.has_counter_value()
                       ? static_cast<double>(track_event.counter_value())
                       : track_event.double_counter_value();
    ok = CounterValue(generation, uuid, value).has_value();
  }
  size_t index = 0;
  protozero::RepeatedFieldIterator<uint64_t> none;
  ok =
      ok &&
      ReadExtraCounters(generation, track_event.extra_counter_values(),
                        track_event.extra_counter_track_uuids(),
                        defaults ? defaults->extra_counter_track_uuids() : none,
                        index, event) &&
      ReadExtraCounters(
          generation, track_event.extra_double_counter_values(),
          track_event.extra_double_counter_track_uuids(),
          defaults ? defaults->extra_double_counter_track_uuids() : none, index,
          event);
  if (!ok) {
    Count("track_event_tokenizer_errors");
    return;
  }
  if (event.ts < 0)
    return;
  event.generation = generation.index;
  events_.push_back(event);
}

// -----------------------------------------------------------------------------
// Processes and threads

uint32_t TraceToJson::Impl::NewThread(int64_t tid) {
  auto utid = static_cast<uint32_t>(threads_.size());
  threads_.push_back({tid});
  tids_[tid].push_back(utid);
  return utid;
}

std::optional<uint32_t> TraceToJson::Impl::FindThread(int64_t tid,
                                                      int64_t pid) {
  auto it = tids_.find(tid);
  if (it == tids_.end())
    return std::nullopt;
  for (auto utid = it->second.rbegin(); utid != it->second.rend(); ++utid) {
    uint32_t upid = threads_[*utid].upid;
    if (upid == kNone)
      return *utid;
    if (processes_[upid].pid != pid)
      continue;
    // Threads of a process whose pid was used again are gone.
    auto current = pids_.find(pid);
    if (current == pids_.end() || current->second == upid)
      return *utid;
  }
  return std::nullopt;
}

uint32_t TraceToJson::Impl::GetProcess(int64_t pid) {
  auto [it, inserted] =
      pids_.emplace(pid, static_cast<uint32_t>(processes_.size()));
  uint32_t upid = it->second;
  if (inserted) {
    processes_.emplace_back(pid);
    GetThread(pid, pid);
  }
  return upid;
}

uint32_t TraceToJson::Impl::GetThread(int64_t tid, int64_t pid) {
  uint32_t upid = GetProcess(pid);
  std::optional<uint32_t> found = FindThread(tid, pid);
  uint32_t utid = found ? *found : NewThread(tid);
  if (threads_[utid].upid == kNone)
    threads_[utid].upid = upid;
  return utid;
}

uint32_t TraceToJson::Impl::RestartProcess(int64_t pid) {
  pids_.erase(pid);
  tids_.erase(pid);
  NewThread(pid);
  return GetProcess(pid);
}

void TraceToJson::Impl::NameProcess(uint32_t upid,
                                    Strings::Id name,
                                    uint8_t priority) {
  Process& process = processes_[upid];
  if (name && priority >= process.name_priority) {
    process.name = name;
    process.name_priority = priority;
  }
}

void TraceToJson::Impl::NameThread(uint32_t utid,
                                   Strings::Id name,
                                   uint8_t priority) {
  Thread& thread = threads_[utid];
  if (name && priority >= thread.name_priority) {
    thread.name = name;
    thread.name_priority = priority;
  }
}

// -----------------------------------------------------------------------------
// Tracks

uint32_t TraceToJson::Impl::ThreadTrack(uint32_t utid) {
  auto [it, inserted] = thread_tracks_.emplace(utid, 0);
  if (inserted) {
    Track track;
    track.utid = utid;
    it->second = NewTrack(track);
  }
  return it->second;
}

uint32_t TraceToJson::Impl::TrackInSet(TrackSet& set,
                                       const Track& track,
                                       Use use,
                                       int64_t cookie) {
  auto& tracks = set.tracks;
  auto it = std::find_if(tracks.begin(), tracks.end(),
                         [&](const auto& t) { return t.cookie == cookie; });
  if (it == tracks.end()) {
    it = std::find_if(tracks.begin(), tracks.end(),
                      [](const auto& t) { return t.nesting == 0; });
    if (it == tracks.end())
      it = tracks.insert(it, TrackSet::Entry{cookie});
    it->cookie = cookie;
  }
  if (use == Use::kBegin)
    ++it->nesting;
  else if (use == Use::kEnd && it->nesting > 0)
    --it->nesting;
  if (it->track == kNone)
    it->track = NewTrack(track);
  return it->track;
}

bool TraceToJson::Impl::HasValidParents(uint64_t uuid) {
  constexpr size_t kMaxAncestors = 100;
  std::vector<uint64_t> seen;
  for (uint64_t current = uuid; current;) {
    auto it = descriptor_tracks_.find(current);
    if (it == descriptor_tracks_.end()) {
      Count("track_hierarchy_missing_uuid");
      return false;
    }
    if (std::find(seen.begin(), seen.end(), current) != seen.end()) {
      Count("track_event_track_hierarchy_loop");
      return false;
    }
    seen.push_back(current);
    if (seen.size() == kMaxAncestors) {
      Count("track_event_track_hierarchy_too_deep");
      return false;
    }
    current = it->second.reservation.parent_uuid;
  }
  return true;
}

// Finds the thread or process that a track belongs to. Null if its parents are
// missing.
DescriptorTrack* TraceToJson::Impl::Resolve(uint64_t uuid) {
  auto [it, inserted] = descriptor_tracks_.try_emplace(uuid);
  // The map keeps its elements where they are.
  DescriptorTrack& track = it->second;
  if (track.scope != DescriptorTrack::kUnresolved)
    return &track;
  Reservation& reservation = track.reservation;
  if (inserted && !uuid)
    reservation.name = strings_.Add("Default Track");
  if (!HasValidParents(uuid))
    return nullptr;

  if (reservation.synthetic_tid && reservation.tid)
    reservation.tid = SyntheticTid(*reservation.tid, *reservation.pid);
  const DescriptorTrack* parent =
      reservation.parent_uuid ? Resolve(reservation.parent_uuid) : nullptr;

  if (reservation.tid) {
    uint32_t utid = GetThread(*reservation.tid, *reservation.pid);
    if (!described_threads_.insert(utid).second) {
      // Another descriptor had this thread: the tid was used again.
      NewThread(*reservation.tid);
      utid = GetThread(*reservation.tid, *reservation.pid);
    }
    track.scope = DescriptorTrack::kThread;
    track.is_root = true;
    track.id = utid;
  } else if (reservation.pid) {
    uint32_t upid = GetProcess(*reservation.pid);
    if (!described_processes_.insert(upid).second)
      upid = RestartProcess(*reservation.pid);
    track.scope = DescriptorTrack::kProcess;
    track.is_root = true;
    track.id = upid;
  } else if (parent) {
    track.scope = parent->scope;
    track.id = parent->id;
  } else {
    track.scope = DescriptorTrack::kGlobal;
  }
  return &track;
}

// Gives a descriptor's track its place in the output: a Track, or a TrackSet
// that it shares with its siblings of the same name.
DescriptorTrack* TraceToJson::Impl::UseDescriptorTrack(uint64_t uuid,
                                                       Strings::Id event_name) {
  DescriptorTrack* track = Resolve(uuid);
  if (!track || track->track != kNone || track->set)
    return track;
  const Reservation& reservation = track->reservation;
  if (reservation.parent_uuid) {
    DescriptorTrack* parent = UseDescriptorTrack(reservation.parent_uuid, 0);
    if (parent->set && parent->set->tracks.empty())
      TrackInSet(*parent->set, parent->set_track, Use::kInstant, 0);
  }

  Track place;
  if (track->scope == DescriptorTrack::kThread)
    place.utid = track->id;
  else if (track->scope == DescriptorTrack::kProcess)
    place.upid = track->id;
  place.is_child =
      track->scope == DescriptorTrack::kGlobal ? uuid != 0 : !track->is_root;

  if (track->is_root && track->scope == DescriptorTrack::kThread &&
      !reservation.is_counter && !reservation.separate_track) {
    track->track = ThreadTrack(track->id);
  } else if (track->is_root || reservation.is_counter ||
             reservation.merge == Reservation::kNever) {
    track->track = NewTrack(place);
  } else {
    Strings::Id key = reservation.merge == Reservation::kByKey
                          ? reservation.merge_key
                      : reservation.name ? reservation.name
                                         : event_name;
    track->set = &track_sets_[{track->scope, track->id, reservation.parent_uuid,
                               reservation.merge, key}];
    track->set_track = place;
  }
  return track;
}

std::optional<uint32_t> TraceToJson::Impl::DescriptorTrackId(
    uint64_t uuid,
    Strings::Id event_name,
    Use use) {
  DescriptorTrack* track = UseDescriptorTrack(uuid, event_name);
  if (!track)
    return std::nullopt;
  if (track->track != kNone)
    return track->track;
  if (use == Use::kPlain)
    return std::nullopt;
  return TrackInSet(*track->set, track->set_track, use,
                    static_cast<int64_t>(uuid));
}

// -----------------------------------------------------------------------------
// Slices and flows

// Closes the slices that ended before |ts|. Returns false if a slice from |ts|
// on, |dur| long, would stick out of one that is open.
bool TraceToJson::Impl::CloseSlices(int64_t ts,
                                    int64_t dur,
                                    std::vector<uint32_t>& stack) {
  bool has_pending = false;
  for (size_t i = stack.size(); i-- > 0;) {
    const Slice& slice = slices_[stack[i]];
    int64_t end = slice.ts + slice.dur;
    if (slice.dur == kPending) {
      has_pending = true;
      continue;
    }
    if (has_pending) {
      if (ts <= end)
        continue;
      // Slices inside of this one never ended.
      Count("misplaced_end_event");
      for (size_t j = i + 1; j < stack.size(); ++j)
        slices_[stack[j]].dur = end - slices_[stack[j]].ts;
      stack.resize(i);
      has_pending = false;
      continue;
    }
    if (end < ts || (end == ts && !(slice.dur == 0 && dur == 0))) {
      stack.pop_back();
      continue;
    }
    if (dur != kPending && ts < end && ts + dur > end) {
      Count("slice_drop_overlapping_complete_event");
      return false;
    }
  }
  return true;
}

uint32_t TraceToJson::Impl::BeginSlice(const Slice& slice) {
  std::vector<uint32_t>& stack = tracks_[slice.track].open_slices;
  if (!CloseSlices(slice.ts, slice.dur, stack))
    return kNone;
  auto id = static_cast<uint32_t>(slices_.size());
  slices_.push_back(slice);
  if (stack.size() >= kMaxDepth) {
    slices_.back().begin_event = kNone;
    slices_.back().passthrough_utid = kNone;
    slices_.back().phase = 0;
    return kNone;
  }
  stack.push_back(id);
  return id;
}

uint32_t TraceToJson::Impl::EndSlice(int64_t ts,
                                     uint32_t track,
                                     Strings::Id category,
                                     Strings::Id name) {
  std::vector<uint32_t>& stack = tracks_[track].open_slices;
  CloseSlices(ts, kPending, stack);
  for (size_t i = stack.size(); i-- > 0;) {
    uint32_t id = stack[i];
    Slice& slice = slices_[id];
    if (slice.dur != kPending || (category && category != slice.category) ||
        (name && slice.name && name != slice.name)) {
      continue;
    }
    slice.dur = ts - slice.ts;
    if (i + 1 == stack.size())
      stack.pop_back();
    return id;
  }
  return kNone;
}

void TraceToJson::Impl::BeginFlow(uint32_t slice, uint64_t id) {
  if (!open_flows_.emplace(id, slice).second)
    Count("flow_duplicate_id");
}

void TraceToJson::Impl::StepFlow(uint32_t slice, uint64_t id) {
  auto it = open_flows_.find(id);
  if (it == open_flows_.end()) {
    Count("flow_step_without_start");
    return;
  }
  AddFlow(id, it->second, slice);
  it->second = slice;
}

void TraceToJson::Impl::EndFlow(uint32_t slice, uint64_t id, bool close) {
  auto it = open_flows_.find(id);
  if (it == open_flows_.end()) {
    Count("flow_end_without_start");
    return;
  }
  AddFlow(id, it->second, slice);
  if (close)
    open_flows_.erase(it);
}

void TraceToJson::Impl::AddFlow(uint64_t id, uint32_t from, uint32_t to) {
  if (slices_[from].ts > slices_[to].ts)
    std::swap(from, to);
  // The ids of old flows are counted from 0, new ones are large.
  bool is_legacy = id < legacy_flows_.size();
  flows_.push_back({from, to, is_legacy ? static_cast<uint32_t>(id) : kNone});
}

// -----------------------------------------------------------------------------
// Going through the events in time order

void TraceToJson::Impl::Import() {
  at_end_ = true;
  for (ConstBytes bytes : std::exchange(deferred_, {}))
    ReadTimedPacket(bytes);

  auto by_time = [](const auto& a, const auto& b) { return a.ts < b.ts; };
  std::stable_sort(packets_.begin(), packets_.end(), by_time);
  std::stable_sort(events_.begin(), events_.end(), by_time);

  // At equal times whichever of the two is being read goes first.
  size_t packet = 0;
  uint32_t event = 0;
  while (packet < packets_.size() || event < events_.size()) {
    constexpr int64_t kEnd = std::numeric_limits<int64_t>::max();
    int64_t next_event = event < events_.size() ? events_[event].ts : kEnd;
    for (; packet < packets_.size() && packets_[packet].ts <= next_event;
         ++packet) {
      ImportPacket(packets_[packet]);
    }
    int64_t next_packet = packet < packets_.size() ? packets_[packet].ts : kEnd;
    for (; event < events_.size() && events_[event].ts <= next_packet;
         ++event) {
      if (!ImportEvent(event))
        Count("track_event_parser_errors");
    }
  }
  FinishMemorySnapshot();
}

void TraceToJson::Impl::ImportPacket(const Packet& packet) {
  TracePacket::Decoder decoder(packet.bytes);
  if (decoder.has_process_stats()) {
    ImportProcessStats(packet.ts, decoder.process_stats());
  } else if (decoder.has_memory_tracker_snapshot()) {
    ImportMemorySnapshot(packet.ts, decoder.memory_tracker_snapshot());
  } else if (decoder.has_track_descriptor()) {
    ImportTrackDescriptor(decoder.track_descriptor());
  } else if (decoder.has_chrome_events()) {
    ImportMetadata(decoder.chrome_events());
  }
}

void TraceToJson::Impl::ImportTrackDescriptor(ConstBytes bytes) {
  using protos::pbzero::ProcessDescriptor;
  namespace enums = protos::chrome_enums::pbzero;

  TrackDescriptor::Decoder track(bytes);
  if (!Resolve(track.uuid())) {
    Count("track_event_parser_errors");
    return;
  }
  if (track.has_thread()) {
    protos::pbzero::ThreadDescriptor::Decoder thread(track.thread());
    protos::pbzero::ChromeThreadDescriptor::Decoder chrome(
        track.chrome_thread());
    int64_t pid = thread.pid();
    int64_t tid = thread.tid();
    if (chrome.is_sandboxed_tid())
      tid = SyntheticTid(tid, pid);
    uint32_t utid = GetThread(tid, pid);
    if (thread.thread_name().size) {
      NameThread(utid, strings_.Add(View(thread.thread_name())),
                 kThreadDescriptor);
    } else if (thread.has_chrome_thread_type()) {
      NameThread(utid, AddName(ChromeThreadName(thread.chrome_thread_type())),
                 kThreadDescriptor);
    }
    if (chrome.has_thread_type()) {
      NameThread(utid, AddName(ChromeThreadName(chrome.thread_type())),
                 kThreadType);
    }
  } else if (track.has_process()) {
    ProcessDescriptor::Decoder process(track.process());
    uint32_t upid = GetProcess(static_cast<uint32_t>(process.pid()));
    if (process.process_name().size) {
      NameProcess(upid, strings_.Add(View(process.process_name())),
                  kProcessDescriptor);
    }
    if (process.start_timestamp_ns() > 0 && !processes_[upid].start_ts)
      processes_[upid].start_ts = process.start_timestamp_ns();
    if (process.has_chrome_process_type()) {
      int32_t type = process.chrome_process_type();
      NameProcess(upid, AddName(ChromeProcessName(type)),
                  type == ProcessDescriptor::PROCESS_RENDERER ? kRendererType
                                                              : kProcessType);
    }
    if (track.has_chrome_process()) {
      int32_t type = protos::pbzero::ChromeProcessDescriptor::Decoder(
                         track.chrome_process())
                         .process_type();
      NameProcess(upid, AddName(ChromeProcessName(type)),
                  type == enums::PROCESS_RENDERER ||
                          type == enums::PROCESS_RENDERER_EXTENSION
                      ? kRendererType
                      : kProcessType);
    }
  }
}

void TraceToJson::Impl::ImportProcessStats(int64_t ts, ConstBytes bytes) {
  protos::pbzero::ProcessStats::Decoder stats(bytes);
  for (auto it = stats.processes(); it; ++it) {
    protos::pbzero::ProcessStats::Process::Decoder process(*it);
    auto pid = static_cast<uint32_t>(process.pid());
    auto add = [&](bool Process::* has, bool is_peak_rss, uint64_t kb) {
      uint32_t upid = GetProcess(pid);
      if (!(processes_[upid].*has)) {
        // Counters have a track, and tracks are numbered.
        processes_[upid].*has = true;
        NewTrack({});
      }
      process_counters_.push_back({ts, upid, is_peak_rss, kb * 1024});
    };
    ProtoDecoder fields(*it);
    for (auto field = fields.ReadField(); field.valid();
         field = fields.ReadField()) {
      using Stats = protos::pbzero::ProcessStats::Process;
      if (field.id() == Stats::kIsPeakRssResettableFieldNumber) {
        processes_[GetProcess(pid)].peak_rss_resettable = field.as_bool();
      } else if (field.id() == Stats::kChromePrivateFootprintKbFieldNumber) {
        add(&Process::has_private_footprint, false, field.as_uint32());
      } else if (field.id() == Stats::kChromePeakResidentSetKbFieldNumber) {
        add(&Process::has_peak_rss, true, field.as_uint32());
      }
    }
  }
}

// The processes of one snapshot come in packets with the same time.
void TraceToJson::Impl::ImportMemorySnapshot(int64_t ts, ConstBytes bytes) {
  if (!snapshots_.empty() && snapshots_.back().ts != ts)
    FinishMemorySnapshot();
  if (snapshots_.empty() || snapshots_.back().ts != ts) {
    snapshots_.emplace_back();
    snapshots_.back().ts = ts;
  }
  snapshots_.back().parts.push_back(bytes);
}

void TraceToJson::Impl::FinishMemorySnapshot() {
  using Snapshot = protos::pbzero::MemoryTrackerSnapshot;
  if (snapshots_.empty() || !snapshots_.back().processes.empty())
    return;
  MemorySnapshot& snapshot = snapshots_.back();
  std::map<base::PlatformProcessId, uint32_t> pids;
  for (ConstBytes part : snapshot.parts) {
    Snapshot::Decoder decoder(part);
    for (auto it = decoder.process_memory_dumps(); it; ++it) {
      auto pid = static_cast<base::PlatformProcessId>(
          Snapshot::ProcessSnapshot::Decoder(*it).pid());
      pids.emplace(pid, 0);
    }
  }
  if (pids.empty()) {
    snapshots_.pop_back();
    return;
  }
  GlobalInstantTrack();
  for (const auto& [pid, unused] : pids) {
    snapshot.processes.push_back(GetProcess(static_cast<uint32_t>(pid)));
  }
  // Memory that is shared shows under pid 0.
  snapshot.processes.push_back(GetProcess(0));
}

uint32_t TraceToJson::Impl::GlobalInstantTrack() {
  if (global_instant_track_ == kNone)
    global_instant_track_ = NewTrack({});
  return global_instant_track_;
}

void TraceToJson::Impl::ImportMetadata(ConstBytes bytes) {
  protos::pbzero::ChromeEventBundle::Decoder bundle(bytes);
  if (!bundle.has_metadata())
    return;
  args_.Reset();
  for (auto it = bundle.metadata(); it; ++it) {
    protos::pbzero::ChromeMetadata::Decoder metadata(*it);
    std::string_view name = CStr(View(metadata.name()));
    if (metadata.has_string_value()) {
      args_.SetString(name, View(metadata.string_value()));
    } else if (metadata.has_int_value()) {
      args_.Set(name, Dom(metadata.int_value()));
    } else if (metadata.has_bool_value()) {
      args_.Set(name, Dom(static_cast<int64_t>(metadata.bool_value())));
    } else if (metadata.has_json_value()) {
      auto value = json::Parse(CStr(View(metadata.json_value())));
      args_.Set(name, value.ok() ? std::move(*value) : Dom());
    } else {
      Count("empty_chrome_metadata");
    }
  }
  if (auto* members = args_.Finish().GetMutableObject()) {
    for (auto& [name, value] : *members)
      metadata_[name] = std::move(value);
  }
}

Strings::Id TraceToJson::Impl::Category(const Generation& generation,
                                        const TrackEvent::Decoder& event) {
  constexpr uint32_t kField = InternedData::kEventCategoriesFieldNumber;
  auto iids = event.category_iids();
  auto names = event.categories();
  if (!iids && !names)
    return 0;
  if (!names) {
    uint64_t iid = *iids;
    if (!++iids) {
      Interned* entry = generation.Find(kField, iid);
      return entry ? InternedName(*entry)
                   : strings_.AddOwned("unknown(" + std::to_string(iid) + ")");
    }
  } else if (!iids) {
    ConstChars name = *names;
    if (!++names)
      return strings_.Add(View(name));
  }

  std::string all;
  auto add = [&all](std::string_view name) {
    if (!all.empty())
      all += ",";
    all += name;
  };
  for (iids = event.category_iids(); iids; ++iids) {
    if (Interned* entry = generation.Find(kField, *iids))
      add(strings_.Raw(InternedName(*entry)));
  }
  for (names = event.categories(); names; ++names)
    add(View(*names));
  return all.empty() ? 0 : strings_.AddOwned(std::move(all));
}

Strings::Id TraceToJson::Impl::InternedName(Interned& entry) {
  if (entry.name == kNone) {
    auto name = ProtoDecoder(entry.message)
                    .FindField(protos::pbzero::EventName::kNameFieldNumber);
    entry.name = strings_.Add(View(name.as_string()));
  }
  return entry.name;
}

// Everything about an event that the functions for its phase need.
struct TraceToJson::Impl::EventContext {
  uint32_t index;
  const Event& event;
  const Generation& generation;
  TrackEvent::Decoder decoder;
  LegacyEvent::Decoder legacy;
  Strings::Id category = 0;
  Strings::Id name = 0;
  uint64_t track_uuid = 0;
  // On the thread of the sequence, for events which name no track.
  bool is_on_thread = false;
  uint32_t utid = kNone;
  uint32_t upid = kNone;
  uint32_t passthrough_utid = kNone;
  bool has_thread_ts = false;

  uint32_t FindPassthroughThread(Impl& impl) const {
    return impl.GetThread(static_cast<uint32_t>(generation.tid()),
                          generation.pid());
  }
};

// Which thread or process an event is about. Returns false if it has none and
// needs one.
bool TraceToJson::Impl::FindThreadAndProcess(EventContext& e) {
  const Generation& generation = e.generation;
  const auto& defaults = generation.event_defaults;
  e.track_uuid = e.decoder.has_track_uuid() ? e.decoder.track_uuid()
                 : defaults                 ? defaults->track_uuid()
                                            : 0;
  if (e.track_uuid) {
    const DescriptorTrack* track = Resolve(e.track_uuid);
    if (!track)
      return false;
    if (track->scope == DescriptorTrack::kThread) {
      e.utid = track->id;
      e.upid = threads_[e.utid].upid;
    } else {
      if (track->scope == DescriptorTrack::kProcess)
        e.upid = track->id;
      if (generation.has_thread) {
        uint32_t utid = e.FindPassthroughThread(*this);
        if (e.upid == kNone || threads_[utid].upid == e.upid)
          e.passthrough_utid = utid;
      }
    }
  } else {
    e.is_on_thread = e.legacy.has_pid_override() ||
                     (generation.has_thread &&
                      (!e.decoder.has_track_uuid() || !e.decoder.has_type() ||
                       e.legacy.has_tid_override()));
    if (e.is_on_thread) {
      uint32_t pid = generation.pid();
      int64_t tid = generation.tid();
      if (e.legacy.has_pid_override()) {
        pid = static_cast<uint32_t>(e.legacy.pid_override());
        tid = SyntheticTid(-1, pid);
      }
      if (e.legacy.has_tid_override()) {
        tid = static_cast<uint32_t>(e.legacy.tid_override());
        if (IsSyntheticTid(generation.tid()))
          tid = SyntheticTid(tid, pid);
      }
      if (!pid || !tid)
        return false;
      e.utid = GetThread(tid, pid);
      e.upid = threads_[e.utid].upid;
    }
  }

  int32_t phase = e.legacy.phase();
  if (IsLegacyAsync(phase)) {
    e.passthrough_utid = e.utid;
  } else if (phase == 'i' || phase == 'I') {
    switch (e.legacy.instant_event_scope()) {
      case LegacyEvent::SCOPE_UNSPECIFIED:
      case LegacyEvent::SCOPE_THREAD:
        return e.utid != kNone;
      case LegacyEvent::SCOPE_PROCESS:
        if (e.upid == kNone)
          return false;
        [[fallthrough]];
      case LegacyEvent::SCOPE_GLOBAL:
        e.passthrough_utid = e.utid;
        e.utid = kNone;
        break;
    }
  }
  return true;
}

// The track that an event goes to, if there is one for it.
std::optional<uint32_t> TraceToJson::Impl::TrackFor(const EventContext& e,
                                                    Use use) {
  std::optional<uint32_t> track;
  if (!e.is_on_thread)
    track = DescriptorTrackId(e.track_uuid, e.name, use);

  int32_t phase = e.legacy.phase();
  if (IsLegacyAsync(phase))
    return LegacyAsyncTrack(e);
  if (phase == 'i' || phase == 'I') {
    if (e.legacy.instant_event_scope() == LegacyEvent::SCOPE_GLOBAL)
      return GlobalInstantTrack();
    if (e.legacy.instant_event_scope() == LegacyEvent::SCOPE_PROCESS) {
      auto [it, inserted] = process_instant_tracks_.emplace(e.upid, 0);
      if (inserted) {
        Track instants;
        instants.upid = e.upid;
        it->second = NewTrack(instants);
      }
      return it->second;
    }
  }
  return e.is_on_thread ? ThreadTrack(e.utid) : track;
}

std::optional<uint32_t> TraceToJson::Impl::LegacyAsyncTrack(
    const EventContext& e) {
  const LegacyEvent::Decoder& legacy = e.legacy;
  bool is_local = !legacy.has_unscoped_id() && !legacy.has_global_id();
  if (is_local && (!legacy.has_local_id() || e.upid == kNone))
    return std::nullopt;
  int64_t id = SourceId(legacy);
  int32_t phase = legacy.phase();
  bool is_nestable = phase == 'b' || phase == 'e' || phase == 'n';

  Track track;
  track.is_legacy_async = true;
  track.id_is_process_local = is_local;
  track.id_upid = e.upid == kNone ? 0 : e.upid;
  track.id_scope = is_nestable ? e.category : e.name;
  if (legacy.has_id_scope()) {
    std::string scope(strings_.Get(e.category));
    scope += ":";
    scope += View(legacy.id_scope());
    track.id_scope = strings_.AddOwned(std::move(scope));
  }
  // Events of an id stay together under the first name that it had.
  Strings::Id name =
      async_names_.emplace(std::pair(is_local ? e.upid : kNone, id), e.name)
          .first->second;
  TrackSet& set = track_sets_[{is_local ? kLocalAsync : kGlobalAsync,
                               is_local ? e.upid : 0, 0, track.id_scope, name}];
  Use use = phase == 'b' || phase == 'S'   ? Use::kBegin
            : phase == 'e' || phase == 'T' ? Use::kEnd
                                           : Use::kInstant;
  return TrackInSet(set, track, use, id);
}

bool TraceToJson::Impl::ImportEvent(uint32_t index) {
  const Event& event = events_[index];
  TrackEvent::Decoder decoder(event.bytes());
  EventContext e{index, event, *generations_[event.generation],
                 TrackEvent::Decoder(event.bytes()),
                 LegacyEvent::Decoder(decoder.legacy_event())};
  if (!e.decoder.type() && !e.legacy.has_phase())
    return false;

  e.category = Category(e.generation, e.decoder);
  uint64_t name_iid =
      e.decoder.name_iid() ? e.decoder.name_iid() : e.legacy.name_iid();
  if (name_iid) {
    if (Interned* entry =
            e.generation.Find(InternedData::kEventNamesFieldNumber, name_iid)) {
      e.name = InternedName(*entry);
    }
  } else if (e.decoder.has_name()) {
    e.name = strings_.Add(View(e.decoder.name()));
  }

  if (!FindThreadAndProcess(e))
    return false;

  // Counters don't show, but their tracks are numbered.
  const auto& defaults = e.generation.event_defaults;
  auto use_counters = [&](auto value, auto uuid, auto default_uuid) {
    if (!uuid)
      uuid = default_uuid;
    for (; value && uuid; ++value, ++uuid) {
      if (DescriptorTrackId(*uuid, 0, Use::kPlain) &&
          strings_.Get(descriptor_tracks_[*uuid].reservation.name) ==
              "thread_time") {
        e.has_thread_ts = event.has_thread_ts;
      }
    }
  };
  protozero::RepeatedFieldIterator<uint64_t> none;
  use_counters(e.decoder.extra_counter_values(),
               e.decoder.extra_counter_track_uuids(),
               defaults ? defaults->extra_counter_track_uuids() : none);
  use_counters(e.decoder.extra_double_counter_values(),
               e.decoder.extra_double_counter_track_uuids(),
               defaults ? defaults->extra_double_counter_track_uuids() : none);

  int32_t phase = e.legacy.phase();
  bool has_thread = e.utid != kNone;
  if (e.decoder.type() == TrackEvent::TYPE_COUNTER) {
    if (!TrackFor(e, Use::kPlain))
      return false;
    ImportActiveProcesses(e);
    return true;
  }
  if (!e.legacy.has_phase()) {
    switch (e.decoder.type()) {
      case TrackEvent::TYPE_SLICE_BEGIN:
        phase = has_thread ? 'B' : 'b';
        break;
      case TrackEvent::TYPE_SLICE_END:
        phase = has_thread ? 'E' : 'e';
        break;
      case TrackEvent::TYPE_INSTANT:
        phase = has_thread ? 'i' : 'n';
        break;
      default:
        break;
    }
  }
  // Only the low byte counts.
  switch (static_cast<char>(phase)) {
    case 'B':
    case 'E':
    case 'X':
      return has_thread && ImportThreadSlice(e, static_cast<char>(phase));
    case 'b':
    case 'S':
    case 'e':
    case 'F':
    case 'n':
    case 'T':
    case 'p':
      return ImportAsync(e, static_cast<char>(phase));
    case 'i':
    case 'I':
    case 'R': {
      Slice slice = NewSlice(e, 0);
      if (phase == 'R')
        slice.phase = 'R';
      if (has_thread && e.has_thread_ts) {
        slice.thread_ts = event.thread_ts;
        slice.has_thread_ts = slice.has_thread_dur = true;
      }
      return AddSlice(e, slice, Use::kInstant);
    }
    case 's':
    case 't':
    case 'f':
      return ImportLegacyFlow(e, static_cast<char>(phase));
    case 'M':
      return ImportName(e);
    default:
      return AddRawEvent(e);
  }
}

Slice TraceToJson::Impl::NewSlice(const EventContext& e, int64_t dur) {
  Slice slice = {};
  slice.ts = e.event.ts;
  slice.dur = dur;
  slice.category = e.category;
  slice.name = e.name;
  slice.begin_event = e.index;
  slice.passthrough_utid = e.passthrough_utid;
  return slice;
}

// Puts a slice on the track of its event. One that doesn't fit is dropped.
bool TraceToJson::Impl::AddSlice(const EventContext& e,
                                 Slice slice,
                                 Use use,
                                 bool has_flows) {
  std::optional<uint32_t> track = TrackFor(e, use);
  if (!track)
    return false;
  slice.track = *track;
  uint32_t id = BeginSlice(slice);
  if (id != kNone) {
    ImportActiveProcesses(e);
    if (has_flows)
      ImportFlows(e, id);
  }
  return true;
}

// Ends a slice. |id| is kNone if none was open.
bool TraceToJson::Impl::FinishSlice(const EventContext& e, uint32_t& id) {
  std::optional<uint32_t> track = TrackFor(e, Use::kEnd);
  if (!track)
    return false;
  id = EndSlice(e.event.ts, *track, e.category, e.name);
  if (id != kNone) {
    Slice& slice = slices_[id];
    slice.end_event = e.index;
    if (slice.passthrough_utid == kNone)
      slice.passthrough_utid = e.passthrough_utid;
    ImportActiveProcesses(e);
    ImportFlows(e, id);
  }
  return true;
}

bool TraceToJson::Impl::ImportThreadSlice(const EventContext& e, char phase) {
  int64_t thread_ts = e.event.thread_ts;
  if (phase == 'E') {
    uint32_t id;
    if (!FinishSlice(e, id))
      return false;
    if (id != kNone && e.has_thread_ts && slices_[id].has_thread_ts &&
        thread_ts != slices_[id].thread_ts) {
      slices_[id].thread_dur = thread_ts - slices_[id].thread_ts;
      slices_[id].has_thread_dur = true;
    }
    return true;
  }
  int64_t dur = phase == 'X' ? e.legacy.duration_us() * 1000 : kPending;
  if (phase == 'X' && dur < 0)
    return false;
  Slice slice = NewSlice(e, dur);
  if (e.has_thread_ts) {
    slice.thread_ts = thread_ts;
    slice.has_thread_ts = true;
    if (phase == 'X') {
      slice.thread_dur = e.legacy.thread_duration_us() * 1000;
      slice.has_thread_dur = true;
    }
  }
  return AddSlice(e, slice, phase == 'X' ? Use::kPlain : Use::kBegin);
}

bool TraceToJson::Impl::ImportAsync(const EventContext& e, char phase) {
  bool has_thread_ts = e.legacy.use_async_tts();
  if (phase == 'e' || phase == 'F') {
    uint32_t id;
    if (!FinishSlice(e, id))
      return false;
    // The time at the end was never taken into account.
    if (id != kNone && has_thread_ts && slices_[id].has_thread_dur)
      slices_[id].thread_dur = -slices_[id].thread_ts;
    return true;
  }
  bool is_begin = phase == 'b' || phase == 'S';
  bool is_step = phase == 'T' || phase == 'p';
  Slice slice = NewSlice(e, is_begin ? kPending : 0);
  if (phase == 'S' || is_step)
    slice.phase = phase;
  if (has_thread_ts && !is_step) {
    slice.thread_ts = e.has_thread_ts ? e.event.thread_ts : 0;
    slice.thread_dur = is_begin ? kPending : 0;
    slice.has_thread_ts = slice.has_thread_dur = true;
  }
  return AddSlice(e, slice, is_begin ? Use::kBegin : Use::kInstant,
                  /*has_flows=*/!is_step);
}

bool TraceToJson::Impl::ImportLegacyFlow(const EventContext& e, char phase) {
  if (!e.legacy.has_unscoped_id()) {
    Count("flow_invalid_id");
    return false;
  }
  auto [it, inserted] = legacy_flow_ids_.emplace(
      std::tuple(e.legacy.unscoped_id(), e.category, e.name),
      static_cast<uint32_t>(legacy_flows_.size()));
  if (inserted)
    legacy_flows_.push_back({e.category, e.name});
  std::optional<uint32_t> track = TrackFor(e, Use::kPlain);
  if (!track)
    return false;
  if (phase == 'f' && !e.legacy.bind_to_enclosing())
    return true;
  const std::vector<uint32_t>& stack = tracks_[*track].open_slices;
  if (stack.empty())
    Count("flow_no_enclosing_slice");
  else if (phase == 's')
    BeginFlow(stack.back(), it->second);
  else if (phase == 't')
    StepFlow(stack.back(), it->second);
  else
    EndFlow(stack.back(), it->second, /*close=*/false);
  return true;
}

void TraceToJson::Impl::ImportFlows(const EventContext& e, uint32_t slice) {
  if (e.legacy.has_bind_id()) {
    uint64_t id = e.legacy.bind_id();
    switch (e.legacy.flow_direction()) {
      case LegacyEvent::FLOW_OUT:
        BeginFlow(slice, id);
        break;
      case LegacyEvent::FLOW_INOUT:
        StepFlow(slice, id);
        break;
      case LegacyEvent::FLOW_IN:
        EndFlow(slice, id, /*close=*/false);
        break;
      default:
        Count("flow_without_direction");
    }
  }
  const TrackEvent::Decoder& event = e.decoder;
  for (auto it = event.has_flow_ids() ? event.flow_ids() : event.flow_ids_old();
       it; ++it) {
    if (open_flows_.count(*it))
      StepFlow(slice, *it);
    else
      BeginFlow(slice, *it);
  }
  for (auto it = event.has_terminating_flow_ids()
                     ? event.terminating_flow_ids()
                     : event.terminating_flow_ids_old();
       it; ++it) {
    if (open_flows_.count(*it))
      EndFlow(slice, *it, /*close=*/true);
  }
}

// The names of threads and processes also come as events.
bool TraceToJson::Impl::ImportName(const EventContext& e) {
  if (!e.name)
    return false;
  std::string_view kind = strings_.Get(e.name);
  bool is_thread = kind == "thread_name";
  if (!is_thread && kind != "process_name") {
    AddRawEvent(e);
    return true;
  }
  auto annotation = e.decoder.debug_annotations();
  if ((is_thread ? e.utid : e.upid) == kNone || !annotation)
    return false;
  ConstChars name =
      protos::pbzero::DebugAnnotation::Decoder(*annotation).string_value();
  if (!name.size)
    return true;
  if (is_thread)
    NameThread(e.utid, strings_.Add(View(name)), kThreadType);
  else
    NameProcess(e.upid, strings_.Add(View(name)), kProcessDescriptor);
  return true;
}

bool TraceToJson::Impl::AddRawEvent(const EventContext& e) {
  if (e.utid == kNone)
    return false;
  raw_events_.push_back({e.index, e.utid, e.category, e.name, e.event.thread_ts,
                         e.has_thread_ts});
  ImportActiveProcesses(e);
  return true;
}

void TraceToJson::Impl::ImportActiveProcesses(const EventContext& e) {
  if (!e.decoder.has_chrome_active_processes())
    return;
  protos::pbzero::ChromeActiveProcesses::Decoder active(
      e.decoder.chrome_active_processes());
  for (auto it = active.pid(); it; ++it)
    GetProcess(static_cast<uint32_t>(*it));
}

// -----------------------------------------------------------------------------
// Arguments

void TraceToJson::Impl::DecodeArgs(uint32_t index, bool has_thread) {
  if (index == kNone)
    return;
  const Event& data = events_[index];
  const Generation& generation = *generations_[data.generation];
  args_.set_generation(&generation);
  TrackEvent::Decoder event(data.bytes());
  using protos::pbzero::SourceLocation;
  constexpr uint32_t kSourceLocations =
      InternedData::kSourceLocationsFieldNumber;

  auto check = [this](bool ok) {
    if (!ok)
      Count("track_event_parser_errors");
  };
  auto add_location = [&](uint64_t iid, const std::string& prefix) {
    auto location = generation.Decode<SourceLocation>(kSourceLocations, iid);
    check(location.has_value());
    if (!location)
      return;
    args_.Set(prefix + ".file_name",
              Dom(WithForwardSlashes(location->file_name())));
    args_.SetString(prefix + ".function_name", View(location->function_name()));
    args_.Set(prefix + ".line_number",
              Dom(static_cast<uint64_t>(location->line_number())));
  };

  if (event.has_source_location_iid())
    add_location(event.source_location_iid(), "source");
  if (event.has_task_execution()) {
    add_location(protos::pbzero::TaskExecution::Decoder(event.task_execution())
                     .posted_from_iid(),
                 "task.posted_from");
  }
  if (event.has_log_message())
    check(has_thread && DecodeLogMessage(generation, event.log_message()));
  if (event.has_chrome_histogram_sample()) {
    protos::pbzero::ChromeHistogramSample::Decoder sample(
        event.chrome_histogram_sample());
    if (sample.has_name_iid()) {
      auto name = generation.Decode<protos::pbzero::HistogramName>(
          InternedData::kHistogramNamesFieldNumber, sample.name_iid());
      check(name && !sample.has_name());
      if (name && !sample.has_name())
        args_.SetString("chrome_histogram_sample.name", View(name->name()));
    }
  }

  int unknown_extensions = 0;
  check(args_parser_
            .ParseMessage(data.bytes(), ".perfetto.protos.TrackEvent",
                          &reflect_fields_, args_, &unknown_extensions)
            .ok());
  if (unknown_extensions)
    stats_["unknown_extension_fields"] += unknown_extensions;

  auto key = args_parser_.EnterDictionary("debug");
  util::DebugAnnotationParser parser(args_parser_);
  for (auto it = event.debug_annotations(); it; ++it)
    check(parser.Parse(*it, args_).ok());
}

bool TraceToJson::Impl::DecodeLogMessage(const Generation& generation,
                                         ConstBytes bytes) {
  protos::pbzero::LogMessage::Decoder message(bytes);
  auto body = generation.Decode<protos::pbzero::LogMessageBody>(
      InternedData::kLogMessageBodyFieldNumber, message.body_iid());
  if (!body)
    return false;
  const std::string prefix = "track_event.log_message";
  args_.SetString(prefix + ".message", View(body->body()));
  if (message.has_source_location_iid()) {
    auto location = generation.Decode<protos::pbzero::SourceLocation>(
        InternedData::kSourceLocationsFieldNumber,
        message.source_location_iid());
    if (!location)
      return false;
    args_.SetString(prefix + ".file_name", View(location->file_name()));
    args_.SetString(prefix + ".function_name", View(location->function_name()));
    args_.Set(prefix + ".line_number",
              Dom(static_cast<int64_t>(location->line_number())));
  }
  if (message.has_prio()) {
    args_.Set("track_event.priority",
              Dom(static_cast<int64_t>(message.prio())));
  }
  return true;
}

// A slice has the arguments of the event that began it and of the one that
// ended it.
const Dom& TraceToJson::Impl::SliceArgs(const Slice& slice) {
  args_.Reset();
  bool has_thread = tracks_[slice.track].utid != kNone;
  DecodeArgs(slice.begin_event, has_thread);
  DecodeArgs(slice.end_event, has_thread);
  return args_.Finish();
}

// -----------------------------------------------------------------------------
// Writing

// An event as it is printed. Times are in microseconds.
struct TraceToJson::Impl::JsonEvent {
  char phase = 0;
  Strings::Id category = 0;
  Strings::Id name = 0;
  int pid = 0;
  int tid = 0;
  int64_t ts = 0;
  std::optional<int64_t> dur;
  std::optional<int64_t> thread_ts;
  std::optional<int64_t> thread_dur;
  bool use_async_tts = false;
  std::optional<uint64_t> id;
  enum IdKind { kPlainId, kNumber, kLocal, kGlobal } id_kind = kPlainId;
  std::string_view id_scope;
  char instant_scope = 0;
  bool bind_to_enclosing = false;

  void set_process(std::pair<int, int> pid_and_tid) {
    std::tie(pid, tid) = pid_and_tid;
  }
};

void TraceToJson::Impl::Print(std::string_view text) {
  buffer_ += text;
  if (buffer_.size() > kChunkSize) {
    (*output_)(std::move(buffer_), true);
    buffer_.clear();
  }
}

void TraceToJson::Impl::PrintEvent() {
  if (!first_event_)
    buffer_ += ",\n";
  first_event_ = false;
  base::StringView text = json_.GetStringView();
  Print({text.data(), text.size()});
  json_.Clear();
}

void TraceToJson::Impl::WriteEvent(const JsonEvent& event, const Dom& args) {
  auto text = [this](const char* key, std::string_view value) {
    json_.Key(key);
    json_.StringValue(value);
  };
  auto number = [this](const char* key, int64_t value) {
    json_.Key(key);
    json_.NumberValue(value);
  };

  // The members are in alphabetical order.
  json_.OpenObject();
  json_.Key("args");
  json::Serialize(args, json_);
  if (event.bind_to_enclosing)
    text("bp", "e");
  text("cat", strings_.Get(event.category));
  if (event.dur)
    number("dur", *event.dur);
  if (event.id) {
    if (event.id_kind == JsonEvent::kNumber) {
      number("id", static_cast<int64_t>(*event.id));
    } else if (event.id_kind == JsonEvent::kPlainId) {
      text("id", base::Uint64ToHexString(*event.id));
    } else {
      json_.Key("id2");
      json_.OpenObject();
      text(event.id_kind == JsonEvent::kLocal ? "local" : "global",
           base::Uint64ToHexString(*event.id));
      json_.CloseObject();
    }
  }
  text("name", strings_.Get(event.name));
  text("ph", {&event.phase, event.phase ? 1u : 0u});
  number("pid", event.pid);
  if (event.instant_scope)
    text("s", {&event.instant_scope, 1});
  if (event.id_scope.data())
    text("scope", event.id_scope);
  if (event.thread_dur)
    number("tdur", *event.thread_dur);
  number("tid", event.tid);
  number("ts", event.ts);
  if (event.thread_ts)
    number("tts", *event.thread_ts);
  if (event.use_async_tts)
    number("use_async_tts", 1);
  json_.CloseObject();
  PrintEvent();
}

void TraceToJson::Impl::Write(const std::string& label, const Output& output) {
  Import();
  NumberProcessesAndThreads();

  output_ = &output;
  buffer_.reserve(kChunkSize + kChunkSize / 4);
  bool has_all = label.empty();
  if (has_all)
    Print("{\"traceEvents\":[\n");
  if (has_all || label == "traceEvents") {
    WriteNames();
    WriteSlices();
    WriteFlows();
    WriteRawEvents();
    WriteMemorySnapshots();
    WriteAsyncSlices();
  }
  if (has_all)
    Print("]");
  if (has_all || label == "metadata")
    WriteMetadata();
  if (has_all)
    Print("}");
  output(std::move(buffer_), false);
}

// Old formats have nothing but the numbers to tell processes apart. If one is
// used twice, the later process gets another.
void TraceToJson::Impl::NumberProcessesAndThreads() {
  std::unordered_set<int64_t> used;
  for (const Process& process : processes_)
    used.insert(process.pid);
  for (const Thread& thread : threads_)
    used.insert(thread.tid);
  int64_t next = std::numeric_limits<uint32_t>::max();
  auto make_up = [&] {
    while (used.count(next))
      --next;
    return next--;
  };

  std::unordered_set<int64_t> pids;
  for (const Process& process : processes_) {
    int64_t pid = process.pid;
    if (!pids.insert(pid).second)
      pid = make_up();
    out_pids_.push_back(pid);
  }
  std::set<std::pair<int64_t, int64_t>> tids;
  for (const Thread& thread : threads_) {
    int64_t pid = thread.upid == kNone ? 0 : out_pids_[thread.upid];
    int64_t tid = thread.tid;
    if (!tids.emplace(pid, tid).second) {
      tid = make_up();
      tids.emplace(pid, tid);
    }
    out_tids_.emplace_back(pid, tid);
  }
}

void TraceToJson::Impl::WriteNames() {
  Strings::Id category = strings_.Add("__metadata");
  auto write = [&](std::string_view kind, const char* arg,
                   std::string_view value, std::pair<int, int> pid_and_tid) {
    JsonEvent event;
    event.phase = 'M';
    event.category = category;
    event.name = strings_.Add(kind);
    event.set_process(pid_and_tid);
    Dom args(Type::kObject);
    args[arg] = Dom(value);
    WriteEvent(event, args);
  };
  for (uint32_t utid = 0; utid < threads_.size(); ++utid) {
    if (threads_[utid].name) {
      write("thread_name", "name", strings_.Get(threads_[utid].name),
            PidAndTid(utid));
    }
  }
  for (uint32_t upid = 0; upid < processes_.size(); ++upid) {
    if (processes_[upid].name) {
      write("process_name", "name", strings_.Get(processes_[upid].name),
            {PidOf(upid), 0});
    }
  }
  int64_t end = 0;
  for (const Slice& slice : slices_)
    end = std::max(end, slice.ts + slice.dur);
  if (!end)
    return;
  for (uint32_t upid = 0; upid < processes_.size(); ++upid) {
    if (processes_[upid].start_ts) {
      int64_t seconds = (end - *processes_[upid].start_ts) / 1000000000;
      write("process_uptime_seconds", "uptime", std::to_string(seconds),
            {PidOf(upid), 0});
    }
  }
}

void TraceToJson::Impl::WriteSlices() {
  for (uint32_t i = 0; i < slices_.size(); ++i) {
    const Slice& slice = slices_[i];
    if (!slice.category || strings_.Get(slice.category) == "binder")
      continue;
    const Track& track = tracks_[slice.track];
    if (track.is_child || track.is_legacy_async) {
      (slice.dur == 0 && !slice.phase ? async_instants_ : async_begins_)
          .push_back(i);
      if (slice.dur > 0)
        async_ends_.push_back(i);
      continue;
    }
    bool is_on_thread = track.utid != kNone;
    if (!is_on_thread && slice.dur)
      continue;  // Only instants can stand outside of threads.

    JsonEvent event;
    event.category = slice.category;
    event.name = slice.name;
    event.ts = slice.ts / 1000;
    if (is_on_thread) {
      event.set_process(PidAndTid(track.utid));
      if (slice.has_thread_dur && slice.thread_ts > 0) {
        event.thread_ts = slice.thread_ts / 1000;
        if (slice.dur > 0)
          event.thread_dur = slice.thread_dur / 1000;
      }
    } else if (track.upid != kNone) {
      event.set_process(PidAndPassthroughTid(track.upid, slice));
    }
    if (slice.dur == 0) {
      event.phase = slice.phase ? slice.phase : 'I';
      event.instant_scope = is_on_thread          ? 't'
                            : track.upid != kNone ? 'p'
                                                  : 'g';
    } else if (slice.dur > 0) {
      event.phase = 'X';
      event.dur = slice.dur / 1000;
    } else {
      event.phase = 'B';
    }
    WriteEvent(event, SliceArgs(slice));
  }
}

std::pair<int, int> TraceToJson::Impl::PidAndPassthroughTid(
    uint32_t upid,
    const Slice& slice) const {
  int pid = PidOf(upid);
  return {pid, slice.passthrough_utid == kNone
                   ? pid
                   : PidAndTid(slice.passthrough_utid).second};
}

void TraceToJson::Impl::WriteAsyncSlice(const Slice& slice, bool is_end) {
  const Track& track = tracks_[slice.track];
  JsonEvent event;
  event.category = slice.category;
  event.name = slice.name;
  event.ts = (is_end ? slice.ts + slice.dur : slice.ts) / 1000;
  if (track.is_legacy_async) {
    event.set_process(PidAndPassthroughTid(track.id_upid, slice));
    // Both events have an id. The last one counts.
    const Event& source =
        events_[slice.end_event != kNone ? slice.end_event : slice.begin_event];
    event.id = static_cast<uint64_t>(SourceId(LegacyEvent::Decoder(
        TrackEvent::Decoder(source.bytes()).legacy_event())));
    event.id_kind =
        track.id_is_process_local ? JsonEvent::kLocal : JsonEvent::kPlainId;
    if (std::string_view scope = strings_.Get(track.id_scope); !scope.empty())
      event.id_scope = scope;
  } else {
    event.id = slice.track;
    if (track.utid != kNone) {
      event.set_process(PidAndTid(track.utid));
      event.id_kind = JsonEvent::kLocal;
    } else if (track.upid != kNone) {
      event.set_process(PidAndPassthroughTid(track.upid, slice));
      event.id_kind = JsonEvent::kLocal;
    } else if (slice.passthrough_utid != kNone) {
      event.set_process(PidAndTid(slice.passthrough_utid));
    }
  }
  if (slice.has_thread_dur && slice.thread_ts > 0) {
    int64_t end = slice.thread_ts + slice.thread_dur;
    event.thread_ts = (is_end ? end : slice.thread_ts) / 1000;
    event.use_async_tts = true;
  }
  if (is_end) {
    event.phase = slice.phase ? 'F' : 'e';
    WriteEvent(event, Dom(Type::kObject));
    return;
  }
  event.phase = slice.phase ? slice.phase : slice.dur == 0 ? 'n' : 'b';
  WriteEvent(event, SliceArgs(slice));
}

// Begins and ends of async slices are separate events, in the order of time.
// At the same time, slices end before others begin, and the one that began
// last ends first.
void TraceToJson::Impl::WriteAsyncSlices() {
  auto begin_of = [this](uint32_t i) { return slices_[i].ts / 1000; };
  auto end_of = [this](uint32_t i) {
    return (slices_[i].ts + slices_[i].dur) / 1000;
  };
  std::stable_sort(
      async_ends_.begin(), async_ends_.end(),
      [&](uint32_t a, uint32_t b) { return end_of(a) > end_of(b); });

  auto instant = async_instants_.begin();
  auto end = async_ends_.rbegin();
  auto begin = async_begins_.begin();
  constexpr int64_t kNever = std::numeric_limits<int64_t>::max();
  while (true) {
    int64_t instant_ts =
        instant == async_instants_.end() ? kNever : begin_of(*instant);
    int64_t end_ts = end == async_ends_.rend() ? kNever : end_of(*end);
    int64_t begin_ts = begin == async_begins_.end() ? kNever : begin_of(*begin);
    if (instant_ts == kNever && end_ts == kNever && begin_ts == kNever)
      return;
    if (instant_ts <= end_ts && instant_ts <= begin_ts)
      WriteAsyncSlice(slices_[*instant++], /*is_end=*/false);
    else if (end_ts < instant_ts && end_ts <= begin_ts)
      WriteAsyncSlice(slices_[*end++], /*is_end=*/true);
    else
      WriteAsyncSlice(slices_[*begin++], /*is_end=*/false);
  }
}

void TraceToJson::Impl::WriteFlows() {
  const Dom no_args(Type::kObject);
  for (uint32_t i = 0; i < flows_.size(); ++i) {
    const Flow& flow = flows_[i];
    const Slice& out = slices_[flow.out];
    const Slice& in = slices_[flow.in];
    uint32_t out_thread = tracks_[out.track].utid;
    uint32_t in_thread = tracks_[in.track].utid;
    if (out_thread == kNone || in_thread == kNone)
      continue;
    JsonEvent event;
    event.id = i;
    event.id_kind = JsonEvent::kNumber;
    if (flow.legacy_id != kNone) {
      event.category = legacy_flows_[flow.legacy_id].category;
      event.name = legacy_flows_[flow.legacy_id].name;
    } else {
      event.category = out.category;
      event.name = out.name;
    }
    event.phase = 's';
    event.set_process(PidAndTid(out_thread));
    event.ts = out.ts / 1000;
    WriteEvent(event, no_args);
    event.phase = 'f';
    event.bind_to_enclosing = true;
    event.set_process(PidAndTid(in_thread));
    event.ts = in.ts / 1000;
    WriteEvent(event, no_args);
  }
}

void TraceToJson::Impl::WriteRawEvents() {
  for (const RawEvent& raw : raw_events_) {
    LegacyEvent::Decoder legacy(
        TrackEvent::Decoder(events_[raw.event].bytes()).legacy_event());
    JsonEvent event;
    event.phase = static_cast<char>(legacy.phase());
    event.category = raw.category;
    event.name = raw.name;
    event.set_process(PidAndTid(raw.utid));
    event.ts = events_[raw.event].ts / 1000;
    if (legacy.has_duration_us())
      event.dur = legacy.duration_us();
    if (raw.has_thread_ts) {
      event.thread_ts = raw.thread_ts / 1000;
      if (legacy.has_thread_duration_us())
        event.thread_dur = legacy.thread_duration_us();
    }
    event.use_async_tts = legacy.use_async_tts();
    if (legacy.has_unscoped_id() || legacy.has_global_id() ||
        legacy.has_local_id()) {
      event.id = static_cast<uint64_t>(SourceId(legacy));
      event.id_kind = legacy.has_unscoped_id() ? JsonEvent::kPlainId
                      : legacy.has_global_id() ? JsonEvent::kGlobal
                                               : JsonEvent::kLocal;
      if (legacy.id_scope().size)
        event.id_scope = CStr(View(legacy.id_scope()));
    }
    args_.Reset();
    DecodeArgs(raw.event, /*has_thread=*/true);
    Dom& args = args_.Finish();
    if (event.phase == 'O' && !args.HasMember("snapshot"))
      args["snapshot"] = Dom(Type::kObject);
    WriteEvent(event, args);
  }
}

// -----------------------------------------------------------------------------
// Memory snapshots

namespace {

using MemoryNode = GlobalNodeGraph::Node;

GraphProcessor::RawMemoryNodeMap ReadMemoryNodes(
    const std::vector<ConstBytes>& parts,
    LevelOfDetail level) {
  using Snapshot = protos::pbzero::MemoryTrackerSnapshot;
  using ProcessSnapshot = Snapshot::ProcessSnapshot;
  GraphProcessor::RawMemoryNodeMap processes;
  for (ConstBytes part : parts) {
    Snapshot::Decoder decoder(part);
    for (auto it = decoder.process_memory_dumps(); it; ++it) {
      ProcessSnapshot::Decoder process(*it);
      RawProcessMemoryNode::MemoryNodesMap nodes;
      for (auto dump = process.allocator_dumps(); dump; ++dump) {
        ProcessSnapshot::MemoryNode::Decoder node(*dump);
        std::vector<RawMemoryGraphNode::MemoryNodeEntry> entries;
        if (node.has_size_bytes()) {
          entries.emplace_back("size", RawMemoryGraphNode::kUnitsBytes,
                               node.size_bytes());
        }
        for (auto field = node.entries(); field; ++field) {
          ProcessSnapshot::MemoryNode::MemoryNodeEntry::Decoder entry(*field);
          std::string units =
              entry.units() == 1   ? RawMemoryGraphNode::kUnitsBytes
              : entry.units() == 2 ? RawMemoryGraphNode::kUnitsObjects
                                   : "";
          if (entry.has_value_uint64()) {
            entries.emplace_back(entry.name().ToStdString(), units,
                                 entry.value_uint64());
          } else if (entry.has_value_string()) {
            entries.emplace_back(entry.name().ToStdString(), units,
                                 entry.value_string().ToStdString());
          }
        }
        std::string name = node.absolute_name().ToStdString();
        auto raw = std::make_unique<RawMemoryGraphNode>(
            name, level, MemoryAllocatorNodeId(node.id()), std::move(entries));
        if (node.weak())
          raw->set_flags(RawMemoryGraphNode::kWeak);
        nodes.emplace(std::move(name), std::move(raw));
      }
      RawProcessMemoryNode::AllocatorNodeEdgesMap edges;
      for (auto field = process.memory_edges(); field; ++field) {
        ProcessSnapshot::MemoryEdge::Decoder edge(*field);
        MemoryAllocatorNodeId source(edge.source_id());
        edges.emplace(
            source,
            std::make_unique<MemoryGraphEdge>(
                source, MemoryAllocatorNodeId(edge.target_id()),
                static_cast<int>(edge.importance()), edge.overridable()));
      }
      processes.emplace(static_cast<base::PlatformProcessId>(process.pid()),
                        std::make_unique<RawProcessMemoryNode>(
                            level, std::move(edges), std::move(nodes)));
    }
  }
  return processes;
}

Dom MemoryAttribute(const MemoryNode::Entry& entry) {
  Dom out(Type::kObject);
  if (entry.type == MemoryNode::Entry::kString) {
    out["type"] = "string";
    out["units"] = "";
    out["value"] = Dom(CStr(entry.value_string));
  } else {
    out["type"] = "scalar";
    out["units"] = entry.units == MemoryNode::Entry::kBytes     ? "bytes"
                   : entry.units == MemoryNode::Entry::kObjects ? "objects"
                                                                : "unknown";
    out["value"] = base::Uint64ToHexStringNoPrefix(entry.value_uint64);
  }
  return out;
}

}  // namespace

void TraceToJson::Impl::WriteMemorySnapshots() {
  // Nodes are numbered through all snapshots.
  uint32_t next_node = 0;
  for (uint32_t index = 0; index < snapshots_.size(); ++index) {
    const MemorySnapshot& snapshot = snapshots_[index];
    using Level = LevelOfDetail;
    uint32_t level = static_cast<uint32_t>(
        protos::pbzero::MemoryTrackerSnapshot::Decoder(snapshot.parts.back())
            .level_of_detail());
    const char* level_name = level == 1   ? "light"
                             : level == 2 ? "background"
                                          : "detailed";
    auto write = [&](int64_t pid, Dom dumps) {
      dumps["level_of_detail"] = level_name;
      Dom event(Type::kObject);
      event["args"]["dumps"] = std::move(dumps);
      event["cat"] = "disabled-by-default-memory-infra";
      event["id"] = base::Uint64ToHexString(index);
      event["name"] = "periodic_interval";
      event["ph"] = "v";
      event["pid"] = pid;
      event["tid"] = -1;
      event["ts"] = snapshot.ts / 1000;
      json::Serialize(event, json_);
      PrintEvent();
    };

    for (uint32_t upid = 0; upid < processes_.size(); ++upid) {
      const Process& process = processes_[upid];
      Dom totals(Type::kObject);
      auto counter = [&](bool is_peak_rss) {
        for (const ProcessCounter& c : process_counters_) {
          if (c.ts == snapshot.ts && c.upid == upid &&
              c.is_peak_rss == is_peak_rss) {
            return base::Uint64ToHexStringNoPrefix(c.value);
          }
        }
        return base::Uint64ToHexStringNoPrefix(0);
      };
      if (process.has_private_footprint)
        totals["private_footprint_bytes"] = counter(false);
      if (process.has_peak_rss)
        totals["peak_resident_set_size"] = counter(true);
      if (process.peak_rss_resettable)
        totals["is_peak_rss_resettable"] = *process.peak_rss_resettable;
      if (totals.empty())
        continue;
      Dom dumps(Type::kObject);
      dumps["process_totals"] = std::move(totals);
      write(process.pid, std::move(dumps));
    }

    auto nodes =
        ReadMemoryNodes(snapshot.parts, level == 1   ? Level::kLight
                                        : level == 2 ? Level::kBackground
                                                     : Level::kDetailed);
    auto graph = GraphProcessor::CreateMemoryGraph(nodes);
    GraphProcessor::CalculateSizesForGraph(graph.get());

    // The nodes of a process, by path, and its edges to others.
    struct ProcessDump {
      int64_t pid;
      uint32_t first_node;
      Dom allocators;
      Dom edges;
    };
    std::vector<ProcessDump> dumps;
    std::map<MemoryAllocatorNodeId, uint32_t> numbers;
    auto add_node = [&](auto& self, MemoryNode& node, const std::string& path,
                        Dom& allocators) -> void {
      if (!path.empty()) {
        uint32_t number = next_node++;
        numbers.emplace(node.id(), number);
        Dom& out = allocators[path];
        for (const auto& [name, entry] : node.const_entries()) {
          bool is_number = entry.type == MemoryNode::Entry::kUInt64;
          bool is_size = name == "size" || name == "effective_size";
          if (is_number ? is_size && !entry.value_uint64
                        : CStr(entry.value_string).empty()) {
            continue;
          }
          out["attrs"][name] = MemoryAttribute(entry);
        }
        out["guid"] = base::Uint64ToHexStringNoPrefix(number);
      }
      for (const auto& [name, child] : *node.children())
        self(self, *child, path.empty() ? name : path + "/" + name, allocators);
    };
    auto process = snapshot.processes.begin();
    auto add_process = [&](GlobalNodeGraph::Process& memory) {
      ProcessDump& dump = dumps.emplace_back();
      dump.pid = out_pids_[*process++];
      dump.first_node = next_node;
      add_node(add_node, *memory.root(), "", dump.allocators);
    };
    for (const auto& [pid, memory] : graph->process_node_graphs())
      add_process(*memory);
    add_process(*graph->shared_memory_graph());

    for (const auto& edge : graph->edges()) {
      auto source = numbers.find(edge.source()->id());
      auto target = numbers.find(edge.target()->id());
      if (source == numbers.end() || target == numbers.end())
        continue;
      Dom out(Type::kObject);
      out["importance"] = static_cast<int64_t>(edge.priority());
      out["source"] = base::Uint64ToHexStringNoPrefix(source->second);
      out["target"] = base::Uint64ToHexStringNoPrefix(target->second);
      out["type"] = "ownership";
      auto owner = std::find_if(
          dumps.rbegin(), dumps.rend(),
          [&](const auto& d) { return d.first_node <= source->second; });
      owner->edges.Append(std::move(out));
    }
    for (ProcessDump& dump : dumps) {
      // Shared memory shows with the first process that isn't 0.
      int64_t pid = dump.pid;
      for (const ProcessDump& other : dumps) {
        if (pid)
          break;
        pid = other.pid;
      }
      Dom out(Type::kObject);
      if (!dump.allocators.IsNull())
        out["allocators"] = std::move(dump.allocators);
      if (!dump.edges.IsNull())
        out["allocators_graph"] = std::move(dump.edges);
      write(pid, std::move(out));
    }
  }
}

void TraceToJson::Impl::WriteMetadata() {
  Dom& stats = metadata_["trace_processor_stats"];
  stats = std::move(service_stats_);
  if (stats.IsNull())
    stats = Dom(Type::kObject);
  for (const auto& [name, value] : stats_)
    stats[name] = value;
  std::string text = json::Serialize(metadata_);
  Print(",\"metadata\":\n");
  Print(text);
}

// -----------------------------------------------------------------------------

TraceToJson::TraceToJson() : impl_(std::make_unique<Impl>()) {}
TraceToJson::~TraceToJson() = default;

std::pair<const uint8_t*, size_t> TraceToJson::ChromeTrackEventDescriptor() {
  return {kChromeTrackEventExtensionDescriptor.data(),
          kChromeTrackEventExtensionDescriptor.size()};
}

void TraceToJson::Append(std::string packets) {
  impl_->Append(std::move(packets));
}

void TraceToJson::Write(const std::string& label, const Output& output) {
  impl_->Write(label, output);
}

}  // namespace perfetto::trace_processor
