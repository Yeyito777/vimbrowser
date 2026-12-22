// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_PDF_BROWSER_PLUGIN_RESPONSE_WRITER_H_
#define COMPONENTS_PDF_BROWSER_PLUGIN_RESPONSE_WRITER_H_

#include <memory>
#include <string>

#include "base/functional/callback_forward.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "mojo/public/c/system/types.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "services/network/public/mojom/url_loader.mojom.h"
#include "third_party/skia/include/core/SkColor.h"
#include "url/gurl.h"

namespace mojo {
class DataPipeProducer;
}  // namespace mojo

namespace pdf {

// A snapshot of the viewer policy and response for a single PDFium load.
struct PluginResponseInfo {
  GURL stream_url;
  GURL original_url;
  // RAW_PTR_EXCLUSION: Immutable script in the browser's resource bundle,
  // with static storage duration.
  RAW_PTR_EXCLUSION const std::string* injected_script = nullptr;
  SkColor background_color = SK_ColorTRANSPARENT;
  bool full_frame = false;
  bool allow_javascript = false;
  bool use_skia = false;
  bool allow_xfa_forms = false;
  std::string coep_header;
};

// Write the internal <embed> wrapper into the isolated PDF content frame.
class PluginResponseWriter final {
 public:
  PluginResponseWriter(
      const PluginResponseInfo& stream_info,
      mojo::PendingRemote<network::mojom::URLLoaderClient> client);
  PluginResponseWriter(const PluginResponseWriter&) = delete;
  PluginResponseWriter& operator=(const PluginResponseWriter&) = delete;
  ~PluginResponseWriter();

  // Starts sending the response, calling `done_callback` once the entire
  // response is sent to (but not necessarily received by) the
  // `URLLoaderClient`.
  //
  // Caller is responsible for keeping this response writer alive until
  // `done_callback` is called.
  void Start(base::OnceClosure done_callback);

 private:
  void OnWrite(base::OnceClosure done_callback, MojoResult result);

  std::string body_;
  mojo::Remote<network::mojom::URLLoaderClient> client_;
  std::unique_ptr<mojo::DataPipeProducer> producer_;
  std::string coep_header_;
};

}  // namespace pdf

#endif  // COMPONENTS_PDF_BROWSER_PLUGIN_RESPONSE_WRITER_H_
