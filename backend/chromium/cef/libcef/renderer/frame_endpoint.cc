// Copyright 2026 The vimbrowser Authors. All rights reserved.

#include "cef/libcef/renderer/frame_endpoint.h"

#include <utility>

#include "base/functional/bind.h"
#include "cef/libcef/common/request_impl.h"
#include "cef/libcef/common/string_util.h"
#include "cef/libcef/renderer/blink_glue.h"
#include "content/public/renderer/render_frame.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_registry.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/platform/web_url_request.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_script_source.h"
#include "third_party/blink/public/web/web_view.h"

// static
void CefFrameEndpoint::Register(content::RenderFrame* frame) {
  // The frame owns this registry. No per-frame browser mirror, context
  // observer or blocking call to the UI thread is needed at navigation.
  frame->GetAssociatedInterfaceRegistry()
      ->AddInterface<cef::mojom::RenderFrame>(base::BindRepeating(
          [](content::RenderFrame* owner, Receiver receiver) {
            new CefFrameEndpoint(owner, std::move(receiver));
          },
          base::Unretained(frame)));
}

CefFrameEndpoint::CefFrameEndpoint(content::RenderFrame* frame,
                                   Receiver receiver)
    : content::RenderFrameObserver(frame),
      receiver_(this, std::move(receiver)) {
  // The frame can outlive a connection (for example in the back-forward
  // cache). Either event destroys the receiver and unregisters the observer.
  receiver_.set_disconnect_handler(
      base::BindOnce(&CefFrameEndpoint::OnDestruct, base::Unretained(this)));
}

CefFrameEndpoint::~CefFrameEndpoint() = default;

void CefFrameEndpoint::OnDestruct() {
  delete this;
}

void CefFrameEndpoint::ReadDocument(cef::mojom::DocumentFormat format,
                                    ReadDocumentCallback callback) {
  auto* frame = render_frame()->GetWebFrame();
  blink::WebString text;
  if (frame) {
    text = format == cef::mojom::DocumentFormat::kMarkup
               ? blink_glue::DumpDocumentMarkup(frame)
               : blink_glue::DumpDocumentText(frame);
  }
  std::move(callback).Run(string_util::CreateSharedMemoryRegion(text));
}

void CefFrameEndpoint::SendJavaScript(const std::u16string& code,
                                      const std::string& url,
                                      int32_t) {
  if (auto* frame = render_frame()->GetWebFrame()) {
    frame->ExecuteScript(
        blink::WebScriptSource(blink::WebString::FromUTF16(code), GURL(url)));
  }
}

void CefFrameEndpoint::LoadRequest(cef::mojom::RequestParamsPtr params) {
  if (auto* frame = render_frame()->GetWebFrame()) {
    blink::WebURLRequest request;
    CefRequestImpl::Get(params, request);
    blink_glue::StartNavigation(frame, request);
  }
}

void CefFrameEndpoint::MoveOrResizeStarted() {
  if (auto* frame = render_frame()->GetWebFrame()) {
    if (auto* view = frame->View()) {
      view->CancelPagePopup();
    }
  }
}
