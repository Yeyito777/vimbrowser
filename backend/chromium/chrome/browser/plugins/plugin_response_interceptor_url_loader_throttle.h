// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PLUGINS_PLUGIN_RESPONSE_INTERCEPTOR_URL_LOADER_THROTTLE_H_
#define CHROME_BROWSER_PLUGINS_PLUGIN_RESPONSE_INTERCEPTOR_URL_LOADER_THROTTLE_H_

#include "content/public/browser/frame_tree_node_id.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "third_party/blink/public/common/loader/url_loader_throttle.h"

// Converts an inline application/pdf response to an isolated viewer embedder
// and transfers the original loader to the PDF stream manager.
class PluginResponseInterceptorURLLoaderThrottle
    : public blink::URLLoaderThrottle {
 public:
  PluginResponseInterceptorURLLoaderThrottle(
      network::mojom::RequestDestination request_destination,
      content::FrameTreeNodeId frame_tree_node_id);

  PluginResponseInterceptorURLLoaderThrottle(
      const PluginResponseInterceptorURLLoaderThrottle&) = delete;
  PluginResponseInterceptorURLLoaderThrottle& operator=(
      const PluginResponseInterceptorURLLoaderThrottle&) = delete;

  ~PluginResponseInterceptorURLLoaderThrottle() override;

 private:
  // blink::URLLoaderThrottle overrides;
  void WillProcessResponse(const GURL& response_url,
                           network::mojom::URLResponseHead* response_head,
                           bool* defer) override;
  const network::mojom::RequestDestination request_destination_;
  const content::FrameTreeNodeId frame_tree_node_id_;
};
}
;

#endif  // CHROME_BROWSER_PLUGINS_PLUGIN_RESPONSE_INTERCEPTOR_URL_LOADER_THROTTLE_H_
