// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/chrome_content_browser_client.h"

#include <memory>
#include <tuple>
#include <utility>

#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "base/unguessable_token.h"
#include "base/uuid.h"
#include "chrome/browser/pdf/pdf_stream.h"
#include "chrome/browser/pdf/pdf_viewer_stream_manager.h"
#include "chrome/browser/plugins/pdf_viewer_policy.h"
#include "chrome/browser/preloading/prefetch/no_state_prefetch/chrome_no_state_prefetch_contents_delegate.h"
#include "components/grit/components_resources.h"
#include "components/no_state_prefetch/browser/no_state_prefetch_contents.h"
#include "components/pdf/common/constants.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "net/http/http_response_headers.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/content_security_policy.mojom.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/blink/public/mojom/loader/transferrable_url_loader.mojom.h"
#include "ui/base/resource/resource_bundle.h"

namespace {

void ClearAllButFrameAncestors(network::mojom::URLResponseHead* response_head) {
  response_head->headers->RemoveHeader("Content-Security-Policy");
  response_head->headers->RemoveHeader("Content-Security-Policy-Report-Only");

  if (!response_head->parsed_headers) {
    return;
  }

  std::vector<network::mojom::ContentSecurityPolicyPtr>& csp =
      response_head->parsed_headers->content_security_policy;
  std::vector<network::mojom::ContentSecurityPolicyPtr> cleared;

  for (auto& policy : csp) {
    auto frame_ancestors = policy->directives.find(
        network::mojom::CSPDirectiveName::FrameAncestors);
    if (frame_ancestors == policy->directives.end()) {
      continue;
    }

    auto cleared_policy = network::mojom::ContentSecurityPolicy::New();
    cleared_policy->self_origin = std::move(policy->self_origin);
    cleared_policy->header = std::move(policy->header);
    cleared_policy->header->header_value = "";
    cleared_policy
        ->directives[network::mojom::CSPDirectiveName::FrameAncestors] =
        std::move(frame_ancestors->second);

    auto raw_frame_ancestors = policy->raw_directives.find(
        network::mojom::CSPDirectiveName::FrameAncestors);
    if (raw_frame_ancestors == policy->raw_directives.end()) {
      DCHECK(false);
    } else {
      cleared_policy->header->header_value =
          "frame-ancestors " + raw_frame_ancestors->second;
      response_head->headers->AddHeader(
          cleared_policy->header->type ==
                  network::mojom::ContentSecurityPolicyType::kEnforce
              ? "Content-Security-Policy"
              : "Content-Security-Policy-Report-Only",
          cleared_policy->header->header_value);
      cleared_policy
          ->raw_directives[network::mojom::CSPDirectiveName::FrameAncestors] =
          std::move(raw_frame_ancestors->second);
    }

    cleared.push_back(std::move(cleared_policy));
  }

  csp.swap(cleared);
}

}  // namespace

content::ContentBrowserClient::PdfResponseAction
ChromeContentBrowserClient::HandlePdfResponse(
    content::NavigationHandle& navigation,
    network::mojom::URLResponseHead& head,
    network::mojom::URLLoaderClientEndpoints& endpoints,
    mojo::ScopedDataPipeConsumerHandle& body) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto* contents = navigation.GetWebContents();
  const auto& url = navigation.GetURL();
  if (!pdf::CanHandleResponse(contents->GetBrowserContext(), url,
                              head.mime_type)) {
    return PdfResponseAction::kDownload;
  }
  // Classification of an internal MIME type or an empty type with a PDF
  // suffix does not authorize a stream. Only an actual PDF gets a viewer.
  if (head.mime_type != pdf::kPDFMimeType) {
    return PdfResponseAction::kContinue;
  }

  const auto node = navigation.GetFrameTreeNodeId();
  if (contents->IsPrerenderedFrame(node)) {
    return PdfResponseAction::kBlock;
  }
  if (auto* prefetch =
          prerender::ChromeNoStatePrefetchContentsDelegate::FromWebContents(
              contents)) {
    prefetch->Destroy(prerender::FINAL_STATUS_DOWNLOAD);
    return PdfResponseAction::kBlock;
  }

  // The server CSP describes the PDF, not the browser's generated embedder.
  // Preserve frame-ancestors for AncestorThrottle (crbug.com/40328564).
  if (head.headers) {
    ClearAllButFrameAncestors(&head);
  }

  const std::string internal_id = base::UnguessableToken::Create().ToString();
  const std::string payload = base::ReplaceStringPlaceholders(
      ui::ResourceBundle::GetSharedInstance().LoadDataResourceString(
          IDR_PDF_EMBEDDER_HTML),
      {internal_id, pdf::kPDFMimeType, internal_id}, nullptr);

  mojo::ScopedDataPipeProducerHandle producer_handle;
  mojo::ScopedDataPipeConsumerHandle consumer_handle;
  if (mojo::CreateDataPipe(payload.size(), producer_handle, consumer_handle) !=
          MOJO_RESULT_OK ||
      producer_handle->WriteAllData(base::as_byte_span(payload)) !=
          MOJO_RESULT_OK) {
    return PdfResponseAction::kBlock;
  }

  // The browser owns both ends of the handoff. Transfer the original response
  // intact to the one-use stream before completing the generated HTML body.
  auto loader = blink::mojom::TransferrableURLLoader::New();
  loader->url =
      GURL(pdf::kViewerUrl)
          .Resolve(base::Uuid::GenerateRandomV4().AsLowercaseString());
  loader->url_loader = std::move(endpoints.url_loader);
  loader->url_loader_client = std::move(endpoints.url_loader_client);
  loader->body = std::move(body);
  loader->head = head.Clone();
  if (head.headers) {
    loader->head->headers = base::MakeRefCounted<net::HttpResponseHeaders>(
        head.headers->raw_headers());
  }
  loader->head->intercepted_by_plugin = true;

  // Only the original body needs decoding. The new endpoints deliver a
  // single successful completion for the unencoded embedder.
  head.client_side_content_decoding_types.clear();
  body = std::move(consumer_handle);
  std::ignore = endpoints.url_loader.InitWithNewPipeAndPassReceiver();
  mojo::Remote<network::mojom::URLLoaderClient> client;
  endpoints.url_loader_client = client.BindNewPipeAndPassReceiver();
  network::URLLoaderCompletionStatus status(net::OK);
  status.decoded_body_length = base::checked_cast<int64_t>(payload.size());
  client->OnComplete(status);

  pdf::PdfViewerStreamManager::Create(contents);
  pdf::PdfViewerStreamManager::FromWebContents(contents)->AttachStream(
      navigation, std::make_unique<pdf::PdfStream>(!navigation.IsInMainFrame(),
                                                   std::move(loader), url));
  return PdfResponseAction::kContinue;
}
