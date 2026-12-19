// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/pdf/pdf_viewer_loader.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/containers/flat_map.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/memory/ref_counted_memory.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_view_util.h"
#include "base/task/thread_pool.h"
#include "chrome/browser/pdf/pdf_extension_util.h"
#include "chrome/browser/pdf/pdf_stream.h"
#include "chrome/browser/pdf/pdf_viewer_stream_manager.h"
#include "components/pdf/common/constants.h"
#include "components/pdf/common/pdf_util.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "net/base/mime_util.h"
#include "net/base/net_errors.h"
#include "net/http/http_response_headers.h"
#include "services/network/public/cpp/parsed_headers.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/self_deleting_url_loader_factory.h"
#include "services/network/public/cpp/url_loader_completion_status.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/base/template_expressions.h"

namespace pdf {
namespace {

using Client = network::mojom::URLLoaderClient;
using Factory = network::mojom::URLLoaderFactory;

// The pack is immutable. Paths are looked up literally, never resolved on disk.
// The generated resource map includes the "pdf/" resource directory.
class ViewerResources {
 public:
  ViewerResources() {
    for (const auto& entry : pdf_extension_util::GetResources()) {
      std::string_view path(entry.path);
      if (path.starts_with("pdf/")) {
        ids.emplace(path.substr(4), entry.id);
      }
    }
    ui::TemplateReplacementsFromDictionaryValue(
        pdf_extension_util::GetStrings(), &strings);
  }

  base::flat_map<std::string_view, int> ids;
  ui::TemplateReplacements strings;
};

const ViewerResources& Resources() {
  static const base::NoDestructor<ViewerResources> resources;
  return *resources;
}

// Run decompression and localized template expansion off the UI thread.
void SendResource(int id,
                  const GURL& url,
                  mojo::PendingRemote<Client> pending_client) {
  mojo::Remote<Client> client(std::move(pending_client));
  auto head = network::mojom::URLResponseHead::New();
  head->request_start = base::TimeTicks::Now();
  head->request_time = base::Time::Now();
  if (!net::GetWellKnownMimeTypeFromFile(
          base::FilePath::FromUTF8Unsafe(url.GetPath()), &head->mime_type)) {
    client->OnComplete(network::URLLoaderCompletionStatus(net::ERR_FAILED));
    return;
  }
  scoped_refptr<base::RefCountedMemory> data =
      ui::ResourceBundle::GetSharedInstance().LoadDataResourceBytes(id);
  if (!data) {
    client->OnComplete(network::URLLoaderCompletionStatus(net::ERR_FAILED));
    return;
  }
  const std::string& mime = head->mime_type;
  if (mime == "text/javascript" || mime == "application/javascript" ||
      mime == "text/html" || mime == "text/css") {
    const auto& strings = Resources().strings;
    std::string result;
    if (mime == "text/html" || mime == "text/css") {
      result = ui::ReplaceTemplateExpressions(base::as_string_view(*data),
                                               strings);
    } else if (!ui::ReplaceTemplateExpressionsInJS(
                   base::as_string_view(*data), strings, &result)) {
      client->OnComplete(network::URLLoaderCompletionStatus(net::ERR_FAILED));
      return;
    }
    data = base::MakeRefCounted<base::RefCountedString>(std::move(result));
    head->charset = "utf-8";
  }

  mojo::ScopedDataPipeProducerHandle producer;
  mojo::ScopedDataPipeConsumerHandle consumer;
  if (mojo::CreateDataPipe(data->size(), producer, consumer) != MOJO_RESULT_OK ||
      producer->WriteAllData(*data) != MOJO_RESULT_OK) {
    client->OnComplete(network::URLLoaderCompletionStatus(
        net::ERR_INSUFFICIENT_RESOURCES));
    return;
  }

  head->content_length = data->size();
  head->headers =
      base::MakeRefCounted<net::HttpResponseHeaders>("HTTP/1.1 200 OK");
  head->headers->AddHeader("Content-Length", base::NumberToString(data->size()));
  head->headers->AddHeader("Content-Type", mime);
  head->headers->AddHeader("X-Content-Type-Options", "nosniff");
  head->headers->AddHeader("Content-Security-Policy", kViewerCsp);
  head->parsed_headers = network::PopulateParsedHeaders(head->headers.get(), url);
  head->response_start = base::TimeTicks::Now();
  head->response_time = base::Time::Now();
  client->OnReceiveResponse(std::move(head), std::move(consumer), std::nullopt);
  network::URLLoaderCompletionStatus status(net::OK);
  status.encoded_data_length = data->size();
  status.encoded_body_length = data->size();
  status.decoded_body_length = data->size();
  client->OnComplete(status);
}

class ViewerLoader final : public network::SelfDeletingURLLoaderFactory {
 public:
  static mojo::PendingRemote<Factory> Create(base::WeakPtr<PdfStream> stream,
                                             bool navigation) {
    mojo::PendingRemote<Factory> remote;
    new ViewerLoader(std::move(stream), navigation,
                     remote.InitWithNewPipeAndPassReceiver());
    return remote;
  }

