// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_BROWSER_RENDERER_HOST_PAGE_FACTORY_H_
#define CONTENT_BROWSER_RENDERER_HOST_PAGE_FACTORY_H_

#include <stdint.h>

#include "content/browser/renderer_host/browsing_context_state.h"
#include "content/browser/renderer_host/page_impl.h"
#include "content/common/content_export.h"

namespace content {

class RenderFrameHostImpl;
class PageDelegate;

// A factory for creating Page. There is a global factory function that can be
// installed for the purposes of testing to provide a specialized Page class.
class PageFactory {
 public:
  static std::unique_ptr<PageImpl> Create(RenderFrameHostImpl& rfh,
                                          PageDelegate& delegate);

  PageFactory() = delete;
};

}  // namespace content

#endif  // CONTENT_BROWSER_RENDERER_HOST_PAGE_FACTORY_H_
