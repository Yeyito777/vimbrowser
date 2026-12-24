// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "net/nqe/observation_buffer.h"

#include <float.h>

#include <algorithm>
#include <utility>

#include "base/time/default_tick_clock.h"
#include "base/time/time.h"
#include "net/nqe/network_quality_estimator_params.h"
#include "net/nqe/weighted_observation.h"

namespace net::nqe::internal {

ObservationBuffer::ObservationBuffer(const base::TickClock* tick_clock)
    : weight_multiplier_per_second_(pow(
          0.5,
          1.0 /
              NetworkQualityEstimatorParams::kObservationHalfLife.InSeconds())),
      tick_clock_(tick_clock) {
  DCHECK(tick_clock_);
}

ObservationBuffer::ObservationBuffer(const ObservationBuffer& other)
    : weight_multiplier_per_second_(other.weight_multiplier_per_second_),
      tick_clock_(other.tick_clock_) {
  DCHECK(other.observations_.empty());
}

ObservationBuffer::~ObservationBuffer() = default;

void ObservationBuffer::AddObservationOutOfOrder(
    const Observation& observation) {
  // Find the first observation with a timestamp strictly greater than
  // `observation.timestamp()`. This maintains the invariant that observations
  // are stored in non-decreasing order of their timestamps.
  auto it =
      std::upper_bound(observations_.begin(), observations_.end(), observation,
                       [](const Observation& a, const Observation& b) {
                         return a.timestamp() < b.timestamp();
                       });
  observations_.insert(it, observation);
}

std::optional<Observation> ObservationBuffer::AddObservation(
    const Observation& observation) {
  DCHECK_LE(observations_.size(),
            NetworkQualityEstimatorParams::kObservationBufferSize);

  std::optional<Observation> evicted_observation;

  if (observations_.size() ==
      NetworkQualityEstimatorParams::kObservationBufferSize) {
    // If the buffer is full and the new observation is older than the oldest
    // existing observation, then the new observation is effectively evicted.
    if (observation.timestamp() < observations_.front().timestamp()) {
      return observation;
    }
    evicted_observation = observations_.front();
    observations_.pop_front();
  }

  if (observations_.empty() ||
      observation.timestamp() >= observations_.back().timestamp()) {
    observations_.push_back(observation);
  } else {
    AddObservationOutOfOrder(observation);
  }

  DCHECK_LE(observations_.size(),
            NetworkQualityEstimatorParams::kObservationBufferSize);
  return evicted_observation;
}

std::optional<int32_t> ObservationBuffer::GetPercentile(
    int percentile,
    size_t* observations_count) const {
  // Stores weighted observations in increasing order by value.
  std::vector<WeightedObservation> weighted_observations;

  // Total weight of all observations in `weighted_observations`.
  double total_weight = 0.0;

  ComputeWeightedObservations(&weighted_observations, &total_weight);

  if (observations_count) {
    // `observations_count` may be null.
    *observations_count = weighted_observations.size();
  }

  if (weighted_observations.empty())
    return std::nullopt;

  double desired_weight = percentile / 100.0 * total_weight;

  double cumulative_weight_seen_so_far = 0.0;
  for (const auto& weighted_observation : weighted_observations) {
    cumulative_weight_seen_so_far += weighted_observation.weight;
    if (cumulative_weight_seen_so_far >= desired_weight)
      return weighted_observation.value;
  }

  // Computation may reach here due to floating point errors. This may happen
  // if `percentile` was 100 (or close to 100), and `desired_weight` was
  // slightly larger than `total_weight` (due to floating point errors).
  // In this case, we return the highest `value` among all observations.
  // This is same as value of the last observation in the sorted vector.
  return weighted_observations.at(weighted_observations.size() - 1).value;
}

void ObservationBuffer::RemoveObservationsWithSource(
    const DeletedObservationSources& deleted_observation_sources) {
  base::EraseIf(observations_,
                [deleted_observation_sources](const Observation& observation) {
                  return deleted_observation_sources[static_cast<size_t>(
                      observation.source())];
                });
}

void ObservationBuffer::ComputeWeightedObservations(
    std::vector<WeightedObservation>* weighted_observations,
    double* total_weight) const {
  weighted_observations->clear();
  double total_weight_observations = 0.0;
  base::TimeTicks now = tick_clock_->NowTicks();

  for (const auto& observation : observations_) {
    base::TimeDelta time_since_sample_taken = now - observation.timestamp();
    double weight =
        pow(weight_multiplier_per_second_, time_since_sample_taken.InSeconds());
    weight = std::clamp(weight, DBL_MIN, 1.0);

    weighted_observations->push_back(
        WeightedObservation(observation.value(), weight));
    total_weight_observations += weight;
  }

  // Sort the samples by value in ascending order.
  std::sort(weighted_observations->begin(), weighted_observations->end());
  *total_weight = total_weight_observations;

  DCHECK_LE(0.0, *total_weight);
  DCHECK(weighted_observations->empty() || 0.0 < *total_weight);
}

}  // namespace net::nqe::internal
