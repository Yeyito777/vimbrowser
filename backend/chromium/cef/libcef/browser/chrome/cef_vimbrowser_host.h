// Copyright 2019 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_CHROME_CEF_VIMBROWSER_HOST_H_
#define CEF_LIBCEF_BROWSER_CHROME_CEF_VIMBROWSER_HOST_H_

#include <memory>

#include "base/task/single_thread_task_runner.h"
#include "cef/libcef/browser/request_context_impl.h"
#include "chrome/browser/vimbrowser_host.h"

// CEF state whose lifetime is bounded by the Content browser main loop.
class CefVimbrowserHost final : public VimbrowserHost {
 public:
  CefVimbrowserHost();

  CefVimbrowserHost(const CefVimbrowserHost&) = delete;
  CefVimbrowserHost& operator=(const CefVimbrowserHost&) = delete;

  ~CefVimbrowserHost() override;

  CefRefPtr<CefRequestContextImpl> request_context() const {
    return global_request_context_;
  }

  scoped_refptr<base::SingleThreadTaskRunner> background_task_runner() const {
    return background_task_runner_;
  }
  scoped_refptr<base::SingleThreadTaskRunner> user_visible_task_runner() const {
    return user_visible_task_runner_;
  }
  scoped_refptr<base::SingleThreadTaskRunner> user_blocking_task_runner()
      const {
    return user_blocking_task_runner_;
  }

 private:
  // VimbrowserHost:
  void OpenPrimaryContext(Profile& profile) override;
  void StartAcceptingRelaunches() override;
  void PrepareMainLoop() override;
  void ToolkitInitialized() override;

  CefRefPtr<CefRequestContextImpl> global_request_context_;

  // Blocking task runners exposed via CefTaskRunner. For consistency with
  // previous named thread behavior always execute all pending tasks before
  // shutdown (e.g. to make sure critical data is saved to disk).
  scoped_refptr<base::SingleThreadTaskRunner> background_task_runner_;
  scoped_refptr<base::SingleThreadTaskRunner> user_visible_task_runner_;
  scoped_refptr<base::SingleThreadTaskRunner> user_blocking_task_runner_;
};

#endif  // CEF_LIBCEF_BROWSER_CHROME_CEF_VIMBROWSER_HOST_H_