 private:
  ViewerLoader(base::WeakPtr<PdfStream> stream,
               bool navigation,
               mojo::PendingReceiver<Factory> receiver)
      : SelfDeletingURLLoaderFactory(std::move(receiver)),
        stream_(std::move(stream)),
        navigation_(navigation) {}

  void CreateLoaderAndStart(
      mojo::PendingReceiver<network::mojom::URLLoader> loader,
      int32_t request_id,
      uint32_t options,
      const network::ResourceRequest& request,
      mojo::PendingRemote<Client> client,
      const net::MutableNetworkTrafficAnnotationTag& traffic_annotation)
      override {
    auto id = Resolve(request);
    if (!id) {
      mojo::Remote<Client>(std::move(client))->OnComplete(
          network::URLLoaderCompletionStatus(net::ERR_ACCESS_DENIED));
      return;
    }
    base::ThreadPool::CreateSequencedTaskRunner(
        {base::MayBlock(), base::TaskPriority::USER_BLOCKING})
        ->PostTask(FROM_HERE, base::BindOnce(&SendResource, *id, request.url,
                                             std::move(client)));
  }

  std::optional<int> Resolve(const network::ResourceRequest& request) {
    const auto& url = request.url;
    if (!stream_ || request.method != "GET" || !url.SchemeIs(kViewerScheme) ||
        !IsPdfExtensionOrigin(url::Origin::Create(url)) ||
        url.has_username() || url.has_password()) {
      return std::nullopt;
    }
    if (navigation_) {
      if (request.mode != network::mojom::RequestMode::kNavigate ||
          url != stream_->handler_url()) {
        return std::nullopt;
      }
      stream_.reset();
    } else if (request.mode == network::mojom::RequestMode::kNavigate ||
               !request.request_initiator ||
               !IsPdfExtensionOrigin(*request.request_initiator) ||
               url.path() == "/index.html") {
      return std::nullopt;
    }
    const auto& ids = Resources().ids;
    auto it = ids.find(url.path().substr(1));
    return it == ids.end() ? std::nullopt : std::optional(it->second);
  }

  base::WeakPtr<PdfStream> stream_;
  const bool navigation_;
};

base::WeakPtr<PdfStream> GetStream(content::RenderFrameHost* frame,
                                   bool navigation) {
  if (!frame || !frame->GetParent() || !frame->GetParent()->IsActive()) {
    return nullptr;
  }
  auto* manager = PdfViewerStreamManager::FromRenderFrameHost(frame);
  if (!manager || !manager->IsPdfExtensionHost(frame) ||
      (navigation &&
       manager->DidPdfExtensionFinishNavigation(frame->GetParent()))) {
    return nullptr;
  }
  return manager->GetStreamContainer(frame->GetParent());
}

}  // namespace

mojo::PendingRemote<Factory> CreateViewerNavigationFactory(
    content::FrameTreeNodeId node) {
  auto* contents = content::WebContents::FromFrameTreeNodeId(node);
  auto* frame = contents ? contents->UnsafeFindFrameByFrameTreeNodeId(node)
                         : nullptr;
  // Return a denying factory even for an invalid frame. Never fall back to a
  // network request or an external protocol handler for this private scheme.
  return ViewerLoader::Create(GetStream(frame, true), true);
}

mojo::PendingRemote<Factory> CreateViewerResourceFactory(
    content::RenderFrameHost* frame) {
  auto stream = GetStream(frame, false);
  return stream ? ViewerLoader::Create(std::move(stream), false)
                : mojo::PendingRemote<Factory>();
}

}  // namespace pdf
