// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/devtools/protocol/target_handler.h"

#include "cef/libcef/browser/devtools/devtools_chrome_hooks.h"  // nogncheck
#include "chrome/browser/devtools/devtools_browser_context_manager.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/common/url_constants.h"
#include "url/gurl.h"
#include "url/url_constants.h"

TargetHandler::TargetHandler(protocol::UberDispatcher* dispatcher,
                             bool is_trusted,
                             bool may_read_local_files)
    : is_trusted_(is_trusted), may_read_local_files_(may_read_local_files) {
  protocol::Target::Dispatcher::wire(dispatcher, this);
}

TargetHandler::~TargetHandler() = default;

protocol::Response TargetHandler::SetRemoteLocations(
    std::unique_ptr<protocol::Array<protocol::Target::RemoteLocation>>) {
  return protocol::Response::ServerError(
      "Remote target discovery is not supported");
}

protocol::Response TargetHandler::CreateTarget(
    const std::string& url,
    std::optional<int> left,
    std::optional<int> top,
    std::optional<int> width,
    std::optional<int> height,
    std::optional<std::string> window_state,
    std::optional<std::string> browser_context_id,
    std::optional<bool> enable_begin_frame_control,
    std::optional<bool> new_window,
    std::optional<bool> background,
    std::optional<bool> for_tab,
    std::optional<bool> hidden,
    std::optional<bool> focus,
    std::string* out_target_id) {
  if (hidden.value_or(false)) {
    // Rely on web contents implementation.
    return protocol::Response::FallThrough();
  }
  // vimbrowser: new targets open as ordinary shell tabs (see
  // cef::CreateDevToolsNewTarget), never in a Chrome-style Browser window, so
  // window position/state parameters do not apply.
  Profile* profile = nullptr;
  if (browser_context_id.has_value()) {
    profile = DevToolsBrowserContextManager::GetInstance().GetProfileById(
        browser_context_id.value());
    if (!profile) {
      return protocol::Response::ServerError(
          "Failed to find browser context with id " + browser_context_id.value());
    }
  }
  const bool should_focus = focus.value_or(!background.value_or(false));
  const bool create_in_background =
      background.value_or(false) || (focus.has_value() && !focus.value());
  if (should_focus && create_in_background) {
    return protocol::Response::InvalidParams(
        "Can't focus a target in the background. Use background=false "
        "instead.");
  }
  GURL gurl(url);
  if (gurl.is_empty()) {
    gurl = GURL(url::kAboutBlankURL);
  }
  if (!is_trusted_ && gurl.SchemeIs(content::kChromeUIUntrustedScheme)) {
    return protocol::Response::ServerError(
        "Refusing to create a target with the specified URL");
  }
  if (!may_read_local_files_ && gurl.SchemeIsFile()) {
    return protocol::Response::ServerError(
        "Creating a target with a local URL is not allowed");
  }
  content::WebContents* contents =
      cef::CreateDevToolsNewTarget(gurl, profile, create_in_background);
  if (!contents) {
    return protocol::Response::ServerError("Failed to open a new tab");
  }
  *out_target_id =
      (for_tab.value_or(false)
           ? content::DevToolsAgentHost::GetOrCreateForTab(contents)
           : content::DevToolsAgentHost::GetOrCreateFor(contents))
          ->GetId();
  return protocol::Response::Success();
}
