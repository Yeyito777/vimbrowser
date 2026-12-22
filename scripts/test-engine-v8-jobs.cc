// Compile the same function through both Maglev job lifetimes. Force GC with
// the worker stopped, after graph teardown and before foreground installation.
#include <cstdio>
#include <cstring>
#include <memory>
#include <thread>

#include "include/libplatform/libplatform.h"
#include "include/v8.h"
#include "src/api/api-inl.h"
#include "src/codegen/cpu-features.h"
#include "src/codegen/reloc-info-inl.h"
#include "src/execution/isolate.h"
#include "src/execution/local-isolate-inl.h"
#include "src/flags/flags.h"
#include "src/heap/parked-scope.h"
#include "src/logging/counters.h"
#include "src/maglev/maglev-concurrent-dispatcher.h"
#include "src/objects/code-inl.h"
#include "src/objects/deoptimization-data-inl.h"
#include "src/objects/js-function-inl.h"

namespace {
namespace i = v8::internal;
using Job = i::maglev::MaglevCompilationJob;

v8::Local<v8::Value> Eval(v8::Local<v8::Context> context, const char *text) {
  auto source =
      v8::String::NewFromUtf8(v8::Isolate::GetCurrent(), text).ToLocalChecked();
  return v8::Script::Compile(context, source)
      .ToLocalChecked()
      ->Run(context)
      .ToLocalChecked();
}

std::unique_ptr<Job> Execute(i::Isolate *isolate, i::Handle<i::JSFunction> fn,
                             bool background) {
  auto job = Job::New(isolate, fn, i::BytecodeOffset::None());
  CHECK_EQ(job->PrepareJob(isolate), Job::SUCCEEDED);
  if (background) {
    isolate->main_thread_local_isolate()->ExecuteMainThreadWhileParked([&]() {
      std::thread worker([&]() {
        i::LocalIsolate local(isolate, i::ThreadKind::kBackground);
        CHECK_EQ(job->ExecuteJob(local.runtime_call_stats(), &local),
                 Job::SUCCEEDED);
      });
      worker.join();
    });
  } else {
    CHECK_EQ(job->ExecuteJob(isolate->counters()->runtime_call_stats(),
                             isolate->main_thread_local_isolate()),
             Job::SUCCEEDED);
  }
  return job;
}

void Test(v8::Isolate *engine) {
  v8::Isolate::Scope entered(engine);
  v8::HandleScope handles(engine);
  auto context = v8::Context::New(engine);
  v8::Context::Scope scope(context);
  auto *isolate = reinterpret_cast<i::Isolate *>(engine);
  CHECK(!isolate->NeedsDetailedOptimizedCodeLineInfo());
  CHECK(i::v8_flags.maglev_build_code_on_background);
  auto object = Eval(context, R"(
    const proto = {x: 9};
    const target = Object.create(proto);
    target.y = 3;
    function kernel(obj, n) {
      let total = 0;
      for (let i = 0; i < n; ++i) total += obj.x * obj.y + i;
      return total;
    }
    for (let i = 0; i < 32; ++i) kernel(target, 4);
    kernel;
  )");
  auto fn = i::Cast<i::JSFunction>(v8::Utils::OpenHandle(*object));
  auto local = Execute(isolate, fn, false);
  auto worker = Execute(isolate, fn, true);
  // Run another compilation before collecting so freed graph segments can
  // be reused while both results are still pending.
  auto extra = Execute(isolate, fn, true);
  extra->DisposeOnMainThread(isolate);
  extra.reset();
  engine->LowMemoryNotification();
  CHECK_EQ(local->FinalizeJob(isolate), Job::SUCCEEDED);
  CHECK_EQ(worker->FinalizeJob(isolate), Job::SUCCEEDED);
  {
    i::DisallowGarbageCollection no_gc;
    auto a = local->code().ToHandleChecked(),
         b = worker->code().ToHandleChecked();
    CHECK_EQ(a->kind(), i::CodeKind::MAGLEV);
    CHECK_EQ(b->kind(), a->kind());
    CHECK_EQ(a->instruction_size(), b->instruction_size());
    CHECK_EQ(a->body_size(), b->body_size());
    CHECK_EQ(a->relocation_size(), b->relocation_size());
    CHECK_EQ(0, std::memcmp(a->relocation_start(), b->relocation_start(),
                            a->relocation_size()));
    // Compare every instruction and metadata byte. The x64 near-call
    // displacements differ by construction. Compare their resolved targets.
    const auto *left = reinterpret_cast<const uint8_t *>(a->body_start());
    const auto *right = reinterpret_cast<const uint8_t *>(b->body_start());
    size_t pos = 0;
    i::RelocIterator peer(*b);
    for (i::RelocIterator it(*a); !it.done(); it.next(), peer.next()) {
      CHECK(!peer.done());
      auto *r = it.rinfo();
      auto *s = peer.rinfo();
      CHECK_EQ(r->rmode(), s->rmode());
      const size_t offset = r->pc() - a->body_start();
      CHECK_EQ(offset, s->pc() - b->body_start());
      if (!i::RelocInfo::IsNearBuiltinEntry(r->rmode()))
        continue;
      CHECK_GE(offset, pos);
      CHECK_LE(offset + sizeof(int32_t), static_cast<size_t>(a->body_size()));
      CHECK_EQ(0, std::memcmp(left + pos, right + pos, offset - pos));
      CHECK_EQ(r->target_address(), s->target_address());
      pos = offset + sizeof(int32_t);
    }
    CHECK(peer.done());
    CHECK_EQ(0, std::memcmp(left + pos, right + pos, a->body_size() - pos));
    auto da = a->deoptimization_data(), db = b->deoptimization_data();
    CHECK_EQ(da->DeoptCount(), db->DeoptCount());
    CHECK_GT(da->DeoptCount(), 0u);
    for (uint32_t j = 0; j < da->DeoptCount(); ++j) {
      CHECK_EQ(da->Pc(j), db->Pc(j));
      CHECK_EQ(da->TranslationIndex(j), db->TranslationIndex(j));
      CHECK_EQ(da->BytecodeOffsetRaw(j), db->BytecodeOffsetRaw(j));
    }
    auto ta = da->FrameTranslation(), tb = db->FrameTranslation();
    CHECK_EQ(ta->ulength().value(), tb->ulength().value());
    for (uint32_t j = 0; j < ta->ulength().value(); ++j)
      CHECK_EQ(ta->get(j), tb->get(j));
    std::printf("Matched %d instruction bytes, %d body bytes, %u deopts, %u "
                "translation bytes\n",
                a->instruction_size(), a->body_size(), da->DeoptCount(),
                ta->ulength().value());
  }
  local->DisposeOnMainThread(isolate);
  worker->DisposeOnMainThread(isolate);
  // Simulate disposal of a completed work item that is never installed.
  auto discarded = Execute(isolate, fn, true);
  engine->LowMemoryNotification();
  discarded->DisposeOnMainThread(isolate);
  discarded.reset();
  // This function depends on the prototype lookup recorded by the worker.
  // A new value before finalization must make the dependency commit fail.
  auto invalidated = Execute(isolate, fn, true);
  Eval(context, "proto.x = 3.25");
  engine->LowMemoryNotification();
  CHECK_EQ(invalidated->FinalizeJob(isolate), Job::FAILED);
  CHECK_EQ(invalidated->bailout_reason_,
           i::BailoutReason::kBailedOutDueToDependencyChange);
  invalidated->DisposeOnMainThread(isolate);
}
} // namespace

int main(int argc, char **argv) {
  CHECK_EQ(argc, 3);
  i::CpuFeatures::Probe(true);
  CHECK(v8::V8::InitializeICU(argv[1]));
  v8::V8::InitializeExternalStartupDataFromFile(argv[2]);
  auto platform = v8::platform::NewDefaultPlatform();
  v8::V8::InitializePlatform(platform.get());
  CHECK(v8::V8::Initialize());
  {
    std::unique_ptr<v8::ArrayBuffer::Allocator> allocator(
        v8::ArrayBuffer::Allocator::NewDefaultAllocator());
    v8::Isolate::CreateParams params;
    params.array_buffer_allocator = allocator.get();
    auto *isolate = v8::Isolate::New(params);
    Test(isolate);
    isolate->Dispose();
  }
  v8::V8::Dispose();
  v8::V8::DisposePlatform();
}
