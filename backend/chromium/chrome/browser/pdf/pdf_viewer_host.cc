// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/pdf/pdf_viewer_host.h"

#include <cmath>
#include <utility>

#include "base/json/json_writer.h"
#include "base/scoped_observation.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/pdf/pdf_extension_util.h"
#include "chrome/browser/pdf/pdf_pref_names.h"
#include "chrome/browser/pdf/pdf_viewer_stream_manager.h"
#include "chrome/browser/profiles/profile.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/pdf/common/constants.h"
#include "components/pdf/common/pdf_util.h"
#include "components/prefs/pref_service.h"
#include "components/zoom/zoom_observer.h"
#include "content/public/browser/document_user_data.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/guest_view/mime_handler_view/mime_handler_view_guest.h"
#include "extensions/common/api/mime_handler.mojom.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "third_party/blink/public/common/page/page_zoom.h"
#include "url/url_constants.h"

namespace pdf {
namespace {

using Frame = content::RenderFrameHost;
using Stream = extensions::StreamContainer;

// An origin match alone is insufficient. Only the browser-created child of
// the exact document that claimed this response can use the interface.
base::WeakPtr<Stream> GetViewerStream(Frame* frame) {
  if (!frame->IsActive() ||
      !IsPdfExtensionOrigin(frame->GetLastCommittedOrigin())) {
    return nullptr;
  }
  auto* manager = PdfViewerStreamManager::FromRenderFrameHost(frame);
  if (!manager || !manager->IsPdfExtensionHost(frame) ||
      !manager->DidPdfExtensionFinishNavigation(frame->GetParent())) {
    return nullptr;
  }
  auto stream = manager->GetStreamContainer(frame->GetParent());
  if (!stream || stream->handler_url() != frame->GetLastCommittedURL()) {
    return nullptr;
  }
  return stream;
}

bool AllowsLocalFiles(Profile* profile, const GURL& url) {
  if (url.SchemeIsFile()) {
    return true;
  }
  if (url.SchemeIs(url::kHttpsScheme)) {
    for (const auto& entry : profile->GetPrefs()->GetList(
             prefs::kPdfLocalFileAccessAllowedForDomains)) {
      if (entry.is_string() && url.DomainIs(entry.GetString())) {
        return true;
      }
    }
  }
  return false;
}

class ViewerHost final : public content::DocumentUserData<ViewerHost>,
                         public mojom::ViewerHost,
                         public zoom::ZoomObserver {
 public:
  ~ViewerHost() override = default;

  mojom::ViewerClient* client() {
    return client_.is_bound() && client_.is_connected() && IsCurrent()
               ? client_.get()
               : nullptr;
  }

 private:
  friend class content::DocumentUserData<ViewerHost>;
  DOCUMENT_USER_DATA_KEY_DECL();

  ViewerHost(Frame* frame,
             base::WeakPtr<Stream> stream,
             mojo::PendingReceiver<mojom::ViewerHost> receiver)
      : DocumentUserData(frame),
        stream_(std::move(stream)),
        receiver_(this, std::move(receiver)) {}

  bool IsCurrent() {
    // Same-document fragment changes can alter the embedder URL. The weak
    // stream and this document's lifetime bind us to the original response.
    return stream_ && render_frame_host().IsActive();
  }

  Profile* profile() {
    return Profile::FromBrowserContext(render_frame_host().GetBrowserContext());
  }

  content::WebContents* contents() {
    return content::WebContents::FromRenderFrameHost(&render_frame_host());
  }

  bool IsFullPage() {
    return !stream_->embedded() &&
           render_frame_host().GetParent()->IsInPrimaryMainFrame() &&
           contents()->GetContentsMimeType() == kPDFMimeType;
  }

  void Initialize(mojo::PendingRemote<mojom::ViewerClient> client,
                  InitializeCallback callback) override {
    if (!IsCurrent() || client_.is_bound()) {
      receiver_.reset();
      return;
    }
    client_.Bind(std::move(client));
    auto info = mojom::ViewerInfo::New();
    info->original_url = stream_->original_url().spec();
    info->stream_url = stream_->stream_url().spec();
    info->embedded = stream_->embedded();
    // The top-level URL is only used by the plugin for embedded documents.
    info->tab_url = contents()->GetLastCommittedURL().spec();
    info->allow_local_files =
        AllowsLocalFiles(profile(), stream_->original_url());
    info->allow_javascript =
        HostContentSettingsMapFactory::GetForProfile(profile())
            ->GetContentSetting(stream_->original_url(), origin().GetURL(),
                                ContentSettingsType::JAVASCRIPT) ==
        CONTENT_SETTING_ALLOW;

    // Commit policy before returning the URL. The subsequent plugin navigation
    // can never race a second IPC or turn scripting on against browser policy.
    stream_->set_pdf_plugin_attributes(
        extensions::mime_handler::PdfPluginAttributes::New(
            GetPdfBackgroundColor(), info->allow_javascript));

    auto strings = pdf_extension_util::GetStrings();
    strings.Merge(pdf_extension_util::GetAdditionalData(profile()));
    info->strings_json = base::WriteJson(strings).value();
    info->default_zoom = info->initial_zoom = 1.0;
    if (auto* controller = zoom::ZoomController::FromWebContents(contents())) {
      if (IsFullPage()) {
        controller->SetZoomMode(zoom::ZoomController::ZOOM_MODE_MANUAL);
      }
      zoom_.Observe(controller);
      info->has_zoom_controller = true;
      info->default_zoom =
          blink::ZoomLevelToZoomFactor(controller->GetDefaultZoomLevel());
      info->initial_zoom =
          blink::ZoomLevelToZoomFactor(controller->GetZoomLevel());
    }
    std::move(callback).Run(std::move(info));
  }

  void SetTitle(const std::string& title) override {
    if (IsCurrent() && IsFullPage()) {
      contents()->UpdateTitleForEntry(
          contents()->GetController().GetLastCommittedEntry(),
          base::UTF8ToUTF16(title));
    }
  }

  void SetZoom(double factor, SetZoomCallback callback) override {
    if (IsCurrent() && IsFullPage() && zoom_.IsObserving() &&
        std::isfinite(factor) && factor >= blink::kMinimumBrowserZoomFactor &&
        factor <= blink::kMaximumBrowserZoomFactor) {
      zoom_.GetSource()->SetZoomLevel(blink::ZoomFactorToZoomLevel(factor));
    }
    std::move(callback).Run();
  }

  void OnZoomChanged(
      const zoom::ZoomController::ZoomChangedEventData& event) override {
    if (auto* viewer = client()) {
      viewer->ZoomChanged(blink::ZoomLevelToZoomFactor(event.new_zoom_level));
    }
  }

  void OnZoomControllerDestroyed(zoom::ZoomController*) override {
    zoom_.Reset();
  }

  void Navigate(const std::string& spec, mojom::LinkTarget target) override {
    if (!IsCurrent()) {
      return;
    }
    const GURL url(spec);
    if (!url.is_valid() ||
        !(url.SchemeIsHTTPOrHTTPS() || url.SchemeIs(url::kMailToScheme) ||
          url.SchemeIs(url::kFtpScheme) ||
          (url.SchemeIsFile() &&
           AllowsLocalFiles(profile(), stream_->original_url())))) {
      return;
    }
    WindowOpenDisposition disposition;
    switch (target) {
      case mojom::LinkTarget::kCurrent:
        disposition = WindowOpenDisposition::CURRENT_TAB;
        break;
      case mojom::LinkTarget::kForeground:
        disposition = WindowOpenDisposition::NEW_FOREGROUND_TAB;
        break;
      case mojom::LinkTarget::kBackground:
        disposition = WindowOpenDisposition::NEW_BACKGROUND_TAB;
        break;
      case mojom::LinkTarget::kWindow:
        disposition = WindowOpenDisposition::NEW_WINDOW;
        break;
    }
    content::OpenURLParams params(url, content::Referrer(), disposition,
                                  ui::PAGE_TRANSITION_LINK, true);
    params.initiator_origin = origin();
    params.source_site_instance = render_frame_host().GetSiteInstance();
    params.user_gesture = render_frame_host().HasTransientUserActivation();
    contents()->OpenURL(params, {});
  }

  void Reload() override {
    if (IsCurrent() && IsFullPage()) {
      contents()->GetController().Reload(content::ReloadType::NORMAL, true);
    }
  }

  const base::WeakPtr<Stream> stream_;
  mojo::Receiver<mojom::ViewerHost> receiver_;
  mojo::Remote<mojom::ViewerClient> client_;
  base::ScopedObservation<zoom::ZoomController, zoom::ZoomObserver> zoom_{this};
};

DOCUMENT_USER_DATA_KEY_IMPL(ViewerHost);

}  // namespace

void BindViewerHost(Frame* frame,
                    mojo::PendingReceiver<mojom::ViewerHost> receiver) {
  if (auto stream = GetViewerStream(frame)) {
    ViewerHost::CreateForCurrentDocument(frame, std::move(stream),
                                         std::move(receiver));
  }
}

mojom::ViewerClient* GetViewerClient(Frame* embedder) {
  mojom::ViewerClient* client = nullptr;
  embedder->ForEachRenderFrameHostWithAction([&](Frame* frame) {
    if (frame == embedder) {
      return Frame::FrameIterationAction::kContinue;
    }
    if (auto* host = ViewerHost::GetForCurrentDocument(frame)) {
      client = host->client();
    }
    return client ? Frame::FrameIterationAction::kStop
                  : Frame::FrameIterationAction::kSkipChildren;
  });
  return client;
}

}  // namespace pdf
