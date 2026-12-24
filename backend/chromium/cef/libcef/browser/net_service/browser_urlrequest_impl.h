// Copyright (c) 2012 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that can
// be found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_NET_SERVICE_BROWSER_URLREQUEST_IMPL_H_
#define CEF_LIBCEF_BROWSER_NET_SERVICE_BROWSER_URLREQUEST_IMPL_H_

#include <memory>
#include <optional>

#include "cef/include/cef_frame.h"
#include "cef/include/cef_request.h"
#include "cef/include/cef_request_context.h"
#include "cef/include/cef_urlrequest.h"

namespace content {
struct GlobalRequestID;
}

class CefBrowserURLRequest : public CefURLRequest {
 public:
  class Context;

  using RequestInfo = std::pair<CefRefPtr<CefBrowserURLRequest>,
                                CefRefPtr<CefURLRequestClient>>;

  // Retrieve the request objects, if any, associated with |request_id|.
  static std::optional<RequestInfo> FromRequestID(int32_t request_id);
  static std::optional<RequestInfo> FromRequestID(
      const content::GlobalRequestID& request_id);

  // If |frame| is nullptr requests can still be intercepted but no
  // browser/frame will be associated with them.
  CefBrowserURLRequest(CefRefPtr<CefFrame> frame,
                       CefRefPtr<CefRequest> request,
                       CefRefPtr<CefURLRequestClient> client,
                       CefRefPtr<CefRequestContext> request_context);
  ~CefBrowserURLRequest() override;

  bool Start();

  Status GetRequestStatus() override;
  CefRefPtr<CefResponse> GetResponse() override;
  void Cancel() override;

 private:
  bool VerifyContext();

  std::unique_ptr<Context> context_;

  IMPLEMENT_REFCOUNTING(CefBrowserURLRequest);
};

#endif  // CEF_LIBCEF_BROWSER_NET_SERVICE_BROWSER_URLREQUEST_IMPL_H_
