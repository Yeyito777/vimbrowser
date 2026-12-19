// Copyright 2023 the V8 project authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "src/compiler/turboshaft/phase.h"

#include "src/compiler/backend/register-allocator.h"
#include "src/compiler/js-heap-broker.h"
#include "src/diagnostics/code-tracer.h"
#include "src/utils/ostreams.h"
#ifdef V8_ENABLE_WEBASSEMBLY
#include "src/wasm/wasm-engine.h"
#endif

namespace v8::internal::compiler::turboshaft {

void PipelineData::InitializeRegisterComponent(
    const RegisterConfiguration* config, CallDescriptor* call_descriptor) {
  DCHECK(!register_component_.has_value());
  register_component_.emplace(zone_stats());
  auto& zone = register_component_->zone;
  register_component_->allocation_data = zone.New<RegisterAllocationData>(
      config, zone, frame(), sequence(), &info()->tick_counter(),
      debug_name_.get());
}

AccountingAllocator* PipelineData::allocator() const {
  if (isolate_) return isolate_->allocator();
#ifdef V8_ENABLE_WEBASSEMBLY
  if (auto e = wasm::GetWasmEngine()) {
    return e->allocator();
  }
#endif
  return nullptr;
}

void PrintTurboshaftGraph(PipelineData* data, const char* phase_name) {
  // Code tracing can be uninitialized on background threads unless enabled.
  DCHECK(data->info()->trace_turbo_graph());
  UnparkedScopeIfNeeded scope(data->broker());
  AllowHandleDereference allow_deref;
  CodeTracer::StreamScope tracing_scope(data->GetCodeTracer());
  tracing_scope.stream() << "\n----- " << phase_name << " -----\n"
                         << data->graph();
}

CodeTracer* PipelineData::GetCodeTracer() const {
#if V8_ENABLE_WEBASSEMBLY
  if (info_->IsWasm() || info_->IsWasmBuiltin()) {
    return wasm::GetWasmEngine()->GetCodeTracer();
  }
#endif  // V8_ENABLE_WEBASSEMBLY
  DCHECK_NOT_NULL(isolate_);
  return isolate_->GetCodeTracer();
}

}  // namespace v8::internal::compiler::turboshaft
