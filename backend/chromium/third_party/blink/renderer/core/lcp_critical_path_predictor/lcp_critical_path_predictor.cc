// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/lcp_critical_path_predictor/lcp_critical_path_predictor.h"

#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/html/html_image_element.h"
#include "third_party/blink/renderer/core/lcp_critical_path_predictor/element_locator.h"

namespace blink {

namespace {

// The browser rejects longer locators.
constexpr size_t kMaxElementLocatorLength = 1024;

}  // namespace

LCPCriticalPathPredictor::LCPCriticalPathPredictor(LocalFrame& frame)
    : frame_(&frame),
      host_(frame.DomWindow()),
      task_runner_(frame.GetTaskRunner(TaskType::kInternalLoading)) {}

LCPCriticalPathPredictor::~LCPCriticalPathPredictor() = default;

void LCPCriticalPathPredictor::set_lcp_element_locators(
    const std::vector<std::string>& lcp_element_locator_strings) {
  // Clear current set of locators before receiving replacements.
  lcp_element_locators_.clear();
  lcp_element_locators_.reserve(
      base::checked_cast<wtf_size_t>(lcp_element_locator_strings.size()));
  for (const std::string& serialized_locator : lcp_element_locator_strings) {
    lcp_element_locators_.push_back(ElementLocator());
    if (!lcp_element_locators_.back().ParseFromString(serialized_locator)) {
      // This can happen when the host LCPP database is corrupted or we
      // updated the ElementLocator schema in an incompatible way.
      LOG(INFO) << "Ignoring an invalid lcp_element_locator hint.";
      lcp_element_locators_.pop_back();
    }
  }
}

void LCPCriticalPathPredictor::Reset() {
  lcp_element_locators_.clear();
}

void LCPCriticalPathPredictor::OnLargestContentfulPaintUpdated(
    const Element& lcp_element) {
  if (!IsA<HTMLImageElement>(lcp_element)) {
    return;
  }
  const std::string locator =
      element_locator::OfElement(lcp_element).SerializeAsString();
  if (locator.size() <= kMaxElementLocatorLength) {
    GetHost().OnLcpImageUpdated(locator);
  }
}

mojom::blink::LCPCriticalPathPredictorHost&
LCPCriticalPathPredictor::GetHost() {
  if (!host_.is_bound() || !host_.is_connected()) {
    host_.reset();
    GetFrame().GetBrowserInterfaceBroker().GetInterface(
        host_.BindNewPipeAndPassReceiver(task_runner_));
  }
  return *host_.get();
}

void LCPCriticalPathPredictor::Trace(Visitor* visitor) const {
  visitor->Trace(frame_);
  visitor->Trace(host_);
}

}  // namespace blink
