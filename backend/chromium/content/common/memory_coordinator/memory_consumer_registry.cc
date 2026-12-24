// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/common/memory_coordinator/memory_consumer_registry.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"

namespace content {

// MemoryConsumerRegistry::ConsumerGroup ---------------------------------------

MemoryConsumerRegistry::ConsumerGroup::ConsumerGroup(
    std::optional<base::MemoryConsumerTraits> traits)
    : traits_(traits) {}

MemoryConsumerRegistry::ConsumerGroup::~ConsumerGroup() {
  CHECK(memory_consumers_.empty());
}

void MemoryConsumerRegistry::ConsumerGroup::ReleaseMemory() {
  for (base::RegisteredMemoryConsumer& consumer : memory_consumers_) {
    consumer.ReleaseMemory();
  }
}

void MemoryConsumerRegistry::ConsumerGroup::UpdateMemoryLimit(int percentage) {
  if (percentage == memory_limit_) {
    return;
  }
  memory_limit_ = percentage;
  for (base::RegisteredMemoryConsumer& consumer : memory_consumers_) {
    consumer.UpdateMemoryLimit(memory_limit_);
  }
}

void MemoryConsumerRegistry::ConsumerGroup::AddMemoryConsumer(
    base::RegisteredMemoryConsumer consumer) {
  CHECK(!std::ranges::contains(memory_consumers_, consumer));
  memory_consumers_.push_back(consumer);

  // Ensure the added consumer is up to date with the current memory limit
  // applied to this consumer group.
  if (memory_limit_ != base::MemoryConsumer::kDefaultMemoryLimit) {
    consumer.UpdateMemoryLimit(memory_limit_);
  }
}

void MemoryConsumerRegistry::ConsumerGroup::RemoveMemoryConsumer(
    base::RegisteredMemoryConsumer consumer) {
  size_t removed = std::erase(memory_consumers_, consumer);
  CHECK_EQ(removed, 1u);
}

// MemoryConsumerRegistry ------------------------------------------------------

MemoryConsumerRegistry::MemoryConsumerRegistry()
    : memory_pressure_registration_(
          base::MemoryPressureListenerTag::kMemoryPressureListenerPolicy,
          this) {}

MemoryConsumerRegistry::~MemoryConsumerRegistry() {
  NotifyDestruction();
  CHECK(consumer_groups_.empty());
}

void MemoryConsumerRegistry::OnMemoryPressure(base::MemoryPressureLevel level) {
  // Consumers may add or remove other groups while they release memory.
  std::vector<uint32_t> consumer_ids;
  consumer_ids.reserve(consumer_groups_.size());
  for (const auto& [consumer_id, group] : consumer_groups_) {
    consumer_ids.push_back(consumer_id);
  }
  const int limit = GetMemoryLimit();
  for (uint32_t consumer_id : consumer_ids) {
    if (auto it = consumer_groups_.find(consumer_id);
        it != consumer_groups_.end()) {
      it->second->UpdateMemoryLimit(limit);
    }
    if (auto it = consumer_groups_.find(consumer_id);
        it != consumer_groups_.end()) {
      it->second->ReleaseMemory();
    }
  }
}

void MemoryConsumerRegistry::OnMemoryConsumerAdded(
    uint32_t consumer_id,
    std::string_view consumer_name,
    std::optional<base::MemoryConsumerTraits> traits,
    base::RegisteredMemoryConsumer consumer) {
  auto [it, inserted] = consumer_groups_.try_emplace(consumer_id);
  std::unique_ptr<ConsumerGroup>& consumer_group = it->second;

  if (inserted) {
    // First time seeing a consumer with this ID.
    consumer_group = std::make_unique<ConsumerGroup>(traits);
  }

  CHECK(consumer_group->traits() == traits);

  consumer_group->AddMemoryConsumer(consumer);
}

void MemoryConsumerRegistry::OnMemoryConsumerRemoved(
    uint32_t consumer_id,
    base::RegisteredMemoryConsumer consumer) {
  auto it = consumer_groups_.find(consumer_id);
  CHECK(it != consumer_groups_.end());
  ConsumerGroup& consumer_group = *it->second;

  consumer_group.RemoveMemoryConsumer(consumer);

  if (consumer_group.empty()) {
    // Last consumer with this ID.
    consumer_groups_.erase(it);
  }
}

}  // namespace content
