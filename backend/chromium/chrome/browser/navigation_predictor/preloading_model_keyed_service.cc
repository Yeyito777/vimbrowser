// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/navigation_predictor/preloading_model_keyed_service.h"

#include <utility>

// vimbrowser: the optimization guide (which delivered the preloading
// heuristics model) is removed and TFLite is not built, so there is never a
// model; the factory does not create this service.

PreloadingModelKeyedService::Inputs::Inputs() = default;
PreloadingModelKeyedService::Inputs::Inputs(const Inputs& other) = default;
PreloadingModelKeyedService::Inputs&
PreloadingModelKeyedService::Inputs::operator=(const Inputs& other) = default;

PreloadingModelKeyedService::PreloadingModelKeyedService() = default;

PreloadingModelKeyedService::~PreloadingModelKeyedService() = default;

void PreloadingModelKeyedService::AddOnModelUpdatedCallbackForTesting(
    base::OnceClosure callback) {}

void PreloadingModelKeyedService::Score(base::CancelableTaskTracker* tracker,
                                        const Inputs& inputs,
                                        ResultCallback result_callback) {
  std::move(result_callback).Run(std::nullopt);
}
