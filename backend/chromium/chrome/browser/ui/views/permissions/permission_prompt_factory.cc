// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <memory>

#include "base/logging.h"
#include "chrome/browser/ui/permission_bubble/permission_prompt.h"
#include "content/public/browser/web_contents.h"

namespace {

CreatePermissionPromptFunctionPtr g_create_permission_prompt_ptr = nullptr;

}  // namespace

void SetCreatePermissionPromptFunction(CreatePermissionPromptFunctionPtr ptr) {
  g_create_permission_prompt_ptr = ptr;
}

std::unique_ptr<permissions::PermissionPrompt> CreatePermissionPrompt(
    content::WebContents* web_contents,
    permissions::PermissionPrompt::Delegate* delegate) {
  // CEF asks the client to show every prompt. Requests it does not handle are
  // ignored.
  if (g_create_permission_prompt_ptr) {
    bool default_handling = true;
    if (auto prompt = g_create_permission_prompt_ptr(web_contents, delegate,
                                                     &default_handling)) {
      return prompt;
    }
  }
  DVLOG(1) << "Permission prompt suppressed: nothing can show it.";
  return nullptr;
}
