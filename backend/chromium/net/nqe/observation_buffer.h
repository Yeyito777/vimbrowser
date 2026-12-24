// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef NET_NQE_OBSERVATION_BUFFER_H_
#define NET_NQE_OBSERVATION_BUFFER_H_

#include <stdint.h>

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>

#include "base/containers/circular_deque.h"
#include "base/memory/raw_ptr.h"
#include "base/time/tick_clock.h"
#include "net/base/net_export.h"
#include "net/nqe/network_quality_estimator_util.h"
#include "net/nqe/network_quality_observation.h"
#include "net/nqe/network_quality_observation_source.h"

namespace base {

class TimeTicks;

}  // namespace base

namespace net {

using DeletedObservationSources =
    std::array<bool, NETWORK_QUALITY_OBSERVATION_SOURCE_MAX>;

namespace nqe::internal {

struct WeightedObservation;

// Stores observations sorted by time and provides utility functions for
// computing weighted and non-weighted summary statistics.
class NET_EXPORT_PRIVATE ObservationBuffer {
 public:
  explicit ObservationBuffer(const base::TickClock* tick_clock);

  //  This constructor does not copy the `observations_` from `other` to `this`.
  //  As such, this constructor should only be called before adding any
  //  observations to `other`.
  ObservationBuffer(const ObservationBuffer& other);

  ObservationBuffer& operator=(const ObservationBuffer&) = delete;

  ~ObservationBuffer();

  // Adds `observation` to the buffer. The oldest observation in the buffer
  // will be evicted to make room if the buffer is already full.
  // In that case, an evicted observation will be returned.
  std::optional<Observation> AddObservation(const Observation& observation);

  // Returns the number of observations in this buffer.
  size_t Size() const { return static_cast<size_t>(observations_.size()); }

  // Clears the observations stored in this buffer.
  void Clear() { observations_.clear(); }

  // Returns the `percentile` value of the observations in this buffer, or
  // nullopt if the buffer is empty. If `observations_count` is not null, then
  // it is set to the number of observations in the buffer.
  std::optional<int32_t> GetPercentile(int percentile,
                                       size_t* observations_count) const;

  void SetTickClockForTesting(const base::TickClock* tick_clock) {
    tick_clock_ = tick_clock;
  }

  // Removes all observations from the buffer whose corresponding entry in
  // `deleted_observation_sources` is set to true. For example, if index 1 and
  // 3 in `deleted_observation_sources` are set to true, then all observations
  // in the buffer that have source set to either 1 or 3 would be removed.
  void RemoveObservationsWithSource(
      const DeletedObservationSources& deleted_observation_sources);

 private:
  // Adds `observation` to `observations_`, maintaining the invariant that
  // Observations are stored in non-decreasing order of their timestamps.
  // This operation is O(n) in time and space, so this should only be called
  // when `observation` has arrived asynchronously and would violate the
  // invariant if naively added to the back of the deque. Assumes that
  // `observations_` is in non-decreasing order before adding `observation`.
  void AddObservationOutOfOrder(const Observation& observation);

  // Computes the weighted observations and stores them in
  // `weighted_observations` sorted by ascending `WeightedObservation.value`.
  // This method also sets `total_weight` to the total weight of all
  // observations.
  void ComputeWeightedObservations(
      std::vector<WeightedObservation>* weighted_observations,
      double* total_weight) const;

  // Holds observations sorted by time, with the oldest observation at the
  // front of the queue.
  base::circular_deque<Observation> observations_;

  // The factor by which the weight of an observation reduces every second.
  // For example, if an observation is 6 seconds old, its weight would be:
  //     weight_multiplier_per_second_ ^ 6
  // Calculated from `kObservationHalfLife` by solving the following equation:
  //     weight_multiplier_per_second_ ^ kObservationHalfLife = 0.5
  const double weight_multiplier_per_second_;

  raw_ptr<const base::TickClock> tick_clock_;
};

}  // namespace nqe::internal

}  // namespace net

#endif  // NET_NQE_OBSERVATION_BUFFER_H_
