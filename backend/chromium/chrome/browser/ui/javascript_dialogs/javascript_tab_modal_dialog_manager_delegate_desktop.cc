// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/javascript_dialogs/javascript_tab_modal_dialog_manager_delegate_desktop.h"

#include <algorithm>
#include <utility>

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/tab_modal_confirm_dialog.h"
#include "components/javascript_dialogs/app_modal_dialog_manager.h"
#include "components/javascript_dialogs/tab_modal_dialog_manager.h"
#include "components/javascript_dialogs/tab_modal_dialog_view.h"
#include "components/navigation_metrics/navigation_metrics.h"
#include "components/safe_browsing/buildflags.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "services/metrics/public/cpp/ukm_builders.h"
#include "services/metrics/public/cpp/ukm_recorder.h"
#include "ui/gfx/text_elider.h"


#include "cef/libcef/browser/alloy/alloy_contents.h"

namespace {

bool IsAlloyContents(content::WebContents* web_contents) {
  return cef::IsAlloyContents(web_contents);
}

}  // namespace

JavaScriptTabModalDialogManagerDelegateDesktop::
    JavaScriptTabModalDialogManagerDelegateDesktop(
        content::WebContents* web_contents)
    : web_contents_(web_contents) {}

JavaScriptTabModalDialogManagerDelegateDesktop::
    ~JavaScriptTabModalDialogManagerDelegateDesktop() = default;

void JavaScriptTabModalDialogManagerDelegateDesktop::WillRunDialog() {}

void JavaScriptTabModalDialogManagerDelegateDesktop::DidCloseDialog() {}

void JavaScriptTabModalDialogManagerDelegateDesktop::SetTabNeedsAttention(
    bool attention) {}

bool JavaScriptTabModalDialogManagerDelegateDesktop::IsWebContentsForemost() {
  return IsAlloyContents(web_contents_);
}

bool JavaScriptTabModalDialogManagerDelegateDesktop::IsApp() {
  return false;
}

bool JavaScriptTabModalDialogManagerDelegateDesktop::CanShowModalUI() {
  return IsAlloyContents(web_contents_);
}
