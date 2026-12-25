// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/viz/common/resources/returned_resource.h"

#include <utility>

namespace viz {

ReturnedResource::ReturnedResource(
    ResourceId id,
    gpu::SharedImageExportResult shared_image_export_result,
    int count,
    bool lost)
    : id(id),
      shared_image_export_result(shared_image_export_result),
      count(count),
      lost(lost) {}

ReturnedResource::ReturnedResource() = default;

ReturnedResource::~ReturnedResource() = default;

ReturnedResource::ReturnedResource(ReturnedResource&& other) = default;

ReturnedResource& ReturnedResource::operator=(ReturnedResource&& other) =
    default;

ReturnedResourceViz::ReturnedResourceViz(ResourceId id,
                                         gpu::SyncToken sync_token,
                                         int count,
                                         bool lost)
    : id(id),
      sync_token(sync_token),
      count(count),
      lost(lost) {}

ReturnedResourceViz::ReturnedResourceViz() = default;

ReturnedResourceViz::~ReturnedResourceViz() = default;

ReturnedResourceViz::ReturnedResourceViz(ReturnedResourceViz&& other) = default;

ReturnedResourceViz& ReturnedResourceViz::operator=(
    ReturnedResourceViz&& other) = default;

}  // namespace viz
