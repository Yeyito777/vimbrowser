// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/pdf/chrome_pdf_stream_delegate.h"

#include <optional>
#include <string>
#include <utility>

#include "base/check_op.h"
#include "base/feature_list.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "chrome/browser/pdf/pdf_pref_names.h"
#include "chrome/browser/pdf/pdf_stream.h"
#include "chrome/browser/pdf/pdf_viewer_stream_manager.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/grit/pdf_resources.h"
#include "components/pdf/browser/pdf_stream_delegate.h"
#include "components/pdf/common/pdf_util.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/document_user_data.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/web_contents.h"
#include "pdf/pdf_features.h"
#include "ui/base/resource/resource_bundle.h"
#include "url/gurl.h"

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

// Associates a `pdf::PdfStreamDelegate::StreamInfo` with the PDF extension's
// or Print Preview's `blink::Document`.
// `ChromePdfStreamDelegate::MapToOriginalUrl()` initializes this in
// `PdfNavigationThrottle`, and then `ChromePdfStreamDelegate::GetStreamInfo()`
// returns the stashed result to `PdfURLLoaderRequestInterceptor`.
class StreamInfoHelper : public content::DocumentUserData<StreamInfoHelper> {
 public:
  std::optional<pdf::PdfStreamDelegate::StreamInfo> TakeStreamInfo() {
    return std::move(stream_info_);
  }

 private:
  friend class content::DocumentUserData<StreamInfoHelper>;
  DOCUMENT_USER_DATA_KEY_DECL();

  StreamInfoHelper(content::RenderFrameHost* embedder_frame,
                   pdf::PdfStreamDelegate::StreamInfo stream_info)
      : content::DocumentUserData<StreamInfoHelper>(embedder_frame),
        stream_info_(std::move(stream_info)) {}

  std::optional<pdf::PdfStreamDelegate::StreamInfo> stream_info_;
};

DOCUMENT_USER_DATA_KEY_IMPL(StreamInfoHelper);

}  // namespace

ChromePdfStreamDelegate::ChromePdfStreamDelegate() = default;
ChromePdfStreamDelegate::~ChromePdfStreamDelegate() = default;

std::optional<GURL> ChromePdfStreamDelegate::MapToOriginalUrl(
    content::NavigationHandle& navigation_handle) {
  // The embedder frame's `Document` is used to store `StreamInfoHelper`.
  content::RenderFrameHost* embedder_frame = navigation_handle.GetParentFrame();

  StreamInfoHelper* helper =
      StreamInfoHelper::GetForCurrentDocument(embedder_frame);
  if (helper) {
    // PDF viewer and Print Preview only do this once per `blink::Document`.
    return std::nullopt;
  }

  auto* manager =
      pdf::PdfViewerStreamManager::FromRenderFrameHost(embedder_frame);
  if (!manager || !manager->IsPdfExtensionHost(embedder_frame) ||
      !IsPdfExtensionOrigin(embedder_frame->GetLastCommittedOrigin())) {
    return std::nullopt;
  }
  auto stream = manager->GetStreamContainer(embedder_frame->GetParent());
  const GURL& stream_url = navigation_handle.GetURL();
  if (!stream || stream->stream_url() != stream_url ||
      !stream->allow_javascript().has_value() ||
      embedder_frame->GetLastCommittedURL() != stream->handler_url()) {
    return std::nullopt;
  }

  auto* contents = navigation_handle.GetWebContents();
  const GURL& original_url = stream->original_url();
  StreamInfo info;
  info.background_color = GetPdfBackgroundColor();
  info.full_frame = !stream->embedded();
  info.allow_javascript = *stream->allow_javascript();
  info.use_skia = ShouldEnableSkiaRenderer(contents);
  info.allow_xfa_forms = ShouldEnableXfaForms(contents);
  info.coep_header = stream->coep_header();

  static const base::NoDestructor<std::string> injected_script(
      ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
          IDR_PDF_PDF_INTERNAL_PLUGIN_WRAPPER_ROLLUP_JS));

  info.stream_url = stream_url;
  info.original_url = original_url;
  info.injected_script = injected_script.get();

  StreamInfoHelper::CreateForCurrentDocument(embedder_frame, std::move(info));
  return original_url;
}

