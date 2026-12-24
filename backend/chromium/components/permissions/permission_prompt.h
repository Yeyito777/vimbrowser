// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_PERMISSIONS_PERMISSION_PROMPT_H_
#define COMPONENTS_PERMISSIONS_PERMISSION_PROMPT_H_

#include <memory>
#include <optional>
#include <vector>

#include "components/permissions/resolvers/permission_prompt_options.h"
#include "url/gurl.h"

namespace content {
class WebContents;
}

namespace permissions {

class PermissionRequest;

// This class is the platform-independent interface through which the permission
// request managers (which are one per tab) communicate to the UI surface.
// When the visible tab changes, the UI code must provide an object of this type
// to the manager for the visible tab.
class PermissionPrompt {
 public:
  // The delegate will receive events caused by user action which need to
  // be persisted in the per-tab UI state.
  class Delegate {
   public:
    virtual ~Delegate() = default;

    // These pointers should not be stored as the actual request objects may be
    // deleted upon navigation and so on.
    virtual const std::vector<std::unique_ptr<PermissionRequest>>&
    Requests() = 0;

    // Get the single origin for the current set of requests.
    virtual GURL GetRequestingOrigin() const = 0;

    // Get the top-level origin currently displayed in the address bar
    // associated with the requests.
    virtual GURL GetEmbeddingOrigin() const = 0;

    virtual void Accept(const PromptOptions& prompt_options) = 0;
    virtual void AcceptThisTime(const PromptOptions& prompt_options) = 0;
    virtual void Deny(const PromptOptions& prompt_options) = 0;
    virtual void Dismiss(const PromptOptions& prompt_options) = 0;
    virtual void Ignore(const PromptOptions& prompt_options) = 0;
  };

  virtual ~PermissionPrompt() = default;
};
}  // namespace permissions

#endif  // COMPONENTS_PERMISSIONS_PERMISSION_PROMPT_H_
