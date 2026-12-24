// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/tab_sharing/tab_sharing_ui.h"

#include <string>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "chrome/browser/media/webrtc/media_capture_devices_dispatcher.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/desktop_media_id.h"
#include "content/public/browser/media_stream_request.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "third_party/blink/public/common/mediastream/media_stream_request.h"
#include "third_party/blink/public/mojom/mediastream/media_stream.mojom.h"
#include "ui/gfx/native_ui_types.h"

namespace {

class TabSharingUI : public MediaStreamUI, public content::WebContentsObserver {
 public:
  explicit TabSharingUI(const content::DesktopMediaID& media_id)
      : content::WebContentsObserver(content::WebContents::FromRenderFrameHost(
            content::RenderFrameHost::FromID(
                media_id.web_contents_id.render_process_id,
                media_id.web_contents_id.main_render_frame_id))),
        media_id_(media_id) {
    DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  }

  ~TabSharingUI() override { StopSharing(); }

  // MediaStreamUI:
  gfx::NativeViewId OnStarted(
      base::OnceClosure stop_callback,
      content::MediaStreamUI::SourceCallback source_callback,
      const std::vector<content::DesktopMediaID>& media_ids) override {
    DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
    stop_callback_ = std::move(stop_callback);
    if (!web_contents()) {
      // The tab went away before the capture started. Without a tab there is
      // nothing to mark as captured, so do not let it run.
      StopSharing();
      return 0;
    }

    blink::mojom::StreamDevices devices;
    devices.video_device = blink::MediaStreamDevice(
        blink::mojom::MediaStreamType::GUM_TAB_VIDEO_CAPTURE,
        media_id_.ToString(), std::string());
    capture_indicator_ui_ = MediaCaptureDevicesDispatcher::GetInstance()
                                ->GetMediaStreamCaptureIndicator()
                                ->RegisterMediaStream(web_contents(), devices);
    capture_indicator_ui_->OnStarted(
        /*stop=*/base::DoNothing(), content::MediaStreamUI::SourceCallback(),
        /*label=*/std::string(), /*screen_capture_ids=*/{},
        content::MediaStreamUI::StateChangeCallback());
    return 0;
  }

  // content::WebContentsObserver:
  void WebContentsDestroyed() override { StopSharing(); }

 private:
  void StopSharing() {
    DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
    capture_indicator_ui_.reset();
    // Last, since whoever is told to stop may delete this object.
    if (stop_callback_) {
      std::move(stop_callback_).Run();
    }
  }

  const content::DesktopMediaID media_id_;
  std::unique_ptr<content::MediaStreamUI> capture_indicator_ui_;
  base::OnceClosure stop_callback_;
};

}  // namespace

std::unique_ptr<MediaStreamUI> CreateTabSharingUI(
    const content::DesktopMediaID& media_id) {
  return std::make_unique<TabSharingUI>(media_id);
}
