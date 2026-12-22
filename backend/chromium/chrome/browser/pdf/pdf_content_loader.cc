// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/pdf/pdf_content_loader.h"

#include <optional>
#include <string>
#include <utility>

#include "base/check_op.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "chrome/browser/pdf/pdf_pref_names.h"
#include "chrome/browser/pdf/pdf_stream.h"
#include "chrome/browser/pdf/pdf_viewer_stream_manager.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/grit/pdf_resources.h"
#include "components/pdf/browser/plugin_response_writer.h"
#include "components/pdf/common/constants.h"
#include "components/pdf/common/pdf_util.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/document_user_data.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/url_loader_request_interceptor.h"
#include "content/public/browser/web_contents.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "net/base/net_errors.h"
#include "pdf/pdf_features.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "ui/base/resource/resource_bundle.h"
#include "url/gurl.h"

namespace pdf {
namespace {

// Determines whether the PDF viewer should use Skia renderer based on the
// user's choice, the enterprise policy and the finch experiment. The priority
// hierarchy is: enterprise policy > user choice > finch experiment.
bool ShouldEnableSkiaRenderer(content::WebContents* contents) {
  CHECK(contents);
  const PrefService* prefs =
      Profile::FromBrowserContext(contents->GetBrowserContext())->GetPrefs();

  // When the enterprise policy is set.
  if (prefs->IsManagedPreference(prefs::kPdfUseSkiaRendererEnabled)) {
    return prefs->GetBoolean(prefs::kPdfUseSkiaRendererEnabled);
  }

  //  When the enterprise policy is not set, use finch/feature flag choice.
  return base::FeatureList::IsEnabled(
      chrome_pdf::features::kPdfUseSkiaRenderer);
}

// Determines whether the PDF viewer should allow XFA forms based on the build
// flag, users' choice, the enterprise policy and the finch experiment. The
// priority hierarchy is: enterprise policy > user choice > finch experiment.
bool ShouldEnableXfaForms(content::WebContents* contents) {
  CHECK(contents);
  const PrefService* prefs =
      Profile::FromBrowserContext(contents->GetBrowserContext())->GetPrefs();

  // When the enterprise policy is set.
  if (prefs->IsManagedPreference(prefs::kPdfXfaFormsEnabled)) {
    return prefs->GetBoolean(prefs::kPdfXfaFormsEnabled);
  }

  //  When the enterprise policy is not set, use finch/feature flag choice.
  return base::FeatureList::IsEnabled(chrome_pdf::features::kPdfXfaSupport);
}

// A viewer may authorize exactly one child node to load the wrapper. Leave
// the reservation on that viewer document after consumption to reject replay.
class PendingContent final : public content::DocumentUserData<PendingContent> {
 public:
  base::WeakPtr<PdfStream> Take(content::FrameTreeNodeId child) {
    return child == child_ ? std::exchange(stream_, {}) : nullptr;
  }

 private:
  friend class content::DocumentUserData<PendingContent>;
  DOCUMENT_USER_DATA_KEY_DECL();

  PendingContent(content::RenderFrameHost* viewer,
                 content::FrameTreeNodeId child,
                 base::WeakPtr<PdfStream> stream)
      : DocumentUserData(viewer), child_(child), stream_(std::move(stream)) {}

