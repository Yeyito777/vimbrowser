// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/platform/widget/compositing/render_frame_metadata_observer_impl.h"

#include "base/trace_event/trace_event.h"
#include "cc/mojom/render_frame_metadata.mojom-shared.h"
#include "components/viz/common/quads/compositor_frame_metadata.h"
#include "third_party/perfetto/include/perfetto/tracing/track_event_args.h"

namespace blink {

RenderFrameMetadataObserverImpl::RenderFrameMetadataObserverImpl(
    mojo::PendingRemote<cc::mojom::blink::RenderFrameMetadataObserverClient>
        client_remote)
    : client_remote_(std::move(client_remote)) {}

RenderFrameMetadataObserverImpl::~RenderFrameMetadataObserverImpl() {}

void RenderFrameMetadataObserverImpl::BindToCurrentSequence() {
  render_frame_metadata_observer_client_.Bind(std::move(client_remote_));
}

void RenderFrameMetadataObserverImpl::OnRenderFrameSubmission(
    const cc::RenderFrameMetadata& render_frame_metadata,
    viz::CompositorFrameMetadata* compositor_frame_metadata,
    bool force_send) {
  // Only report metadata changes for fields which have a low frequency of
  // change.
  bool send_metadata = false;
  bool needs_activation_notification = true;
  if (render_frame_metadata_observer_client_) {
    send_metadata = !last_render_frame_metadata_ ||
                    ShouldSendRenderFrameMetadata(
                        *last_render_frame_metadata_, render_frame_metadata,
                        &needs_activation_notification);
    send_metadata |= force_send;
  }

  // This must only be done after we've compared the two for changes.
  last_render_frame_metadata_ = render_frame_metadata;

  // If the metadata is different, updates all the observers; or the metadata is
  // generated for first time and same as the default value, update the default
  // value to all the observers.
  if (send_metadata && render_frame_metadata_observer_client_) {
    auto metadata_copy = render_frame_metadata;
    // Sending |root_scroll_offset| would leave the browser process with out of
    // date information. It is an optional parameter which we clear here.
    metadata_copy.root_scroll_offset = std::nullopt;

    last_frame_token_ = compositor_frame_metadata->frame_token;
    compositor_frame_metadata->send_frame_token_to_embedder =
        needs_activation_notification;
    render_frame_metadata_observer_client_->OnRenderFrameMetadataChanged(
        needs_activation_notification ? last_frame_token_ : 0u, metadata_copy);
    TRACE_EVENT(
        TRACE_DISABLED_BY_DEFAULT("viz.surface_id_flow"),
        "RenderFrameMetadataObserverImpl::OnRenderFrameSubmission",
        perfetto::Flow::ProcessScoped(
            metadata_copy.local_surface_id &&
                    metadata_copy.local_surface_id->is_valid()
                ? metadata_copy.local_surface_id->submission_trace_id() +
                      metadata_copy.local_surface_id->embed_trace_id()
                : 0),
        "local_surface_id",
        metadata_copy.local_surface_id
            ? metadata_copy.local_surface_id->ToString()
            : "null");
  }

  // Always cache the initial frame token.
  if (!last_frame_token_) {
    last_frame_token_ = compositor_frame_metadata->frame_token;
    compositor_frame_metadata->send_frame_token_to_embedder =
        needs_activation_notification;
  }
}

bool RenderFrameMetadataObserverImpl::ShouldSendRenderFrameMetadata(
    const cc::RenderFrameMetadata& rfm1,
    const cc::RenderFrameMetadata& rfm2,
    bool* needs_activation_notification) const {
  if (rfm1.root_background_color != rfm2.root_background_color ||
      rfm1.is_scroll_offset_at_top != rfm2.is_scroll_offset_at_top ||
      rfm1.selection != rfm2.selection ||
      rfm1.page_scale_factor != rfm2.page_scale_factor ||
      rfm1.external_page_scale_factor != rfm2.external_page_scale_factor ||
      rfm1.is_mobile_optimized != rfm2.is_mobile_optimized ||
      rfm1.delegated_ink_metadata != rfm2.delegated_ink_metadata ||
      rfm1.device_scale_factor != rfm2.device_scale_factor ||
      rfm1.viewport_size_in_pixels != rfm2.viewport_size_in_pixels ||
      rfm1.top_controls_height != rfm2.top_controls_height ||
      rfm1.top_controls_shown_ratio != rfm2.top_controls_shown_ratio ||
      rfm1.local_surface_id != rfm2.local_surface_id ||
      rfm1.tracked_element_bounds != rfm2.tracked_element_bounds ||
      rfm2.new_vertical_scroll_direction !=
          viz::VerticalScrollDirection::kNull ||
      (rfm2.primary_main_frame_item_sequence_number !=
           cc::RenderFrameMetadata::kInvalidItemSequenceNumber &&
       rfm1.primary_main_frame_item_sequence_number !=
           rfm2.primary_main_frame_item_sequence_number)) {
    *needs_activation_notification = true;
    return true;
  }

  *needs_activation_notification = false;
  return false;
}

}  // namespace blink
