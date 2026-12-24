// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_COMMON_MEMORY_COORDINATOR_MEMORY_CONSUMER_REGISTRY_H_
#define CONTENT_COMMON_MEMORY_COORDINATOR_MEMORY_CONSUMER_REGISTRY_H_

#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "base/memory/memory_pressure_listener.h"
#include "base/memory_coordinator/memory_consumer.h"
#include "base/memory_coordinator/memory_consumer_registry.h"
#include "base/memory_coordinator/traits.h"
#include "content/common/content_export.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"

namespace content {

// The registry of the memory consumers of this process. It groups consumers
// with the same ID, and on memory pressure sets the limit of every group and
// asks it to release memory.
class CONTENT_EXPORT MemoryConsumerRegistry
    : public base::MemoryConsumerRegistry,
      public base::MemoryPressureListener {
 public:
  MemoryConsumerRegistry();
  ~MemoryConsumerRegistry() override;

 private:
  // Groups all consumers with the same consumer ID to ensure they are treated
  // identically.
  class ConsumerGroup {
   public:
    explicit ConsumerGroup(std::optional<base::MemoryConsumerTraits> traits);
    ~ConsumerGroup();

    void ReleaseMemory();
    void UpdateMemoryLimit(int percentage);

    // Adds/removes a consumer.
    void AddMemoryConsumer(base::RegisteredMemoryConsumer consumer);
    void RemoveMemoryConsumer(base::RegisteredMemoryConsumer consumer);

    bool empty() const { return memory_consumers_.empty(); }

    std::optional<base::MemoryConsumerTraits> traits() const { return traits_; }

   private:
    std::optional<base::MemoryConsumerTraits> traits_;

    int memory_limit_ = base::MemoryConsumer::kDefaultMemoryLimit;

    std::vector<base::RegisteredMemoryConsumer> memory_consumers_;
  };

  // base::MemoryPressureListener:
  void OnMemoryPressure(base::MemoryPressureLevel level) override;

  // base::MemoryConsumerRegistry:
  void OnMemoryConsumerAdded(uint32_t consumer_id,
                             std::string_view consumer_name,
                             std::optional<base::MemoryConsumerTraits> traits,
                             base::RegisteredMemoryConsumer consumer) override;
  void OnMemoryConsumerRemoved(
      uint32_t consumer_id,
      base::RegisteredMemoryConsumer consumer) override;

  // Contains groups of all MemoryConsumers with the same consumer ID.
  absl::flat_hash_map<uint32_t, std::unique_ptr<ConsumerGroup>>
      consumer_groups_;

  base::MemoryPressureListenerRegistration memory_pressure_registration_;
};

}  // namespace content

#endif  // CONTENT_COMMON_MEMORY_COORDINATOR_MEMORY_CONSUMER_REGISTRY_H_
