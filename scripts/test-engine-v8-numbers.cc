// Time number to string conversions which hit, outgrow and overwhelm the number
// string caches. Uses only what the engine had before those caches grew in
// steps, so the same source measures older builds.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "include/libplatform/libplatform.h"
#include "include/v8.h"
#include "src/base/logging.h"
#include "src/execution/isolate-inl.h"
#include "src/heap/factory-inl.h"
#include "src/objects/number-string-cache-inl.h"

namespace {
namespace i = v8::internal;

constexpr int kSamples = 9;
constexpr int kBatches = 5;
constexpr int kBatchConversions = 200000;

struct Workload {
  const char *name;
  const char *kind;
  int count;   // Conversions per pass.
  int range;   // Distinct numbers they are taken from.
  bool random; // Drawn from the range, rather than walking it.
};

// At most 8192 integers and 4096 doubles are cached.
constexpr Workload kWorkloads[] = {
    {"small", "integer", 64, 64, false},
    {"small, one conflict", "integer", 129, 129, false},
    {"sequential 1000", "integer", 1000, 1000, false},
    {"sequential 8000", "integer", 8000, 8000, false},
    {"sequential 100000", "integer", 100000, 100000, false},
    {"random of 1000", "integer", 8000, 1000, true},
    {"random of 8000", "integer", 8000, 8000, true},
    {"random of 1000000", "integer", 8000, 1000000, true},
    {"small", "tenths", 64, 64, false},
    {"sequential 1000", "tenths", 1000, 1000, false},
    {"sequential 4000", "tenths", 4000, 4000, false},
    {"sequential 100000", "tenths", 100000, 100000, false},
    {"random of 1000", "tenths", 8000, 1000, true},
    {"random of 1000000", "tenths", 8000, 1000000, true},
    {"small", "roots", 64, 64, false},
    {"sequential 1000", "roots", 1000, 1000, false},
    {"random of 1000", "roots", 8000, 1000, true},
};

constexpr char kSource[] = R"(
  const kinds = {
    // Integers below 256 have strings in a separate table.
    integer: n => 256 + n,
    // Few digits, but long and regular binary fractions.
    tenths: n => n + (1 + n % 9) / 10,
    // Full precision and irregular fractions.
    roots: n => Math.sqrt(n * n + 2),
  };
  function numbers(kind, count, range, random) {
    const values = kind === 'integer' ? new Int32Array(count)
                                      : new Float64Array(count);
    let seed = 12345;
    for (let n = 0; n < count; ++n) {
      seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff;
      values[n] = kinds[kind](random ? (seed >>> 8) % range : n % range);
    }
    return values;
  }
  function convert(values, passes) {
    let length = 0;
    for (let pass = 0; pass < passes; ++pass)
      for (let n = 0; n < values.length; ++n) length += ('' + values[n]).length;
    return length;
  }
)";

struct Result {
  std::vector<double> first, repeated; // Nanoseconds per conversion.
  size_t cache_bytes = 0;
};

v8::Local<v8::String> Text(v8::Isolate *engine, const char *text) {
  return v8::String::NewFromUtf8(engine, text).ToLocalChecked();
}

double Convert(v8::Local<v8::Context> context, v8::Local<v8::Function> convert,
               v8::Local<v8::Value> values, int count, int passes) {
  auto *engine = v8::Isolate::GetCurrent();
  v8::HandleScope handles(engine);
  v8::Local<v8::Value> args[] = {values, v8::Integer::New(engine, passes)};
  const auto start = std::chrono::steady_clock::now();
  auto length = convert->Call(context, context->Global(), 2, args);
  const std::chrono::duration<double, std::nano> elapsed =
      std::chrono::steady_clock::now() - start;
  CHECK_GT(length.ToLocalChecked()->NumberValue(context).FromJust(), 0);
  return elapsed.count() / count / passes;
}

void Measure(v8::ArrayBuffer::Allocator *allocator, v8::Platform *platform,
             const Workload &workload, Result &result) {
  v8::Isolate::CreateParams params;
  params.array_buffer_allocator = allocator;
  v8::Isolate *engine = v8::Isolate::New(params);
  {
    v8::Isolate::Scope entered(engine);
    v8::HandleScope handles(engine);
    auto context = v8::Context::New(engine);
    v8::Context::Scope scope(context);
    v8::Script::Compile(context, Text(engine, kSource))
        .ToLocalChecked()
        ->Run(context)
        .ToLocalChecked();
    auto function = [&](const char *name) {
      return context->Global()
          ->Get(context, Text(engine, name))
          .ToLocalChecked()
          .As<v8::Function>();
    };
    v8::Local<v8::Value> args[] = {Text(engine, workload.kind),
                                   v8::Integer::New(engine, workload.count),
                                   v8::Integer::New(engine, workload.range),
                                   v8::Boolean::New(engine, workload.random)};
    auto values = function("numbers")
                      ->Call(context, context->Global(), 4, args)
                      .ToLocalChecked();
    auto convert = function("convert");
    const int count = workload.count;
    result.first.push_back(Convert(context, convert, values, count, 1));
    const int passes = std::max(1, kBatchConversions / count);
    // The first batch optimizes the loop.
    Convert(context, convert, values, count, passes);
    for (int batch = 0; batch < kBatches; ++batch)
      result.repeated.push_back(
          Convert(context, convert, values, count, passes));
    auto *factory = reinterpret_cast<i::Isolate *>(engine)->factory();
    result.cache_bytes =
        factory->smi_string_cache()->capacity() * 2 * i::kTaggedSize +
        factory->double_string_cache()->capacity() *
            (sizeof(double) + i::kTaggedSize);
  }
  v8::platform::NotifyIsolateShutdown(platform, engine);
  engine->Dispose();
}

double Quantile(std::vector<double> &samples, double fraction) {
  std::sort(samples.begin(), samples.end());
  return samples[static_cast<size_t>(fraction * (samples.size() - 1))];
}
} // namespace

int main(int argc, char **argv) {
  CHECK_EQ(argc, 3);
  CHECK(v8::V8::InitializeICU(argv[1]));
  v8::V8::InitializeExternalStartupDataFromFile(argv[2]);
  auto platform = v8::platform::NewDefaultPlatform();
  v8::V8::InitializePlatform(platform.get());
  v8::V8::Initialize();
  std::unique_ptr<v8::ArrayBuffer::Allocator> allocator(
      v8::ArrayBuffer::Allocator::NewDefaultAllocator());

  // Interleave the workloads, so slow phases of the machine spread over them.
  Result results[std::size(kWorkloads)];
  for (int sample = 0; sample < kSamples; ++sample)
    for (size_t n = 0; n < std::size(kWorkloads); ++n)
      Measure(allocator.get(), platform.get(), kWorkloads[n], results[n]);

  std::printf("Medians in ns per conversion, with the fastest tenth. First is\n"
              "one pass in a new isolate, before optimization.\n");
  std::printf("%-8s %-20s %16s %16s %8s\n", "kind", "numbers", "first",
              "repeated", "caches");
  for (size_t n = 0; n < std::size(kWorkloads); ++n) {
    Result &result = results[n];
    std::printf("%-8s %-20s %8.1f %7.1f %8.1f %7.1f %5zu KB\n",
                kWorkloads[n].kind, kWorkloads[n].name,
                Quantile(result.first, 0.5), Quantile(result.first, 0.1),
                Quantile(result.repeated, 0.5), Quantile(result.repeated, 0.1),
                result.cache_bytes / 1024);
  }
  v8::V8::Dispose();
  v8::V8::DisposePlatform();
}
