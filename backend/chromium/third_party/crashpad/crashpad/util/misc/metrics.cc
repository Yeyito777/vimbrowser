// Copyright 2016 The Crashpad Authors
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "util/misc/metrics.h"

#include "build/build_config.h"

namespace crashpad {

// static
void Metrics::CrashReportPending(PendingReportReason reason) {}

// static
void Metrics::CrashReportSize(FileOffset size) {}

// static
void Metrics::CrashUploadAttempted(bool successful) {}

#if BUILDFLAG(IS_APPLE)
// static
void Metrics::CrashUploadErrorCode(int error_code) {}
#endif

// static
void Metrics::CrashUploadSkipped(CrashSkippedReason reason) {}

// static
void Metrics::ExceptionCaptureResult(CaptureResult result) {}

// static
void Metrics::ExceptionCode(uint32_t exception_code) {}

// static
void Metrics::ExceptionEncountered() {}

// static
void Metrics::HandlerLifetimeMilestone(LifetimeMilestone milestone) {}

// static
void Metrics::HandlerCrashed(uint32_t exception_code) {}

}  // namespace crashpad