std::optional<pdf::PdfStreamDelegate::StreamInfo>
ChromePdfStreamDelegate::GetStreamInfo(
    content::RenderFrameHost* embedder_frame) {
  if (!embedder_frame) {
    return std::nullopt;
  }

  StreamInfoHelper* helper =
      StreamInfoHelper::GetForCurrentDocument(embedder_frame);
  if (!helper) {
    return std::nullopt;
  }

  // Only the call immediately following `MapToOriginalUrl()` requires a valid
  // `StreamInfo`; subsequent calls should just get nothing.
  return helper->TakeStreamInfo();
}

bool ChromePdfStreamDelegate::MaybeDeleteSandboxedStream(
    content::FrameTreeNodeId frame_tree_node_id) {
  auto* web_contents =
      content::WebContents::FromFrameTreeNodeId(frame_tree_node_id);
  if (!web_contents) {
    return false;
  }

  // Only delete if a stream exists. The stream should always be unclaimed,
  // since the navigation hasn't committed.
  auto* pdf_viewer_stream_manager =
      pdf::PdfViewerStreamManager::FromWebContents(web_contents);
  if (!pdf_viewer_stream_manager ||
      !pdf_viewer_stream_manager->ContainsUnclaimedStreamInfo(
          frame_tree_node_id)) {
    return false;
  }

  pdf_viewer_stream_manager->DeleteUnclaimedStreamInfo(frame_tree_node_id);
  return true;
}

bool ChromePdfStreamDelegate::ShouldAllowPdfFrameNavigation(
    content::NavigationHandle* navigation_handle) {
  // Blocks any non-setup navigations in the PDF extension frame and the PDF
  // content frame.

  auto* pdf_viewer_stream_manager =
      pdf::PdfViewerStreamManager::FromWebContents(
          navigation_handle->GetWebContents());
  if (!pdf_viewer_stream_manager) {
    return true;
  }

  // The parent frame should always exist after main frame navigations are
  // filtered out in `PdfNavigationThrottle::WillStartRequest()`. The
  // parent frame could be the PDF extension frame, PDF embedder frame, or an
  // unrelated frame.
  content::RenderFrameHost* parent_frame = navigation_handle->GetParentFrame();
  CHECK(parent_frame);

  const GURL& url = navigation_handle->GetURL();

  // If `parent_frame` is the PDF embedder frame and thus has an
  // `pdf::PdfStream`, then the current frame could be the PDF
  // extension frame.
  base::WeakPtr<pdf::PdfStream> stream =
      pdf_viewer_stream_manager->GetStreamContainer(parent_frame);
  content::FrameTreeNodeId frame_tree_node_id =
      navigation_handle->GetFrameTreeNodeId();
  if (stream) {
    // Allow navigations for unrelated frames, which might be injected by
    // unrelated extensions. Only allow the PDF extension frame to navigate to
    // the extension URL once.
    return !pdf_viewer_stream_manager->IsPdfExtensionFrameTreeNodeId(
               parent_frame, frame_tree_node_id) ||
           (!pdf_viewer_stream_manager->DidPdfExtensionFinishNavigation(
                parent_frame) &&
            url == stream->handler_url());
  }

  // If this navigation is for a PDF content frame, then there should be a
  // grandparent frame (the PDF embedder frame) with a stream container. If this
  // navigation is unrelated to PDFs, then there may or may not be a grandparent
  // frame, and there will not be a stream container. In that case, the
  // navigation should not be blocked.
  content::RenderFrameHost* grandparent_frame = parent_frame->GetParent();
  if (!grandparent_frame) {
    return true;
  }
  stream = pdf_viewer_stream_manager->GetStreamContainer(grandparent_frame);
  if (!stream) {
    return true;
  }

  // Allow navigations for unrelated frames, which might be injected by
  // unrelated extensions. Only allow the PDF content frame to navigate to the
  // original PDF URL once.
  return !pdf_viewer_stream_manager->IsPdfContentFrameTreeNodeId(
             grandparent_frame, frame_tree_node_id) ||
         (!pdf_viewer_stream_manager->DidPdfContentNavigate(
              grandparent_frame) &&
          url == stream->original_url());
}
