// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/renderer/pdf_embeds.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "components/pdf/common/constants.h"
#include "components/pdf/common/pdf_util.h"
#include "content/public/renderer/render_frame.h"
#include "gin/dictionary.h"
#include "gin/object_template_builder.h"
#include "third_party/blink/public/common/tokens/tokens.h"
#include "third_party/blink/public/platform/scheduler/web_agent_group_scheduler.h"
#include "third_party/blink/public/platform/web_security_origin.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_element.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "url/origin.h"
#include "v8/include/v8.h"

namespace pdf {

class PdfEmbeds::Embed {
 public:
  Embed(const blink::WebElement& element, const GURL& url)
      : element_(element), url_(url) {}

  bool Matches(const blink::WebElement& element) const {
    return element_ == element;
  }
  const GURL& url() const { return url_; }
  int32_t id() const { return id_; }

  v8::Local<v8::Object> GetObject(v8::Isolate* isolate) {
    if (object_.IsEmpty()) {
      auto object = gin::ObjectTemplateBuilder(isolate)
                        .SetMethod("postMessage",
                                   base::BindRepeating(
                                       &Embed::PostMessage,
                                       weak_factory_.GetWeakPtr(), isolate))
                        .Build()
                        ->NewInstance(isolate->GetCurrentContext())
                        .ToLocalChecked();
      object_.Reset(isolate, object);
    }
    return object_.Get(isolate);
  }

  bool Activate(int32_t id) {
    auto* content = blink::WebFrame::FromFrameOwnerElement(element_);
    auto* viewer = content ? content->FirstChild() : nullptr;
    if (!viewer || content->Parent() != element_.GetDocument().GetFrame() ||
        !IsPdfExtensionOrigin(viewer->GetSecurityOrigin())) {
      return false;
    }
    id_ = id;
    content_token_ = content->GetFrameToken();
    viewer_token_ = viewer->GetFrameToken();

    // Serializing a posted value may run page code and remove this element.
    auto self = weak_factory_.GetWeakPtr();
    auto pending = std::move(pending_);
    auto* source = element_.GetDocument().GetFrame();
    if (source && !pending.empty()) {
      auto* isolate = source->GetAgentGroupScheduler()->Isolate();
      v8::HandleScope scope(isolate);
      for (const auto& message : pending) {
        if (!self) {
          break;
        }
        self->PostMessage(isolate, message.Get(isolate));
      }
    }
    return true;
  }

 private:
  void PostMessage(v8::Isolate* isolate, v8::Local<v8::Value> message) {
    if (!id_) {
      pending_.emplace_back(isolate, message);
      return;
    }
    auto* source = element_.GetDocument().GetFrame();
    auto* content = blink::WebFrame::FromFrameOwnerElement(element_);
    auto* viewer = content ? content->FirstChild() : nullptr;
    if (!source || !viewer || content->Parent() != source ||
        content->GetFrameToken() != content_token_ ||
        viewer->GetFrameToken() != viewer_token_ ||
        !IsPdfExtensionOrigin(viewer->GetSecurityOrigin())) {
      return;
    }
    v8::Context::Scope context_scope(source->MainWorldScriptContext());
    auto window = viewer->GlobalProxy(isolate);
    v8::Local<v8::Function> post;
    if (!gin::Dictionary(isolate, window).Get("postMessage", &post)) {
      return;
    }
    // A queued message must never be delivered to a replacement web document.
    v8::Local<v8::Value> args[] = {message,
                                   gin::StringToV8(isolate, kViewerUrl)};
    source->CallFunctionEvenIfScriptDisabled(post, window, std::size(args),
                                             args);
  }

  blink::WebElement element_;
  const GURL url_;
  int32_t id_ = 0;
  blink::FrameToken content_token_;
  blink::FrameToken viewer_token_;
  v8::Global<v8::Object> object_;
  std::vector<v8::Global<v8::Value>> pending_;
  base::WeakPtrFactory<Embed> weak_factory_{this};
};

PdfEmbeds::PdfEmbeds(content::RenderFrame* frame)
    : RenderFrameObserver(frame), RenderFrameObserverTracker(frame) {}
PdfEmbeds::~PdfEmbeds() = default;

PdfEmbeds* PdfEmbeds::GetOrCreate(content::RenderFrame* frame) {
  auto* existing = Get(frame);
  return existing ? existing : new PdfEmbeds(frame);
}

void PdfEmbeds::Bind(
    content::RenderFrame* frame,
    mojo::PendingAssociatedReceiver<chrome::mojom::PdfEmbeds> receiver) {
  auto* embeds = GetOrCreate(frame);
  embeds->receivers_.Add(embeds, std::move(receiver));
}

void PdfEmbeds::Track(content::RenderFrame* frame,
                      const blink::WebElement& element,
                      const GURL& url) {
  auto& embeds = GetOrCreate(frame)->embeds_;
  for (auto& embed : embeds) {
    if (embed->Matches(element)) {
      if (!embed->url().EqualsIgnoringRef(url)) {
        embed = std::make_unique<Embed>(element, url);
      }
      return;
    }
  }
  embeds.push_back(std::make_unique<Embed>(element, url));
}

v8::Local<v8::Object> PdfEmbeds::GetScriptableObject(
    const blink::WebElement& element,
    v8::Isolate* isolate) {
  auto* source = element.GetDocument().GetFrame();
  if (source) {
    if (auto* embeds = Get(content::RenderFrame::FromWebFrame(source))) {
      for (auto& embed : embeds->embeds_) {
        if (embed->Matches(element)) {
          return embed->GetObject(isolate);
        }
      }
    }
  }
  return {};
}

void PdfEmbeds::DidLoad(int32_t instance_id, const GURL& url) {
  for (auto& embed : embeds_) {
    if (!embed->id() && embed->url().EqualsIgnoringRef(url) &&
        embed->Activate(instance_id)) {
      return;
    }
  }
}

void PdfEmbeds::Destroy(int32_t instance_id) {
  std::erase_if(embeds_, [instance_id](const auto& embed) {
    return embed->id() == instance_id;
  });
}

void PdfEmbeds::ReadyToCommitNavigation(blink::WebDocumentLoader*) {
  receivers_.Clear();
  embeds_.clear();
}

void PdfEmbeds::OnDestruct() {
  delete this;
}

}  // namespace pdf
