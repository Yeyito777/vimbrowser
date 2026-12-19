// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/renderer/pdf_viewer_bindings.h"

#include <memory>
#include <utility>

#include "base/command_line.h"
#include "components/pdf/common/constants.h"
#include "components/pdf/common/pdf_util.h"
#include "components/pdf/common/pdf_viewer.mojom.h"
#include "content/public/common/isolated_world_ids.h"
#include "content/public/common/url_constants.h"
#include "content/public/renderer/render_frame.h"
#include "content/public/renderer/render_frame_observer.h"
#include "mojo/public/cpp/bindings/generic_pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "services/network/public/mojom/cors_origin_pattern.mojom.h"
#include "third_party/blink/public/mojom/browser_interface_broker.mojom.h"
#include "third_party/blink/public/platform/browser_interface_broker_proxy.h"
#include "third_party/blink/public/platform/web_security_origin.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_security_policy.h"
#include "third_party/blink/public/web/web_v8_features.h"
#include "url/gurl.h"
#include "url/url_constants.h"
#include "v8/include/v8.h"

namespace pdf {
namespace {

bool IsViewerProcess() {
  static const bool viewer =
      base::CommandLine::ForCurrentProcess()->HasSwitch(kViewerProcess);
  return viewer;
}

// JS gets one endpoint for this document. It cannot request other frame or
// process interfaces, or use the broker again after a navigation.
class ViewerBroker final : public blink::mojom::BrowserInterfaceBroker {
 public:
  explicit ViewerBroker(content::RenderFrame* frame) {
    frame->GetBrowserInterfaceBroker().GetInterface(
        host_.InitWithNewPipeAndPassReceiver());
  }

 private:
  void GetInterface(mojo::GenericPendingReceiver receiver) override {
    auto host_receiver = receiver.As<mojom::ViewerHost>();
    if (host_receiver && host_) {
      mojo::FusePipes(std::move(host_receiver), std::move(host_));
    }
  }

  mojo::PendingRemote<mojom::ViewerHost> host_;
};

class ViewerBindings final : public content::RenderFrameObserver {
 public:
  explicit ViewerBindings(content::RenderFrame* frame)
      : RenderFrameObserver(frame) {}

 private:
  void DidCreateScriptContext(v8::Local<v8::Context> context,
                              int world_id) override {
    auto* frame = render_frame()->GetWebFrame();
    if (world_id != content::ISOLATED_WORLD_ID_GLOBAL || !frame->Parent() ||
        !IsPdfExtensionOrigin(frame->GetSecurityOrigin()) ||
        GURL(frame->GetDocument().Url()) != GURL(kViewerUrl) ||
        !blink::WebV8Features::IsSupported(context)) {
      return;
    }

    // The browser also checks the claimed response, frame tree and committed
    // document before binding ViewerHost. No ambient extension APIs exist.
    mojo::PendingRemote<blink::mojom::BrowserInterfaceBroker> broker;
    mojo::MakeSelfOwnedReceiver(std::make_unique<ViewerBroker>(render_frame()),
                                broker.InitWithNewPipeAndPassReceiver());
    blink::WebV8Features::AllowMojoJSForProcess();
    blink::WebV8Features::EnableMojoJSAndUseBroker(context, std::move(broker));
  }

  void OnDestruct() override { delete this; }
};

}  // namespace

void RegisterViewerScheme() {
  using blink::WebSecurityPolicy;
  using blink::WebString;
  auto scheme = WebString::FromASCII(kViewerScheme);
  WebSecurityPolicy::RegisterURLSchemeAsExtension(scheme);
  WebSecurityPolicy::RegisterURLSchemeAsNotAllowingJavascriptURLs(scheme);
  WebSecurityPolicy::RegisterURLSchemeAsCodeCacheWithHashing(scheme);
  WebSecurityPolicy::RegisterURLSchemeAsSupportingFetchAPI(scheme);
  // Preserve the file: fetch policy for local web documents.
  WebSecurityPolicy::RegisterURLSchemeAsSupportingFetchAPI(
      WebString::FromASCII(url::kFileScheme));

  // Only the viewer imports shared WebUI modules and styles.
  if (IsViewerProcess()) {
    WebSecurityPolicy::AddOriginAccessAllowListEntry(
        GURL(kViewerUrl), WebString::FromASCII(content::kChromeUIScheme),
        WebString::FromASCII(content::kChromeUIResourcesHost), 0,
        network::mojom::CorsDomainMatchMode::kDisallowSubdomains,
        network::mojom::CorsPortMatchMode::kAllowOnlySpecifiedPort,
        network::mojom::CorsOriginAccessMatchPriority::kDefaultPriority);
  }
}

void MaybeInstallViewerBindings(content::RenderFrame* frame) {
  if (IsViewerProcess() && !frame->IsMainFrame()) {
    new ViewerBindings(frame);
  }
}

}  // namespace pdf
