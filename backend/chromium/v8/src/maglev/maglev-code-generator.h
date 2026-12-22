// Copyright 2022 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef V8_MAGLEV_MAGLEV_CODE_GENERATOR_H_
#define V8_MAGLEV_MAGLEV_CODE_GENERATOR_H_

#include <memory>

#include "src/base/hashmap.h"
#include "src/common/globals.h"
#include "src/handles/global-handles.h"
#include "src/handles/maybe-handles.h"
#include "src/utils/identity-map.h"

namespace v8 {
namespace internal {
namespace maglev {

class Graph;
class MaglevCompilationInfo;

class MaglevCodeGenerator final {
 public:
  MaglevCodeGenerator(LocalIsolate* isolate,
                      MaglevCompilationInfo* compilation_info, Graph* graph);

  ~MaglevCodeGenerator();

  V8_NODISCARD bool Assemble();

  MaybeHandle<Code> Generate(Isolate* isolate);

  GlobalHandleVector<Map> RetainedMaps(Isolate* isolate);

 private:
  // These maps keep literals (including weak deopt literals) and embedded
  // maps alive across GC until the code is installed or the job discarded.
  IdentityMap<int, base::DefaultAllocationPolicy> protected_deopt_literals_;
  IdentityMap<int, base::DefaultAllocationPolicy> deopt_literals_;
  MaybeIndirectHandle<Code> code_;
  GlobalHandleVector<Map> retained_maps_;

  // Only deferred foreground code creation needs the assembler and graph
  // after a successful Assemble().
  class Assembly;
  std::unique_ptr<Assembly> assembly_;
};

}  // namespace maglev
}  // namespace internal
}  // namespace v8

#endif  // V8_MAGLEV_MAGLEV_CODE_GENERATOR_H_
