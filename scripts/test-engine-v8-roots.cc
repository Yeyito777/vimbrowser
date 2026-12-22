// Compare RootIndexMap with ascending insertion of all eligible full-address
// keys on a real mksnapshot isolate, before and after a major collection.
#include <cstdio>
#include <map>
#include <memory>

#include "include/libplatform/libplatform.h"
#include "include/v8.h"
#include "src/codegen/cpu-features.h"
#include "src/execution/isolate.h"
#include "src/flags/flags.h"
#include "src/roots/roots-inl.h"
#include "src/utils/address-map.h"

namespace {
namespace i = v8::internal;
using i::RootIndex;

void CheckRoots(i::Isolate *isolate, const i::RootIndexMap &map) {
  std::map<i::Address, RootIndex> expected;
  for (RootIndex index = RootIndex::kFirstStrongOrReadOnlyRoot;
       index <= RootIndex::kLastStrongOrReadOnlyRoot; ++index) {
    auto root = isolate->root(index);
    if (i::IsHeapObject(root) && i::RootsTable::IsImmortalImmovable(index)) {
      expected.emplace(root.ptr(), index);
    }
  }
  int hits = 0, misses = 0;
  for (RootIndex index = RootIndex::kFirstRoot; index <= RootIndex::kLastRoot;
       ++index) {
    auto root = isolate->root(index);
    if (!i::IsHeapObject(root))
      continue;
    RootIndex actual = RootIndex::kRootListLength;
    const bool found = map.Lookup(i::Cast<i::HeapObject>(root), &actual);
    auto match = expected.find(root.ptr());
    CHECK_EQ(found, match != expected.end());
    if (found) {
      CHECK_EQ(actual, match->second);
      ++hits;
    } else {
      CHECK_EQ(actual, RootIndex::kRootListLength);
      ++misses;
    }
  }
  CHECK_GT(misses, 0);
  CHECK_EQ(expected.at(isolate->root(RootIndex::kEmptyTrustedFixedArray).ptr()),
           RootIndex::kEmptyTrustedFixedArray);
  std::printf("%zu unique root keys, %d hits, %d misses\n", expected.size(),
              hits, misses);
}
} // namespace

int main(int argc, char **argv) {
  CHECK_EQ(argc, 2);
  i::v8_flags.predictable = true;
  i::v8_flags.use_ic = false;
  i::CpuFeatures::Probe(true);
  CHECK(v8::V8::InitializeICU(argv[1]));
  auto platform = v8::platform::NewDefaultPlatform();
  v8::V8::InitializePlatform(platform.get());
  CHECK(v8::V8::Initialize());
  {
    std::unique_ptr<v8::ArrayBuffer::Allocator> allocator(
        v8::ArrayBuffer::Allocator::NewDefaultAllocator());
    v8::Isolate::CreateParams params;
    params.array_buffer_allocator = allocator.get();
    v8::SnapshotCreator creator(params);
    auto *isolate = creator.GetIsolate();
    auto *internal = reinterpret_cast<i::Isolate *>(isolate);
    {
      v8::HandleScope scope(isolate);
      auto context = v8::Context::New(isolate);
      creator.SetDefaultContext(context);
      i::RootIndexMap map(internal);
      CheckRoots(internal, map);
      isolate->LowMemoryNotification();
      CheckRoots(internal, map);
      CheckRoots(internal, i::RootIndexMap(internal));
    }
    auto blob =
        creator.CreateBlob(v8::SnapshotCreator::FunctionCodeHandling::kClear);
    CHECK_GT(blob.raw_size, 0);
    std::printf("snapshot %d bytes\n", blob.raw_size);
    delete[] blob.data;
  }
  v8::V8::Dispose();
  v8::V8::DisposePlatform();
}
