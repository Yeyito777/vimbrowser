// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_VIZ_SERVICE_DISPLAY_RESOURCE_FENCE_H_
#define COMPONENTS_VIZ_SERVICE_DISPLAY_RESOURCE_FENCE_H_

#include "base/containers/flat_set.h"
#include "base/memory/ref_counted.h"
#include "base/memory/weak_ptr.h"
#include "components/viz/common/resources/resource_id.h"
#include "components/viz/service/viz_service_export.h"

namespace viz {

class DisplayResourceProvider;

// Passes once the gpu commands that read the tracked resources are completed.
class VIZ_SERVICE_EXPORT ResourceFence
    : public base::RefCounted<ResourceFence> {
 public:
  explicit ResourceFence(DisplayResourceProvider* resource_provider);

  ResourceFence(const ResourceFence&) = delete;
  ResourceFence& operator=(const ResourceFence&) = delete;

  // Tells if the fence is ready.
  bool HasPassed() const { return passed_; }

  // Marks the fence as passed and lets the resource provider return the
  // resources that waited for it.
  void Signal();

  // Notifies the fence is needed.
  void set() { set_ = true; }
  bool was_set() const { return set_; }

  // Tracks a resource that will be released when this ResourceFence passes.
  void TrackDeferredResource(ResourceId id);

 private:
  friend class base::RefCounted<ResourceFence>;

  ~ResourceFence();

  bool set_ = false;
  bool passed_ = false;
  base::flat_set<ResourceId> deferred_resources_;
  base::WeakPtr<DisplayResourceProvider> resource_provider_;
};

}  // namespace viz

#endif  // COMPONENTS_VIZ_SERVICE_DISPLAY_RESOURCE_FENCE_H_
