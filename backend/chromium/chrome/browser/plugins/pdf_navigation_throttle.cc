// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/plugins/pdf_navigation_throttle.h"

#include <string>
#include <utility>

#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/strings/escape.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/pdf/pdf_content_loader.h"
#include "chrome/browser/pdf/pdf_stream.h"
#include "chrome/browser/pdf/pdf_viewer_stream_manager.h"
#include "chrome/browser/plugins/pdf_viewer_policy.h"
#include "chrome/common/pdf_util.h"
#include "components/pdf/common/constants.h"
#include "components/pdf/common/pdf_util.h"
#include "content/public/browser/download_utils.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/weak_document_ptr.h"
#include "content/public/browser/web_contents.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"
#include "services/network/public/cpp/web_sandbox_flags.h"
#include "ui/base/page_transition_types.h"

namespace pdf {
namespace {

void NavigateToPlaceholder(
    content::WeakDocumentPtr document,
    const content::NavigationController::LoadURLParams& params) {
  auto* frame = document.AsRenderFrameHostIfValid();
  if (!frame || !frame->IsActive() || !frame->GetParent() ||
      frame->GetFrameTreeNodeId() != params.frame_tree_node_id) {
    return;
  }
  frame->GetController().LoadURLWithParams(params);
}

void NavigateToPdfContent(content::WeakDocumentPtr document,
                          content::OpenURLParams params) {
  auto* viewer = document.AsRenderFrameHostIfValid();
  if (!viewer || !viewer->IsActive()) {
    return;
  }
  // A vanished frame tree node can default to the main frame. Verify that
  // the reserved node is still a child of the very same viewer document.
  auto* contents = content::WebContents::FromRenderFrameHost(viewer);
  auto* child =
      contents->UnsafeFindFrameByFrameTreeNodeId(params.frame_tree_node_id);
  if (!child || child->GetParent() != viewer) {
    return;
  }
  params.source_site_instance = viewer->GetSiteInstance();
  viewer->GetController().LoadURLWithParams(
      content::NavigationController::LoadURLParams(params));
}

bool ShouldAllowPdfFrameNavigation(
    content::NavigationHandle* navigation_handle) {
  const auto& url = navigation_handle->GetURL();
  const bool viewer_request = url.SchemeIs(pdf::kViewerScheme);
  auto* pdf_viewer_stream_manager =
      pdf::PdfViewerStreamManager::FromWebContents(
          navigation_handle->GetWebContents());
  if (!pdf_viewer_stream_manager) {
    return !viewer_request;
  }

  auto* parent_frame = navigation_handle->GetParentFrame();
  CHECK(parent_frame);
  auto frame_tree_node_id = navigation_handle->GetFrameTreeNodeId();
  auto stream = pdf_viewer_stream_manager->GetStreamContainer(parent_frame);

  // The manager is the only creator of the viewer frame. Web navigations,
  // including those in another child of the PDF embedder, cannot enter it.
  if (viewer_request) {
    return stream && !navigation_handle->IsRendererInitiated() &&
           pdf_viewer_stream_manager->IsPdfExtensionFrameTreeNodeId(
               parent_frame, frame_tree_node_id) &&
           !pdf_viewer_stream_manager->DidPdfExtensionFinishNavigation(
               parent_frame) &&
           url == stream->handler_url();
  }

  if (stream) {
    return !pdf_viewer_stream_manager->IsPdfExtensionFrameTreeNodeId(
        parent_frame, frame_tree_node_id);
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

  // Unrelated children use normal navigation. Only the browser restart may
  // navigate the PDF content frame to the original URL, exactly once.
  return !pdf_viewer_stream_manager->IsPdfContentFrameTreeNodeId(
             grandparent_frame, frame_tree_node_id) ||
         (navigation_handle->IsPdf() &&
          !pdf_viewer_stream_manager->DidPdfContentNavigate(
              grandparent_frame) &&
          url == stream->original_url());
}

}  // namespace

PdfNavigationThrottle::PdfNavigationThrottle(
    content::NavigationThrottleRegistry& registry)
    : content::NavigationThrottle(registry) {}

PdfNavigationThrottle::~PdfNavigationThrottle() = default;

const char* PdfNavigationThrottle::GetNameForLogging() {
  return "PdfNavigationThrottle";
}

content::NavigationThrottle::ThrottleCheckResult
PdfNavigationThrottle::WillStartRequest() {
  auto* handle = navigation_handle();
  const bool viewer_request = handle->GetURL().SchemeIs(kViewerScheme);
  if (handle->IsInMainFrame()) {
    return viewer_request ? BLOCK_REQUEST : PROCEED;
  }

  if (viewer_request) {
    if (auto original = ClaimPdfContent(*handle)) {
      auto* viewer = handle->GetParentFrame();
      auto params = content::OpenURLParams::FromNavigationHandle(handle);
      params.url = std::move(*original);
      params.transition = ui::PAGE_TRANSITION_AUTO_SUBFRAME;
      params.is_renderer_initiated = false;
      params.is_pdf = true;
      // Never hold the SiteInstance past BrowserContext teardown. Restore it
      // from the live viewer when the navigation resumes (crbug.com/1382761).
      DCHECK_EQ(params.source_site_instance, viewer->GetSiteInstance());
      params.source_site_instance.reset();
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(&NavigateToPdfContent, viewer->GetWeakDocumentPtr(),
                         std::move(params)));
      return CANCEL_AND_IGNORE;
    }
  }
  return ShouldAllowPdfFrameNavigation(handle) ? PROCEED : BLOCK_REQUEST;
}

content::NavigationThrottle::ThrottleCheckResult
PdfNavigationThrottle::WillProcessResponse() {
  auto* handle = navigation_handle();
  const auto* headers = handle->GetResponseHeaders();
  std::string mime_type;
  if (!headers || !headers->GetMimeType(&mime_type) ||
      mime_type != kPDFMimeType) {
    return PROCEED;
  }

  auto* contents = handle->GetWebContents();
  // Refuse every sandboxed inline PDF, including fenced frames. There is
  // no intercepted stream for a download.
  if ((handle->SandboxFlagsToCommit() &
       network::mojom::WebSandboxFlags::kPlugins) !=
      network::mojom::WebSandboxFlags::kNone) {
    auto* manager = PdfViewerStreamManager::FromWebContents(contents);
    auto node = handle->GetFrameTreeNodeId();
    if (manager && manager->ContainsUnclaimedStreamInfo(node)) {
      manager->DeleteUnclaimedStreamInfo(node);
      return ThrottleCheckResult(CANCEL, net::ERR_BLOCKED_BY_CLIENT);
    }
  }

  auto* context = contents->GetBrowserContext();
  if (handle->IsInMainFrame() ||
      content::download_utils::MustDownload(context, handle->GetURL(), headers,
                                            mime_type) ||
      ShouldHandlePdf(context)) {
    return PROCEED;
  }
  LoadPlaceholderHTML();
  return CANCEL_AND_IGNORE;
}

void PdfNavigationThrottle::LoadPlaceholderHTML() {
  auto* frame = content::RenderFrameHost::FromID(
      navigation_handle()->GetPreviousRenderFrameHostId());
  if (!frame || !frame->GetParent()) {
    return;
  }

  ReportPDFLoadStatus(PDFLoadStatus::kLoadedIframePdfWithNoPdfViewer);
  content::NavigationController::LoadURLParams params(
      content::OpenURLParams::FromNavigationHandle(navigation_handle()));
  const std::string html = GetPDFPlaceholderHTML(navigation_handle()->GetURL());
  params.url = GURL("data:text/html," + base::EscapePath(html));
  params.transition_type = ui::PAGE_TRANSITION_AUTO_SUBFRAME;

  // Alloy's OpenURLFromTab navigates the main frame. Instead, target the
  // original subframe after the intercepted navigation has unwound. A missing
  // node would default to the main frame, so revalidate the document first.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&NavigateToPlaceholder, frame->GetWeakDocumentPtr(),
                     std::move(params)));
}

}  // namespace pdf
