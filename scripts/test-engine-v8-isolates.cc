// Exercise the state isolates share or create on demand: read-only strings and
// builtin Code objects per group, the Wasm code lookup cache per isolate, and
// the return address cache on stacks with more call sites than it has entries.
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "include/libplatform/libplatform.h"
#include "include/v8-profiler.h"
#include "include/v8.h"
#include "src/api/api-inl.h"
#include "src/codegen/compiler.h"
#include "src/codegen/cpu-features.h"
#include "src/deoptimizer/deoptimizer.h"
#include "src/execution/frames-inl.h"
#include "src/execution/isolate-inl.h"
#include "src/flags/flags.h"
#include "src/heap/factory-inl.h"
#include "src/heap/heap-inl.h"
#include "src/heap/heap-layout-inl.h"
#include "src/heap/read-only-heap.h"
#include "src/objects/code-inl.h"
#include "src/objects/feedback-vector-inl.h"
#include "src/objects/js-function-inl.h"
#include "src/objects/number-string-cache-inl.h"
#include "src/objects/shared-function-info-inl.h"
#include "src/objects/string-inl.h"
#include "src/snapshot/code-serializer.h"
#include "src/utils/version.h"

namespace {
namespace i = v8::internal;

v8::Platform *platform;
v8::ArrayBuffer::Allocator *allocator;

i::Isolate *Internal(v8::Isolate *engine) {
  return reinterpret_cast<i::Isolate *>(engine);
}

v8::Isolate *NewIsolate(const v8::StartupData *blob = nullptr) {
  v8::Isolate::CreateParams params;
  params.array_buffer_allocator = allocator;
  if (blob)
    params.snapshot_blob = blob;
  return v8::Isolate::New(params);
}

v8::Local<v8::Value> Eval(v8::Local<v8::Context> context,
                          const std::string &text) {
  auto *engine = v8::Isolate::GetCurrent();
  v8::TryCatch caught(engine);
  auto source = v8::String::NewFromUtf8(engine, text.c_str()).ToLocalChecked();
  v8::Local<v8::Script> script;
  v8::Local<v8::Value> result;
  if (!v8::Script::Compile(context, source).ToLocal(&script) ||
      !script->Run(context).ToLocal(&result)) {
    v8::String::Utf8Value message(engine, caught.Exception());
    std::fprintf(stderr, "Uncaught %s\n", *message);
    CHECK(false);
  }
  return result;
}

std::string EvalString(v8::Local<v8::Context> context,
                       const std::string &text) {
  v8::String::Utf8Value value(v8::Isolate::GetCurrent(), Eval(context, text));
  return *value;
}

void CheckText(const std::string &actual, const std::string &expected) {
  if (actual == expected)
    return;
  std::fprintf(stderr, "Expected %s, got %s\n", expected.c_str(),
               actual.c_str());
  CHECK(false);
}

void Dispose(v8::Isolate *engine) {
  v8::platform::NotifyIsolateShutdown(platform, engine);
  engine->Dispose();
}

i::Handle<i::JSFunction> Function(v8::Local<v8::Context> context,
                                  const std::string &name) {
  return i::Cast<i::JSFunction>(v8::Utils::OpenHandle(*Eval(context, name)));
}

void Install(v8::Local<v8::Context> context, const char *name,
             v8::FunctionCallback callback) {
  auto *engine = v8::Isolate::GetCurrent();
  auto key = v8::String::NewFromUtf8(engine, name).ToLocalChecked();
  auto fn = v8::Function::New(context, callback).ToLocalChecked();
  CHECK(context->Global()->Set(context, key, fn).FromJust());
}

void Collect(i::Isolate *isolate) {
  isolate->heap()->CollectGarbage(i::NEW_SPACE,
                                  i::GarbageCollectionReason::kTesting);
  isolate->heap()->CollectGarbage(i::OLD_SPACE,
                                  i::GarbageCollectionReason::kTesting);
}

void CollectCallback(const v8::FunctionCallbackInfo<v8::Value> &info) {
  Collect(Internal(info.GetIsolate()));
}

void DeoptCallback(const v8::FunctionCallbackInfo<v8::Value> &info) {
  i::Deoptimizer::DeoptimizeAll(Internal(info.GetIsolate()));
}

// Have calls from now on collect feedback and count towards optimization. The
// function has to have run before.
void Prepare(i::Isolate *isolate, i::Handle<i::JSFunction> fn) {
  i::IsCompiledScope compiled(fn->shared()->is_compiled_scope(isolate));
  CHECK(compiled.is_compiled());
  i::JSFunction::EnsureFeedbackVector(isolate, fn, &compiled);
}

void Optimize(i::Isolate *isolate, i::Handle<i::JSFunction> fn,
              i::CodeKind kind) {
  i::IsCompiledScope compiled(fn->shared()->is_compiled_scope(isolate));
  const bool ready = compiled.is_compiled() && fn->has_feedback_vector();
  const int calls =
      ready ? fn->feedback_vector()->invocation_count(v8::kRelaxedLoad) : -1;
  // The compiler declines functions which ran less often than this.
  if (calls >= i::v8_flags.minimum_invocations_before_optimization)
    i::Compiler::CompileOptimized(isolate, fn, i::ConcurrencyMode::kSynchronous,
                                  kind);
  const auto tier = fn->GetActiveTier(isolate);
  if (tier == kind)
    return;
  std::fprintf(stderr,
               "%s: wanted %s, got %s, compiled %d, feedback %d, calls %d, "
               "optimization disabled %d\n",
               fn->shared()->DebugNameCStr().get(), i::CodeKindToString(kind),
               tier ? i::CodeKindToString(*tier) : "nothing",
               compiled.is_compiled(), fn->has_feedback_vector(), calls,
               fn->shared()->optimization_disabled(kind));
  CHECK(false);
}

// Internalize a fresh copy of every string in the read-only heap. Each must
// resolve to the original, whichever isolate asks.
int CheckReadOnlyStrings(i::Isolate *isolate) {
  int count = 0;
  i::ReadOnlyHeapObjectIterator it(isolate->read_only_heap());
  for (auto object = it.Next(); !object.is_null(); object = it.Next()) {
    if (!i::IsInternalizedString(object))
      continue;
    i::HandleScope handles(isolate);
    i::Handle<i::String> string(i::Cast<i::String>(object), isolate);
    std::vector<uint8_t> narrow;
    std::vector<uint16_t> wide;
    bool one_byte;
    {
      i::DisallowGarbageCollection no_gc;
      auto content = string->GetFlatContent(no_gc);
      one_byte = content.IsOneByte();
      if (one_byte) {
        auto chars = content.ToOneByteVector();
        narrow.assign(chars.begin(), chars.end());
      } else {
        auto chars = content.ToUC16Vector();
        wide.assign(chars.begin(), chars.end());
      }
    }
    auto *factory = isolate->factory();
    i::DirectHandle<i::String> found =
        one_byte
            ? factory->InternalizeString(
                  v8::base::Vector<const uint8_t>(narrow.data(), narrow.size()))
            : factory->InternalizeString(v8::base::Vector<const v8::base::uc16>(
                  wide.data(), wide.size()));
    CHECK_EQ(found->ptr(), string->ptr());
    ++count;
  }
  CHECK_GT(count, 500);
  return count;
}

void CheckBuiltins(i::Isolate *isolate) {
  for (int index = 0; index < i::Builtins::kBuiltinCount; ++index) {
    const auto builtin = i::Builtins::FromInt(index);
    auto code = isolate->builtins()->code(builtin);
    CHECK(i::HeapLayout::InReadOnlySpace(code));
    CHECK(code->builtin_id() == builtin);
    CHECK_EQ(code->ptr(), isolate->builtin_table()[index]);
    if (i::Builtins::IsTier0(builtin))
      CHECK_EQ(code->ptr(), isolate->builtin_tier0_table()[index]);
  }
}

// Strings which are not in the snapshot stay with their isolate. Lookups by a
// computed name also go through the generated code's string table call.
void CheckIsolate(v8::Isolate *engine, const std::string &id) {
  v8::HandleScope handles(engine);
  auto context = v8::Context::New(engine);
  v8::Context::Scope scope(context);
  auto *isolate = Internal(engine);
  CheckReadOnlyStrings(isolate);
  CheckBuiltins(isolate);
  auto own = isolate->factory()->InternalizeUtf8String(("only-" + id).c_str());
  CHECK(!i::HeapLayout::InReadOnlySpace(*own));
  Collect(isolate);
  CHECK_EQ(
      own->ptr(),
      isolate->factory()->InternalizeUtf8String(("only-" + id).c_str())->ptr());
  CheckText(EvalString(context, R"((() => {
      const join = (...parts) => parts.join('');
      const object = {prototype: 1, ['only-)" +
                                    id + R"(']: 2};
      let left = 'hasOwn', right = 'Property';
      return [object[join('proto', 'type')], object[join('only-', ')" +
                                    id + R"(')],
              typeof object[left + right], object[join('miss', 'ing')],
              [3, 1, 2].sort().map(x => x * 2), 'aXbX'.replace(/X/g, '-')]
          .join('|');
    })())"),
            "1|2|function||2,4,6|a-b-");
}

// Create the first isolates of the group at the same time, dispose them out of
// order, and use the remaining ones after each disposal.
void TestSharing() {
  constexpr int kThreads = 4;
  constexpr int kDisposeOrder[kThreads] = {2, 0, 3, 1};
  // std::latch and atomic waits need atomic.cpp, which our libc++ leaves out.
  std::mutex mutex;
  std::condition_variable changed;
  int ready = 0;
  int disposed = 0;
  i::Address *tables[kThreads] = {};
  i::IsolateGroup *groups[kThreads] = {};
  std::vector<std::thread> threads;
  for (int id = 0; id < kThreads; ++id) {
    threads.emplace_back([&, id]() {
      auto *engine = NewIsolate();
      {
        v8::Isolate::Scope entered(engine);
        CheckIsolate(engine, std::to_string(id));
        {
          std::unique_lock<std::mutex> lock(mutex);
          tables[id] = Internal(engine)->builtin_table();
          groups[id] = Internal(engine)->isolate_group();
          ++ready;
          changed.notify_all();
          while (ready != kThreads)
            changed.wait(lock);
        }
        for (int peer = 0; peer < kThreads; ++peer)
          CHECK_EQ(groups[id] == groups[peer], tables[id] == tables[peer]);
        int turn = 0;
        while (kDisposeOrder[turn] != id) {
          {
            std::unique_lock<std::mutex> lock(mutex);
            while (disposed <= turn)
              changed.wait(lock);
          }
          ++turn;
          CheckIsolate(engine, std::to_string(id));
        }
        // Later disposals must not have overtaken this one.
        std::lock_guard<std::mutex> lock(mutex);
        CHECK_EQ(disposed, turn);
      }
      Dispose(engine);
      std::lock_guard<std::mutex> lock(mutex);
      ++disposed;
      changed.notify_all();
    });
  }
  for (auto &thread : threads)
    thread.join();
  // The last one took the shared tables with it. Build them again.
  for (int round = 0; round < 2; ++round) {
    auto *engine = NewIsolate();
    {
      v8::Isolate::Scope entered(engine);
      CheckIsolate(engine, "again");
    }
    Dispose(engine);
  }
  std::printf("Shared strings and builtins survive %d isolates\n",
              kThreads + 2);
}

// Isolates which write a snapshot keep private tables. Those reading it back
// share theirs. No other isolate is alive, as in the snapshot generators.
void TestSnapshot() {
  v8::StartupData blob;
  {
    v8::Isolate::CreateParams params;
    params.array_buffer_allocator = allocator;
    v8::SnapshotCreator creator(params);
    auto *engine = creator.GetIsolate();
    CHECK(Internal(engine)->serializer_enabled());
    {
      v8::HandleScope handles(engine);
      auto context = v8::Context::New(engine);
      v8::Context::Scope scope(context);
      CheckReadOnlyStrings(Internal(engine));
      CheckBuiltins(Internal(engine));
      Eval(context, "globalThis.saved = {vbSnapshotKey: [1, 2, 3]};"
                    "globalThis.sum = () => saved.vbSnapshotKey.reduce("
                    "(a, b) => a + b, 0); sum()");
      creator.SetDefaultContext(context);
    }
    blob = creator.CreateBlob(v8::SnapshotCreator::FunctionCodeHandling::kKeep);
  }
  CHECK_GT(blob.raw_size, 0);
  v8::Isolate *engines[] = {NewIsolate(&blob), NewIsolate(&blob)};
  CHECK_EQ(Internal(engines[0])->isolate_group() ==
               Internal(engines[1])->isolate_group(),
           Internal(engines[0])->builtin_table() ==
               Internal(engines[1])->builtin_table());
  for (auto *engine : engines) {
    {
      v8::Isolate::Scope entered(engine);
      CheckIsolate(engine, "snapshot");
      v8::HandleScope handles(engine);
      auto context = v8::Context::New(engine);
      v8::Context::Scope scope(context);
      CheckText(EvalString(context, "sum() + saved['vbSnapshot' + 'Key'].length"
                                    " + Object.keys(saved)[0]"),
                "9vbSnapshotKey");
    }
    Dispose(engine);
  }
  delete[] blob.data;
  std::printf("Read back a %d byte snapshot\n", blob.raw_size);
}

void AnswerCallback(const v8::FunctionCallbackInfo<v8::Value> &info) {
  info.GetReturnValue().Set(42);
}

// Blink attaches its Window templates and contexts to the snapshot. Isolates
// for workers leave these out, next to others of the group which use them.
void TestSnapshotData() {
  constexpr int kMethods = 400;
  const intptr_t references[] = {reinterpret_cast<intptr_t>(AnswerCallback), 0};
  v8::Isolate::CreateParams params;
  params.array_buffer_allocator = allocator;
  params.external_references = references;
  v8::StartupData blob;
  size_t data_index, context_index;
  {
    v8::SnapshotCreator creator(params);
    auto *engine = creator.GetIsolate();
    {
      v8::HandleScope handles(engine);
      auto context = v8::Context::New(engine);
      {
        v8::Context::Scope scope(context);
        Eval(context, "globalThis.kept = {vbDefaultKey: 'default'}");
      }
      creator.SetDefaultContext(context);
      auto interface = v8::FunctionTemplate::New(engine);
      for (int index = 0; index < kMethods; ++index)
        interface->PrototypeTemplate()->Set(
            engine, ("vbMethod" + std::to_string(index)).c_str(),
            v8::FunctionTemplate::New(engine, AnswerCallback));
      auto extra = v8::Context::New(engine);
      {
        v8::Context::Scope scope(extra);
        auto name = v8::String::NewFromUtf8Literal(engine, "Interface");
        CHECK(extra->Global()
                  ->Set(extra, name,
                        interface->GetFunction(extra).ToLocalChecked())
                  .FromJust());
        Eval(extra, "globalThis.kept = {vbExtraKey: 'extra'}");
      }
      context_index = creator.AddContext(extra);
      data_index = creator.AddData(interface);
    }
    blob =
        creator.CreateBlob(v8::SnapshotCreator::FunctionCodeHandling::kClear);
  }
  CHECK_GT(blob.raw_size, 0);
  params.snapshot_blob = &blob;
  const bool default_only[] = {false, true, true, false};
  std::vector<v8::Isolate *> engines;
  size_t sizes[2] = {};
  for (bool only : default_only) {
    params.default_context_only = only;
    engines.push_back(v8::Isolate::New(params));
    sizes[only] = Internal(engines.back())->heap()->SizeOfObjects();
  }
  // Every method has a template of 64 bytes.
  CHECK_LT(sizes[true] + kMethods * 64, sizes[false]);
  for (size_t index = 0; index < engines.size(); ++index) {
    auto *engine = engines[index];
    const bool only = default_only[index];
    {
      v8::Isolate::Scope entered(engine);
      Collect(Internal(engine));
      CheckIsolate(engine, "snapshot data");
      v8::HandleScope handles(engine);
      v8::Local<v8::FunctionTemplate> interface;
      CHECK_EQ(engine->GetDataFromSnapshotOnce<v8::FunctionTemplate>(data_index)
                   .ToLocal(&interface),
               !only);
      v8::Local<v8::Context> extra;
      CHECK_EQ(v8::Context::FromSnapshot(engine, context_index).ToLocal(&extra),
               !only);
      if (!only) {
        v8::Context::Scope scope(extra);
        Collect(Internal(engine));
        CHECK(interface->HasInstance(Eval(extra, "new Interface()")));
        CheckText(EvalString(extra, "kept.vbExtraKey + new Interface()"
                                    ".vbMethod399()"),
                  "extra42");
      }
      auto context = v8::Context::New(engine);
      v8::Context::Scope scope(context);
      Collect(Internal(engine));
      CheckText(EvalString(context, "kept['vbDefault' + 'Key'] + "
                                    "typeof Interface"),
                "defaultundefined");
    }
    Dispose(engine);
  }
  delete[] blob.data;
  std::printf("Left %zu bytes of snapshot data out of default contexts\n",
              sizes[false] - sizes[true]);
}

// InnerPointerToCodeCache::kInnerPointerToCodeCacheSize is private.
constexpr size_t kReturnAddressCacheSize = 256;
constexpr int kDepth = 400;
bool probing;
int probes;

struct Stack {
  int frames = 0;
  int optimized = 0;
  std::set<i::Address> pcs;
};

Stack Walk(i::Isolate *isolate) {
  Stack stack;
  for (i::StackFrameIterator it(isolate); !it.done(); it.Advance()) {
    ++stack.frames;
    if (it.frame()->is_optimized_js()) {
      ++stack.optimized;
      stack.pcs.insert(it.frame()->pc());
    }
  }
  return stack;
}

void ProbeCallback(const v8::FunctionCallbackInfo<v8::Value> &info) {
  if (!probing)
    return;
  auto *engine = info.GetIsolate();
  auto *isolate = Internal(engine);
  // The first walk fills the cache and evicts from it, the second one mixes
  // hits and misses. The collections move objects the frames refer to, and
  // compact the code space where the stack allows it.
  const Stack before = Walk(isolate);
  if (before.optimized < kDepth) {
    int listed = 0;
    for (i::StackFrameIterator it(isolate); !it.done() && listed < 10;
         it.Advance()) {
      if (!it.frame()->is_javascript() || it.frame()->is_optimized_js())
        continue;
      auto fn = i::JavaScriptFrame::cast(it.frame())->function();
      std::fprintf(stderr, "%s has an unoptimized frame of type %d\n",
                   fn->shared()->DebugNameCStr().get(),
                   static_cast<int>(it.frame()->type()));
      ++listed;
    }
  }
  CHECK_GE(before.optimized, kDepth);
  CHECK_GT(before.pcs.size(), kReturnAddressCacheSize);
  for (int round = 0; round < 3; ++round) {
    const Stack after = Walk(isolate);
    CHECK_EQ(after.frames, before.frames);
    CHECK_EQ(after.optimized, before.optimized);
    CHECK_EQ(after.pcs.size(), before.pcs.size());
    auto trace = v8::StackTrace::CurrentStackTrace(engine, 2 * kDepth);
    CHECK_GT(trace->GetFrameCount(), kDepth);
    for (int depth = 0; depth <= kDepth; ++depth) {
      v8::String::Utf8Value name(
          engine, trace->GetFrame(engine, depth)->GetFunctionName());
      CheckText(*name, "f" + std::to_string(kDepth - depth));
    }
    Collect(isolate);
  }
  ++probes;
}

void TestDeepStack(v8::Isolate *engine) {
  v8::HandleScope handles(engine);
  auto context = v8::Context::New(engine);
  v8::Context::Scope scope(context);
  auto *isolate = Internal(engine);
  Install(context, "probe", ProbeCallback);
  std::string source;
  for (int index = 0; index < kDepth; ++index) {
    const auto name = std::to_string(index), next = std::to_string(index + 1);
    source += "function f" + name + "(x) { const kept = [x + " + name +
              "]; const rest = f" + next + "(x); return rest + kept[0]; }\n";
  }
  source +=
      "function f" + std::to_string(kDepth) + "(x) { probe(); return x; }";
  Eval(context, source);
  Eval(context, "f0(1)");
  for (int index = 0; index < kDepth; ++index) {
    i::HandleScope inner(isolate);
    Prepare(isolate, Function(context, "f" + std::to_string(index)));
  }
  Eval(context, "for (let i = 0; i < 4; ++i) f0(1);");
  // Every function keeps a frame and a call site of its own.
  i::v8_flags.maglev_inlining = false;
  i::v8_flags.turbo_inlining = false;
  for (int index = 0; index < kDepth; ++index) {
    i::HandleScope inner(isolate);
    Optimize(isolate, Function(context, "f" + std::to_string(index)),
             index % 2 ? i::CodeKind::MAGLEV : i::CodeKind::TURBOFAN_JS);
  }
  i::v8_flags.maglev_inlining = true;
  i::v8_flags.turbo_inlining = true;
  probing = true;
  const int expected = kDepth + kDepth * (kDepth - 1) / 2 + 1;
  CheckText(EvalString(context, "f0(1)"), std::to_string(expected));
  probing = false;
  CHECK_EQ(probes, 1);
  std::printf("Walked and collected under %d optimized functions\n", kDepth);
}

// Run a check of what the number string caches hold. Major GCs clear them, so a
// failing check runs again if there was one meanwhile. It must not cause any.
template <typename Check> void CheckCached(i::Isolate *isolate, Check check) {
  while (true) {
    const int collections = isolate->heap()->ms_count();
    if (check())
      return;
    CHECK_NE(collections, isolate->heap()->ms_count());
  }
}

// The number to string caches grow in steps, keeping their entries, and only
// once numbers replace each other often.
void TestNumberStrings(v8::Isolate *engine) {
  v8::HandleScope handles(engine);
  auto context = v8::Context::New(engine);
  v8::Context::Scope scope(context);
  auto *isolate = Internal(engine);
  auto smis = [&]() {
    return isolate->factory()->smi_string_cache()->capacity();
  };
  auto doubles = [&]() {
    return isolate->factory()->double_string_cache()->capacity();
  };
  Eval(context, R"(
    function digits(n) {
      let text = '';
      for (; n > 0; n = (n - n % 10) / 10) text = '0123456789'[n % 10] + text;
      return text;
    }
    function check(from, to) {
      for (let n = from; n < to; ++n)
        if ('' + n !== digits(n)) throw new Error('integer ' + digits(n));
    }
    function checkDoubles(count) {
      for (let n = 1; n <= count; ++n) {
        if (Number('' + n / 7) !== n / 7) throw new Error('double');
        if ('' + (n + 0.5) !== digits(n) + '.5') throw new Error('half');
      }
    }
  )");
  // Start from empty caches.
  isolate->heap()->CollectGarbage(i::OLD_SPACE,
                                  i::GarbageCollectionReason::kTesting);
  const uint32_t initial = i::SmiStringCache::kInitialSize;
  CHECK_EQ(smis(), initial);
  Eval(context, "check(300, 301); check(428, 429); check(300, 301)");
  CHECK_EQ(smis(), initial);
  Eval(context, "check(256, 1200)");
  CHECK_GT(smis(), initial);
  CHECK_LT(smis(), i::SmiStringCache::FullCapacity());
  // The copied entries refer to strings in the young generation.
  isolate->heap()->CollectGarbage(i::NEW_SPACE,
                                  i::GarbageCollectionReason::kTesting);
  Eval(context, "check(256, 1200)");
  CheckCached(isolate, [&]() {
    Eval(context, "check(256, 20000); check(256, 20000)");
    return smis() == i::SmiStringCache::FullCapacity();
  });
  CheckCached(isolate, [&]() {
    Eval(context, "checkDoubles(3000)");
    return doubles() == i::DoubleStringCache::FullCapacity();
  });
  isolate->heap()->CollectGarbage(i::NEW_SPACE,
                                  i::GarbageCollectionReason::kTesting);
  Eval(context, "checkDoubles(3000)");
  Collect(isolate);
  Eval(context, "check(256, 20000); checkDoubles(3000)");
  auto *factory = isolate->factory();
  // Short decimals have regular binary fractions, but spread over the cache.
  Collect(isolate);
  CheckCached(isolate, [&]() {
    for (int n = 0; n < 1000; ++n)
      CHECK(!factory->DoubleToString(n + 0.1, true).is_null());
    return factory->double_string_cache()->GetUsedEntriesCount() > 800;
  });
  // The builtin finds what the runtime cached. It would make a new string for a
  // number it doesn't find.
  Eval(context, "const text = n => '' + n; text(1.5)");
  CheckCached(isolate, [&]() {
    auto cached = factory->DoubleToString(2.7, true);
    return *cached == *v8::Utils::OpenHandle(*Eval(context, "text(2.7)"));
  });
  std::printf("Number strings survive growing their caches\n");
}

// Array.prototype.join and optimized code convert integers with builtins of
// their own, which have to grow the cache as well.
void TestNumberStringBuiltins() {
  const struct {
    const char *name;
    const char *prepare;
    const char *run;
  } cases[] = {
      {"join", "const values = Array.from({length: 20000}, (_, n) => n + 256);",
       "if (values.join('').length !== 89512) throw new Error('join');"},
      {"optimized",
       "function convert(from, to) {"
       "  let length = 0;"
       "  for (let n = from; n < to; ++n) length += ('' + n).length;"
       "  return length;"
       "}"
       "convert(300, 310);",
       "if (convert(256, 20256) !== 89512) throw new Error('convert');"},
  };
  for (const auto &test : cases) {
    v8::Isolate *engine = NewIsolate();
    {
      v8::Isolate::Scope entered(engine);
      v8::HandleScope handles(engine);
      auto context = v8::Context::New(engine);
      v8::Context::Scope scope(context);
      auto *isolate = Internal(engine);
      Eval(context, test.prepare);
      if (std::string(test.name) == "optimized") {
        auto fn = Function(context, "convert");
        Prepare(isolate, fn);
        for (int n = 0; n < 3; ++n)
          Eval(context, "convert(300, 310)");
        Optimize(isolate, fn, i::CodeKind::MAGLEV);
      }
      auto capacity = [&]() {
        return isolate->factory()->smi_string_cache()->capacity();
      };
      CHECK_EQ(capacity(), i::SmiStringCache::kInitialSize);
      CheckCached(isolate, [&]() {
        Eval(context, test.run);
        return capacity() == i::SmiStringCache::FullCapacity();
      });
    }
    Dispose(engine);
  }
  std::printf("Builtins and optimized code grow the integer cache\n");
}

// Imports e.f(i32) -> i32 and exports g(x) = f(x) + 1.
constexpr char kWasm[] = R"(
  const wasmBytes = new Uint8Array([
    0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00,
    0x01, 0x06, 0x01, 0x60, 0x01, 0x7f, 0x01, 0x7f,
    0x02, 0x07, 0x01, 0x01, 0x65, 0x01, 0x66, 0x00, 0x00,
    0x03, 0x02, 0x01, 0x00,
    0x07, 0x05, 0x01, 0x01, 0x67, 0x00, 0x01,
    0x0a, 0x0b, 0x01, 0x09, 0x00, 0x20, 0x00, 0x10, 0x00, 0x41, 0x01, 0x6a,
    0x0b]);
  const instantiate = f => new WebAssembly.Instance(
      new WebAssembly.Module(wasmBytes), {e: {f}}).exports.g;
)";

void TestWasm(v8::Isolate *engine) {
  v8::HandleScope handles(engine);
  auto context = v8::Context::New(engine);
  v8::Context::Scope scope(context);
  auto *isolate = Internal(engine);
  Install(context, "collect", CollectCallback);
  Install(context, "deopt", DeoptCallback);
  // Neither collections nor stack walks need the cache without Wasm code.
  Eval(context, "(function plain() { collect(); return new Error().stack })()");
  CHECK_NULL(isolate->wasm_code_look_up_cache());
  Eval(context, kWasm);
  Eval(context, R"(
    let mode = 'plain';
    function imported(x) {
      switch (mode) {
        case 'throw': throw new RangeError('import' + x);
        case 'collect': collect(); break;
        case 'deopt': collect(); deopt(); break;
        case 'deep':
        case 'deep-throw':
          if (x > 0) return through(x - 1);
          collect();
          if (mode === 'deep-throw') throw new RangeError('bottom');
          break;
      }
      return x * 2;
    }
    const g = instantiate(imported);
    function through(x) { return g(x); }
    function outer(x) {
      const kept = {value: x + 0.5};
      try {
        return g(x) + kept.value;
      } catch (error) {
        return error.message + '/' + kept.value;
      }
    }
  )");
  CHECK_NOT_NULL(isolate->wasm_code_look_up_cache());
  struct Case {
    const char *mode;
    int argument;
    const char *expected;
  };
  // At the bottom of the deep calls g returns 0 * 2 + 1. Every level adds 1.
  constexpr Case kCases[] = {
      {"plain", 7, "22.5"},        {"collect", 7, "22.5"},
      {"throw", 7, "import7/7.5"}, {"deopt", 7, "22.5"},
      {"deep", 100, "201.5"},      {"deep-throw", 100, "bottom/100.5"},
      {"plain", 7, "22.5"},
  };
  // The functions only run optimized below, which does not keep their bytecode
  // from aging while the cases collect.
  isolate->set_disable_bytecode_flushing(true);
  Eval(context, "outer(1)");
  Eval(context, "through(1)");
  Prepare(isolate, Function(context, "outer"));
  Prepare(isolate, Function(context, "through"));
  Eval(context, "for (let i = 0; i < 32; ++i) { outer(i); through(i); }"
                "mode = 'throw'; outer(1); mode = 'plain'");
  for (auto kind : {i::CodeKind::MAGLEV, i::CodeKind::TURBOFAN_JS}) {
    for (const auto &test : kCases) {
      i::HandleScope inner(isolate);
      auto fn = Function(context, "outer");
      Optimize(isolate, fn, kind);
      Optimize(isolate, Function(context, "through"), kind);
      i::Handle<i::Code> code(fn->code(isolate), isolate);
      const std::string mode = test.mode;
      CheckText(EvalString(context, "mode = '" + mode + "'; outer(" +
                                        std::to_string(test.argument) + ")"),
                test.expected);
      if (mode == "deopt")
        CHECK(code->marked_for_deoptimization());
      Eval(context, "mode = 'plain'");
    }
  }
  isolate->set_disable_bytecode_flushing(false);
  std::printf("Wasm calls throw, collect and deoptimize through JS\n");
}

void FindNodes(const v8::CpuProfileNode *node, bool *js, bool *wasm) {
  const std::string name = node->GetFunctionNameStr();
  *js |= name == "profiledKernel";
  *wasm |= name.starts_with("wasm-function");
  for (int index = 0; index < node->GetChildrenCount(); ++index)
    FindNodes(node->GetChild(index), js, wasm);
}

// Sample from before the first Wasm code of an isolate exists, so that signals
// arrive while its lookup cache is created.
void TestProfiler() {
  bool js = false, wasm = false;
  int runs = 0, samples = 0;
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(30);
  for (; runs < 5 || !js || !wasm; ++runs) {
    CHECK(std::chrono::steady_clock::now() < deadline);
    auto *engine = NewIsolate();
    {
      v8::Isolate::Scope entered(engine);
      v8::HandleScope handles(engine);
      auto context = v8::Context::New(engine);
      v8::Context::Scope scope(context);
      Install(context, "collect", CollectCallback);
      CHECK_NULL(Internal(engine)->wasm_code_look_up_cache());
      auto *profiler = v8::CpuProfiler::New(engine);
      profiler->SetSamplingInterval(100);
      auto title = v8::String::NewFromUtf8Literal(engine, "isolates");
      CHECK(profiler->StartProfiling(title, true) ==
            v8::CpuProfilingStatus::kStarted);
      Eval(context, kWasm);
      Eval(context, R"(
        function profiledKernel(x) {
          let total = 0;
          for (let i = 0; i < 2000; ++i) total = (total + i * x) | 0;
          return total;
        }
        const profiled = instantiate(profiledKernel);
        function drive(milliseconds) {
          const end = Date.now() + milliseconds;
          for (let round = 0; Date.now() < end; ++round) {
            for (let i = 0; i < 50; ++i) profiled(i);
            if (round % 32 === 0) collect();
          }
        }
        drive(50);
      )");
      // Wasm code reports its name to the profiler from a task.
      while (v8::platform::PumpMessageLoop(platform, engine)) {
      }
      Eval(context, "drive(150)");
      auto *profile = profiler->StopProfiling(title);
      CHECK_NOT_NULL(profile);
      samples += profile->GetSamplesCount();
      FindNodes(profile->GetTopDownRoot(), &js, &wasm);
      profile->Delete();
      profiler->Dispose();
      CHECK_NOT_NULL(Internal(engine)->wasm_code_look_up_cache());
    }
    Dispose(engine);
  }
  std::printf("Profiled JS and Wasm in %d isolates, %d samples\n", runs,
              samples);
}
} // namespace

// A code cache on disk outlives an update of the browser. One written by
// another build of the same V8 version names builtins and runtime functions by
// other indices, so it has to be refused like one of another version.
bool CacheAccepted(std::vector<uint8_t> *cache, bool other_build) {
  auto *engine = NewIsolate();
  bool accepted = false;
  {
    v8::Isolate::Scope entered(engine);
    v8::HandleScope handles(engine);
    auto context = v8::Context::New(engine);
    v8::Context::Scope scope(context);
    auto text = v8::String::NewFromUtf8Literal(
        engine, "(function (x) { return [x].map(y => y + 1)[0]; })(41)");
    const bool create = cache->empty();
    if (other_build) {
      const uint32_t version = i::Version::Hash();
      CHECK_NE(version, i::SerializedData::BuildHash());
      std::memcpy(cache->data() + i::SerializedCodeData::kVersionHashOffset,
                  &version, sizeof(version));
    }
    v8::ScriptCompiler::Source source(
        text, create ? nullptr
                     : new v8::ScriptCompiler::CachedData(
                           cache->data(), static_cast<int>(cache->size())));
    auto script =
        v8::ScriptCompiler::CompileUnboundScript(
            engine, &source,
            create ? v8::ScriptCompiler::kNoCompileOptions
                   : v8::ScriptCompiler::kConsumeCodeCache)
            .ToLocalChecked();
    auto result = script->BindToCurrentContext()
                      ->Run(context)
                      .ToLocalChecked()
                      ->Int32Value(context)
                      .FromJust();
    CHECK_EQ(result, 42);
    if (create) {
      std::unique_ptr<v8::ScriptCompiler::CachedData> data(
          v8::ScriptCompiler::CreateCodeCache(script));
      cache->assign(data->data, data->data + data->length);
    } else {
      accepted = !source.GetCachedData()->rejected;
    }
  }
  Dispose(engine);
  return accepted;
}

void TestCodeCacheBuild() {
  std::vector<uint8_t> cache;
  CacheAccepted(&cache, false);
  CHECK(CacheAccepted(&cache, false));
  CHECK(!CacheAccepted(&cache, true));
  std::printf("A code cache of another build is refused\n");
}

int main(int argc, char **argv) {
  CHECK_EQ(argc, 3);
  // Keep the progress of a run which aborts.
  std::setvbuf(stdout, nullptr, _IOLBF, BUFSIZ);
  // TestDeepStack turns inlining off for its own functions only.
  i::v8_flags.freeze_flags_after_init = false;
  i::v8_flags.compact_on_every_full_gc = true;
  i::CpuFeatures::Probe(true);
  CHECK(v8::V8::InitializeICU(argv[1]));
  v8::V8::InitializeExternalStartupDataFromFile(argv[2]);
  auto owned_platform = v8::platform::NewDefaultPlatform();
  platform = owned_platform.get();
  v8::V8::InitializePlatform(platform);
  CHECK(v8::V8::Initialize());
  std::unique_ptr<v8::ArrayBuffer::Allocator> owned_allocator(
      v8::ArrayBuffer::Allocator::NewDefaultAllocator());
  allocator = owned_allocator.get();
  TestSnapshot();
  TestSnapshotData();
  TestSharing();
  // Keep an isolate without Wasm alive next to one with it.
  auto *plain = NewIsolate();
  auto *engine = NewIsolate();
  {
    v8::Isolate::Scope entered(engine);
    TestNumberStrings(engine);
    TestDeepStack(engine);
    TestWasm(engine);
  }
  {
    v8::Isolate::Scope entered(plain);
    CheckIsolate(plain, "plain");
    CHECK_NULL(Internal(plain)->wasm_code_look_up_cache());
  }
  Dispose(engine);
  {
    v8::Isolate::Scope entered(plain);
    CheckIsolate(plain, "plain");
  }
  Dispose(plain);
  TestNumberStringBuiltins();
  TestProfiler();
  TestCodeCacheBuild();
  v8::V8::Dispose();
  v8::V8::DisposePlatform();
}