  const content::FrameTreeNodeId child_;
  base::WeakPtr<PdfStream> stream_;
};

DOCUMENT_USER_DATA_KEY_IMPL(PendingContent);

std::optional<PluginResponseInfo> TakeResponse(
    content::FrameTreeNodeId node,
    const network::ResourceRequest& request) {
  if (request.mode != network::mojom::RequestMode::kNavigate) {
    return std::nullopt;
  }
  auto* contents = content::WebContents::FromFrameTreeNodeId(node);
  if (!contents) {
    return std::nullopt;
  }
  auto* manager = PdfViewerStreamManager::FromWebContents(contents);
  // The current RFH may change during navigation. Its parent document and
  // frame tree node are stable for the lifetime of the reservation.
  auto* child = contents->UnsafeFindFrameByFrameTreeNodeId(node);
  if (!child || !manager || !manager->IsPdfContentHost(child)) {
    return std::nullopt;
  }
  auto* viewer = child->GetParent();
  if (!viewer->IsActive() ||
      !IsPdfExtensionOrigin(viewer->GetLastCommittedOrigin())) {
    return std::nullopt;
  }
  auto* pending = PendingContent::GetForCurrentDocument(viewer);
  auto stream = pending ? pending->Take(node) : nullptr;
  if (!stream || request.url != stream->original_url() ||
      viewer->GetLastCommittedURL() != stream->handler_url() ||
      !stream->allow_javascript().has_value()) {
    return std::nullopt;
  }

  PluginResponseInfo info;
  info.background_color = GetPdfBackgroundColor();
  info.full_frame = !stream->embedded();
  info.allow_javascript = *stream->allow_javascript();
  info.use_skia = ShouldEnableSkiaRenderer(contents);
  info.allow_xfa_forms = ShouldEnableXfaForms(contents);
  info.coep_header = stream->coep_header();

  static const base::NoDestructor<std::string> injected_script(
      ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
          IDR_PDF_PDF_INTERNAL_PLUGIN_WRAPPER_ROLLUP_JS));

  info.stream_url = stream->stream_url();
  info.original_url = stream->original_url();
  info.injected_script = injected_script.get();
  return info;
}

void SendWrapper(std::optional<PluginResponseInfo> info,
                 const network::ResourceRequest& request,
                 mojo::PendingReceiver<network::mojom::URLLoader> receiver,
                 mojo::PendingRemote<network::mojom::URLLoaderClient> client) {
  if (!info || request.mode != network::mojom::RequestMode::kNavigate ||
      request.url != info->original_url) {
    mojo::Remote<network::mojom::URLLoaderClient>(std::move(client))
        ->OnComplete(
            network::URLLoaderCompletionStatus(net::ERR_BLOCKED_BY_CLIENT));
    return;
  }

  auto writer =
      std::make_unique<PluginResponseWriter>(*info, std::move(client));
  auto* raw_writer = writer.get();
  raw_writer->Start(base::BindOnce([](std::unique_ptr<PluginResponseWriter>) {},
                                   std::move(writer)));
}

class PdfContentInterceptor final
    : public content::URLLoaderRequestInterceptor {
 public:
  explicit PdfContentInterceptor(content::FrameTreeNodeId node) : node_(node) {}

  void MaybeCreateLoader(const network::ResourceRequest& request,
                         content::BrowserContext* browser_context,
                         LoaderCallback callback) override {
    std::move(callback).Run(
        base::BindOnce(&SendWrapper, TakeResponse(node_, request)));
  }

 private:
  const content::FrameTreeNodeId node_;
};

}  // namespace

std::optional<GURL> ClaimPdfContent(content::NavigationHandle& handle) {
  auto* viewer = handle.GetParentFrame();
  if (!viewer || !viewer->IsActive() ||
      !IsPdfExtensionOrigin(viewer->GetLastCommittedOrigin()) ||
      PendingContent::GetForCurrentDocument(viewer)) {
    return std::nullopt;
  }
  auto* manager = PdfViewerStreamManager::FromRenderFrameHost(viewer);
  if (!manager || !manager->IsPdfExtensionHost(viewer)) {
    return std::nullopt;
  }
  auto stream = manager->GetStreamContainer(viewer->GetParent());
  if (!stream || handle.GetURL() != stream->stream_url() ||
      !stream->allow_javascript().has_value() ||
      viewer->GetLastCommittedURL() != stream->handler_url()) {
    return std::nullopt;
  }
  PendingContent::CreateForCurrentDocument(viewer, handle.GetFrameTreeNodeId(),
                                           stream);
  return stream->original_url();
}

std::unique_ptr<content::URLLoaderRequestInterceptor>
CreatePdfContentInterceptor(content::FrameTreeNodeId node) {
  return std::make_unique<PdfContentInterceptor>(node);
}

}  // namespace pdf
