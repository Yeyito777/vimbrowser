// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/sessions/content/session_tab_helper.h"

#include <utility>

#include "content/public/browser/web_contents.h"

namespace sessions {

SessionTabHelper::SessionTabHelper(content::WebContents* contents)
    : content::WebContentsUserData<SessionTabHelper>(*contents),
      session_id_(SessionID::NewUnique()),
      window_id_(SessionID::InvalidValue()) {}

SessionTabHelper::~SessionTabHelper() = default;

void SessionTabHelper::SetWindowID(SessionID id) {
  window_id_ = id;
  window_id_changed_callbacks_.Notify(id);
}

// static
SessionID SessionTabHelper::IdForTab(const content::WebContents* tab) {
  const SessionTabHelper* session_tab_helper =
      tab ? SessionTabHelper::FromWebContents(tab) : nullptr;
  return session_tab_helper ? session_tab_helper->session_id()
                            : SessionID::InvalidValue();
}

// static
SessionID SessionTabHelper::IdForWindowContainingTab(
    const content::WebContents* tab) {
  const SessionTabHelper* session_tab_helper =
      tab ? SessionTabHelper::FromWebContents(tab) : nullptr;
  return session_tab_helper ? session_tab_helper->window_id()
                            : SessionID::InvalidValue();
}

base::CallbackListSubscription SessionTabHelper::RegisterForWindowIdChanged(
    WindowIdChangedCallbackList::CallbackType callback) {
  return window_id_changed_callbacks_.Add(std::move(callback));
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(SessionTabHelper);

}  // namespace sessions
