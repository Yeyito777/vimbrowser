// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_INPUT_RENDER_INPUT_ROUTER_LATENCY_TRACKER_H_
#define COMPONENTS_INPUT_RENDER_INPUT_ROUTER_LATENCY_TRACKER_H_

#include <stdint.h>

#include "base/sequence_checker.h"
#include "components/input/event_with_latency_info.h"
#include "base/component_export.h"
#include "third_party/blink/public/mojom/input/input_event_result.mojom-shared.h"
#include "ui/latency/latency_info.h"

namespace input {

// Utility class for tracking the latency of events passing through
// a given RenderWidgetHost.
class COMPONENT_EXPORT(INPUT) RenderInputRouterLatencyTracker {
 public:
  RenderInputRouterLatencyTracker();

  RenderInputRouterLatencyTracker(const RenderInputRouterLatencyTracker&) =
      delete;
  RenderInputRouterLatencyTracker& operator=(
      const RenderInputRouterLatencyTracker&) = delete;

  virtual ~RenderInputRouterLatencyTracker();

  // Sets `latency`'s `trace_id` field to the next global ID.
  void OnEventStart(ui::LatencyInfo* latency);

  // Populates the LatencyInfo with relevant entries for latency tracking.
  // Called when an event is received by the RenderWidgetHost, prior to
  // that event being forwarded to the renderer (via the InputRouter).
  void OnInputEvent(const blink::WebInputEvent& event,
                    ui::LatencyInfo* latency);

  // Populates the LatencyInfo with relevant entries for latency tracking, also
  // terminating latency tracking for events that did not trigger rendering and
  // performing relevant UMA latency reporting. Called when an event is ack'ed
  // to the RenderWidgetHost (from the InputRouter).
  void OnInputEventAck(const blink::WebInputEvent& event,
                       ui::LatencyInfo* latency,
                       blink::mojom::InputEventResultState ack_result);

 private:
  bool has_seen_first_gesture_scroll_update_ = false;
  int64_t gesture_scroll_id_ = -1;
  int64_t touch_trace_id_ = -1;

  // This class expects to be constructed and used on the same sequence.
  SEQUENCE_CHECKER(sequence_checker_);
};

}  // namespace input

#endif  // COMPONENTS_INPUT_RENDER_INPUT_ROUTER_LATENCY_TRACKER_H_
