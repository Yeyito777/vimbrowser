// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/plugins/pdf_iframe_navigation_throttle.h"

#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/strings/escape.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/plugins/pdf_viewer_policy.h"
#include "chrome/common/pdf_util.h"
#include "components/pdf/common/constants.h"
#include "components/pdf/common/pdf_util.h"
#include "content/public/browser/download_utils.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/weak_document_ptr.h"
#include "net/http/http_response_headers.h"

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

}  // namespace

PDFIFrameNavigationThrottle::PDFIFrameNavigationThrottle(
    content::NavigationThrottleRegistry& registry)
    : content::NavigationThrottle(registry) {}

PDFIFrameNavigationThrottle::~PDFIFrameNavigationThrottle() = default;

const char* PDFIFrameNavigationThrottle::GetNameForLogging() {
  return "PDFIFrameNavigationThrottle";
}

// static
void PDFIFrameNavigationThrottle::MaybeCreateAndAdd(
    content::NavigationThrottleRegistry& registry) {
  if (registry.GetNavigationHandle().IsInMainFrame())
    return;

  registry.AddThrottle(std::make_unique<PDFIFrameNavigationThrottle>(registry));
}

content::NavigationThrottle::ThrottleCheckResult
PDFIFrameNavigationThrottle::WillProcessResponse() {
  const net::HttpResponseHeaders* response_headers =
      navigation_handle()->GetResponseHeaders();
  if (!response_headers)
    return content::NavigationThrottle::PROCEED;

  std::string mime_type;
  response_headers->GetMimeType(&mime_type);
  if (mime_type != pdf::kPDFMimeType) {
    return content::NavigationThrottle::PROCEED;
  }

  // We MUST download responses marked as attachments rather than showing
  // a placeholder.
  if (content::download_utils::MustDownload(
          navigation_handle()->GetWebContents()->GetBrowserContext(),
          navigation_handle()->GetURL(), response_headers, mime_type)) {
    return content::NavigationThrottle::PROCEED;
  }

  if (pdf::ShouldHandlePdf(
          navigation_handle()->GetWebContents()->GetBrowserContext())) {
    return content::NavigationThrottle::PROCEED;
  }

  LoadPlaceholderHTML();
  return content::NavigationThrottle::CANCEL_AND_IGNORE;
}

void PDFIFrameNavigationThrottle::LoadPlaceholderHTML() {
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
      FROM_HERE, base::BindOnce(&NavigateToPlaceholder,
                                frame->GetWeakDocumentPtr(), std::move(params)));
}
