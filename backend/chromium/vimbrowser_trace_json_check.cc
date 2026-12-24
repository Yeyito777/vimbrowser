// Copyright 2026 The vimbrowser Authors. All rights reserved.

// Turns a recorded proto trace into JSON, either with the exporter that ships
// (new) or with trace_processor, whose output it has to match (old).
//
//   vimbrowser_trace_json_check old|new TRACE OUTPUT [LABEL]
//
// tests/trace_json_test.py runs both and compares the results. It prints how
// long this took and how much more memory it needed at once than the trace.
// Opt in with --root-pattern=//:vimbrowser_trace_json_check.
#if defined(__APPLE__)
#include <sys/resource.h>
#endif

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <ratio>
#include <string>
#include <utility>
#include <vector>

#include "third_party/perfetto/include/perfetto/base/status.h"
#include "third_party/perfetto/include/perfetto/ext/trace_processor/export_json.h"
#include "third_party/perfetto/include/perfetto/ext/trace_processor/trace_to_json.h"
#include "third_party/perfetto/include/perfetto/trace_processor/basic_types.h"
#include "third_party/perfetto/include/perfetto/trace_processor/trace_blob.h"
#include "third_party/perfetto/include/perfetto/trace_processor/trace_blob_view.h"
#include "third_party/perfetto/include/perfetto/trace_processor/trace_processor_storage.h"

namespace {

using perfetto::trace_processor::TraceBlob;
using perfetto::trace_processor::TraceBlobView;
using perfetto::trace_processor::TraceProcessorStorage;
using perfetto::trace_processor::TraceToJson;

// Pieces of whole packets, as the tracing service hands them over.
std::vector<std::string> ReadTrace(const char* path) {
  std::ifstream file(path, std::ios::binary);
  std::vector<std::string> chunks(1);
  std::string packet;
  while (file.get() == '\n') {  // Tag of Trace.packet.
    std::string size;
    do {
      size += static_cast<char>(file.get());
    } while (file && (size.back() & 0x80));
    size_t length = 0;
    for (size_t i = 0; i < size.size(); ++i) {
      length |= static_cast<size_t>(size[i] & 0x7f) << (7 * i);
    }
    packet.resize(length);
    if (!file.read(packet.data(), static_cast<std::streamsize>(length))) {
      break;
    }
    if (chunks.back().size() + length > 256 * 1024) {
      chunks.emplace_back();
    }
    chunks.back() += '\n' + size + packet;
  }
  return chunks;
}

class Writer : public perfetto::trace_processor::json::OutputWriter {
 public:
  explicit Writer(std::ofstream& file) : file_(file) {}
  perfetto::base::Status AppendString(const std::string& text) override {
    file_ << text;
    return perfetto::base::OkStatus();
  }

 private:
  std::ofstream& file_;
};

bool Report(const char* what, const perfetto::base::Status& status) {
  if (!status.ok()) {
    std::printf("%s: %s\n", what, status.c_message());
  }
  return status.ok();
}

void WriteOld(std::vector<std::string> chunks,
              const std::string& label,
              std::ofstream& file) {
  auto processor = TraceProcessorStorage::CreateInstance({});
  for (std::string& chunk : chunks) {
    Report("parse", processor->Parse(TraceBlobView(
                        TraceBlob::CopyFrom(chunk.data(), chunk.size()))));
    std::string().swap(chunk);
  }
  Report("end", processor->NotifyEndOfFile());
  Writer writer(file);
  perfetto::trace_processor::json::LabelFilterPredicate filter;
  if (!label.empty()) {
    filter = [&](const char* name) { return label == name; };
  }
  Report("export", perfetto::trace_processor::json::ExportJson(
                       processor.get(), &writer, nullptr, nullptr, filter));
}

void WriteNew(std::vector<std::string> chunks,
              const std::string& label,
              std::ofstream& file) {
  TraceToJson converter;
  for (std::string& chunk : chunks) {
    converter.Append(std::move(chunk));
  }
  converter.Write(label, [&](std::string json, bool) { file << json; });
}

// In KB.
long PeakMemory() {
#if defined(__APPLE__)
  rusage usage;
  getrusage(RUSAGE_SELF, &usage);
  return usage.ru_maxrss / 1024;
#else
  // Unlike ru_maxrss, this does not count the process that started this one.
  std::ifstream status("/proc/self/status");
  for (std::string line; std::getline(status, line);) {
    if (line.starts_with("VmHWM:")) {
      return std::stol(line.substr(6));
    }
  }
  return 0;
#endif
}

}  // namespace

int main(int argc, char** argv) {
  const std::vector<std::string> args(argv, argv + argc);
  if ((argc != 4 && argc != 5) || (args[1] != "old" && args[1] != "new")) {
    std::puts("vimbrowser_trace_json_check old|new TRACE OUTPUT [LABEL]");
    return 2;
  }
  std::vector<std::string> chunks = ReadTrace(args[2].c_str());
  std::ofstream file(args[3], std::ios::binary);
  const long memory = PeakMemory();
  const auto start = std::chrono::steady_clock::now();
  (args[1] == "old" ? WriteOld : WriteNew)(std::move(chunks),
                                           argc == 5 ? args[4] : "", file);
  file.close();
  std::printf("%s %.0f ms %ld KB\n", args[1].c_str(),
              std::chrono::duration<double, std::milli>(
                  std::chrono::steady_clock::now() - start)
                  .count(),
              PeakMemory() - memory);
  return file ? 0 : 1;
}
