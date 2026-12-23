// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/memory/enterprise_memory_limit_evaluator.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/process/process_handle.h"
#include "base/time/time.h"
#include "services/resource_coordinator/public/cpp/memory_instrumentation/global_memory_dump.h"
#include "services/resource_coordinator/public/cpp/memory_instrumentation/memory_instrumentation.h"

namespace memory {

namespace {
constexpr base::TimeDelta kSampleInterval = base::Minutes(2);
}  // namespace

EnterpriseMemoryLimitEvaluator::EnterpriseMemoryLimitEvaluator(
    std::unique_ptr<memory_pressure::MemoryPressureVoter> voter)
    : voter_(std::move(voter)), weak_ptr_factory_(this) {}

EnterpriseMemoryLimitEvaluator::~EnterpriseMemoryLimitEvaluator() {
  DCHECK(!IsRunning());
}

void EnterpriseMemoryLimitEvaluator::Start() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DCHECK(!IsRunning());
  sample_timer_.Start(FROM_HERE, kSampleInterval, this,
                      &EnterpriseMemoryLimitEvaluator::RequestSample);
  RequestSample();
}

void EnterpriseMemoryLimitEvaluator::Stop() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DCHECK(IsRunning());
  // Drops the reply of a sample that is still being taken.
  weak_ptr_factory_.InvalidateWeakPtrs();
  sample_timer_.Stop();
}

void EnterpriseMemoryLimitEvaluator::RequestSample() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  auto* instrumentation =
      memory_instrumentation::MemoryInstrumentation::GetInstance();
  if (!instrumentation) {
    return;
  }
  instrumentation->RequestPrivateMemoryFootprint(
      base::kNullProcessId,
      base::BindOnce(&EnterpriseMemoryLimitEvaluator::OnMemoryDump,
                     weak_ptr_factory_.GetWeakPtr()));
}

void EnterpriseMemoryLimitEvaluator::OnMemoryDump(
    memory_instrumentation::mojom::RequestOutcome outcome,
    std::unique_ptr<memory_instrumentation::GlobalMemoryDump> dump) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  // As before, a partial dump is still used: `outcome` is a failure when any
  // one process did not answer.
  if (!dump) {
    return;
  }
  uint64_t total_rss_kb = 0;
  for (const auto& process_dump : dump->process_dumps()) {
    total_rss_kb += process_dump.os_dump().resident_set_kb;
  }
  OnTotalResidentSetKbSample(total_rss_kb);
}

void EnterpriseMemoryLimitEvaluator::OnTotalResidentSetKbSample(
    uint64_t resident_set_sample_kb) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  base::MemoryPressureLevel old_vote = current_vote_;
  // Limit is in mb, must convert to kb.
  bool is_critical = resident_set_sample_kb > (resident_set_limit_mb_ * 1024);
  current_vote_ = is_critical ? base::MEMORY_PRESSURE_LEVEL_CRITICAL
                              : base::MEMORY_PRESSURE_LEVEL_NONE;
  bool notify = is_critical || current_vote_ != old_vote;
  voter_->SetVote(current_vote_, /* notify_listeners = */ notify);
}

void EnterpriseMemoryLimitEvaluator::SetResidentSetLimitMb(
    uint64_t resident_set_limit_mb) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  resident_set_limit_mb_ = resident_set_limit_mb;
}

bool EnterpriseMemoryLimitEvaluator::IsRunning() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return sample_timer_.IsRunning();
}

}  // namespace memory
