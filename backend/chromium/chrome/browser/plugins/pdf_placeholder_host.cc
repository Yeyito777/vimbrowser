// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/plugins/pdf_placeholder_host.h"

#include <memory>
#include <utility>

#include "components/download/public/common/download_url_parameters.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/child_process_security_policy.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/referrer.h"
#include "net/traffic_annotation/network_traffic_annotation.h"

DOCUMENT_USER_DATA_KEY_IMPL(PdfPlaceholderHost);

// static
void PdfPlaceholderHost::Bind(
    content::RenderFrameHost* frame,
    mojo::PendingAssociatedReceiver<chrome::mojom::PdfPlaceholderHost> receiver) {
  if (!frame->IsActive()) {
    return;
  }
  auto* host = GetOrCreateForCurrentDocument(frame);
  host->receivers_.Add(host, std::move(receiver));
}

PdfPlaceholderHost::PdfPlaceholderHost(content::RenderFrameHost* frame)
    : DocumentUserData(frame) {}

PdfPlaceholderHost::~PdfPlaceholderHost() = default;

void PdfPlaceholderHost::OpenPDF(const GURL& url) {
  auto& frame = render_frame_host();
  if (!frame.IsActive() ||
      !content::ChildProcessSecurityPolicy::GetInstance()->CanRequestURL(
          frame.GetProcess()->GetDeprecatedID(), url)) {
    return;
  }

  auto* contents = content::WebContents::FromRenderFrameHost(&frame);
  const auto referrer = content::Referrer::SanitizeForRequest(
      url, content::Referrer(contents->GetLastCommittedURL(),
                             network::mojom::ReferrerPolicy::kDefault));

  net::NetworkTrafficAnnotationTag traffic_annotation =
      net::DefineNetworkTrafficAnnotation("pdf_plugin_placeholder", R"(
        semantics {
          sender: "PDF Plugin Placeholder"
          description:
            "When the PDF Viewer is unavailable, a placeholder is shown for "
            "embedded PDFs. This placeholder allows the user to download and "
            "open the PDF file via a button."
          trigger:
            "The user clicks the 'View PDF' button in the PDF placeholder."
          data: "None."
          destination: WEBSITE
        }
        policy {
          cookies_allowed: NO
          setting:
            "This feature can be disabled via 'Download PDF files instead of "
            "automatically opening them in Chrome' in settings under content. "
            "The feature is disabled by default."
          chrome_policy {
            AlwaysOpenPdfExternally {
              AlwaysOpenPdfExternally: false
            }
          }
        })");
  std::unique_ptr<download::DownloadUrlParameters> params =
      frame.CreateDownloadUrlParameters(url, traffic_annotation);
  params->set_referrer(referrer.url);
  params->set_referrer_policy(
      content::Referrer::ReferrerPolicyForUrlRequest(referrer.policy));

  contents->GetBrowserContext()->GetDownloadManager()->DownloadUrl(
      std::move(params));
}
