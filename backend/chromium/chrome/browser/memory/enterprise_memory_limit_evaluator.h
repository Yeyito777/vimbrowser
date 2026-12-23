// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_MEMORY_ENTERPRISE_MEMORY_LIMIT_EVALUATOR_H_
#define CHROME_BROWSER_MEMORY_ENTERPRISE_MEMORY_LIMIT_EVALUATOR_H_

#include <stdint.h>

#include <memory>

#include "base/memory/weak_ptr.h"
#include "base/sequence_checker.h"
#include "base/timer/timer.h"
#include "components/memory_pressure/memory_pressure_voter.h"
#include "services/resource_coordinator/public/mojom/memory_instrumentation/memory_instrumentation.mojom-shared.h"

namespace memory_instrumentation {
class GlobalMemoryDump;
}

namespace memory {

// Periodically samples Chrome's current total resident set,
// compares that usage to the limit set via an Enterprise policy, and uses a
// MemoryLimitVoter to send its vote on the MemoryPressureLevel to the
// MultiSourceMemoryPressureMonitor.
class EnterpriseMemoryLimitEvaluator {
 public:
  explicit EnterpriseMemoryLimitEvaluator(
      std::unique_ptr<memory_pressure::MemoryPressureVoter> voter);

  EnterpriseMemoryLimitEvaluator(const EnterpriseMemoryLimitEvaluator&) =
      delete;
  EnterpriseMemoryLimitEvaluator& operator=(
      const EnterpriseMemoryLimitEvaluator&) = delete;

  ~EnterpriseMemoryLimitEvaluator();

  // Starts/stops sampling the resident set of Chrome processes and notifying
  // its MemoryPressureVoter when it is above the limit.
  void Start();
  void Stop();

  // Sets the limit against which the total resident set will be compared.
  void SetResidentSetLimitMb(uint64_t resident_set_limit_mb);

  // Indicates if this evaluator is currently running.
  bool IsRunning() const;

 private:
  // Requests a new total RSS sample.
  void RequestSample();

  // Sums the resident sets of `dump` into a new total RSS sample.
  void OnMemoryDump(
      memory_instrumentation::mojom::RequestOutcome outcome,
      std::unique_ptr<memory_instrumentation::GlobalMemoryDump> dump);

  // Called every time a new total RSS sample is available.
  void OnTotalResidentSetKbSample(uint64_t resident_set_sample_kb);

  base::RepeatingTimer sample_timer_;

  uint64_t resident_set_limit_mb_ = 0;

  const std::unique_ptr<memory_pressure::MemoryPressureVoter> voter_;
  base::MemoryPressureLevel current_vote_ = base::MEMORY_PRESSURE_LEVEL_NONE;

  SEQUENCE_CHECKER(sequence_checker_);

  base::WeakPtrFactory<EnterpriseMemoryLimitEvaluator> weak_ptr_factory_;
};

}  // namespace memory

#endif  // CHROME_BROWSER_MEMORY_ENTERPRISE_MEMORY_LIMIT_EVALUATOR_H_
