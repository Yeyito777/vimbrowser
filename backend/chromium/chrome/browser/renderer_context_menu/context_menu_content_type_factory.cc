// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/renderer_context_menu/context_menu_content_type_factory.h"

#include <memory>

#include "base/functional/bind.h"
#include "base/memory/ptr_util.h"
#include "chrome/common/url_constants.h"
#include "components/renderer_context_menu/context_menu_content_type.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/url_constants.h"


namespace {

bool IsUserSessionBlocked() {
  return false;
}

// Context menu content with no supported groups.
class NullContextMenuContentType : public ContextMenuContentType {
 public:
  explicit NullContextMenuContentType(const content::ContextMenuParams& params)
      : ContextMenuContentType(params, false) {}

  NullContextMenuContentType(const NullContextMenuContentType&) = delete;
  NullContextMenuContentType& operator=(const NullContextMenuContentType&) =
      delete;

  ~NullContextMenuContentType() override = default;

  bool SupportsGroup(int group) override { return false; }
};

}  // namespace

ContextMenuContentTypeFactory::ContextMenuContentTypeFactory() = default;

ContextMenuContentTypeFactory::~ContextMenuContentTypeFactory() = default;

// static.
std::unique_ptr<ContextMenuContentType> ContextMenuContentTypeFactory::Create(
    content::RenderFrameHost* render_frame_host,
    const content::ContextMenuParams& params) {
  if (IsUserSessionBlocked())
    return std::make_unique<NullContextMenuContentType>(params);

  return CreateInternal(render_frame_host, params);
}

// static
std::unique_ptr<ContextMenuContentType>
ContextMenuContentTypeFactory::CreateInternal(
    content::RenderFrameHost* render_frame_host,
    const content::ContextMenuParams& params) {
  return std::make_unique<ContextMenuContentType>(params, true);
}
