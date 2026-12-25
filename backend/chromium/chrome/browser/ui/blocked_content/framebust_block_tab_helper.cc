// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/blocked_content/framebust_block_tab_helper.h"

#include "base/check_op.h"

FramebustBlockTabHelper::~FramebustBlockTabHelper() = default;

FramebustBlockTabHelper::FramebustBlockTabHelper(
    content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<FramebustBlockTabHelper>(*web_contents) {}

void FramebustBlockTabHelper::PrimaryPageChanged(content::Page& page) {
  blocked_urls_.clear();
  callbacks_.clear();

}

WEB_CONTENTS_USER_DATA_KEY_IMPL(FramebustBlockTabHelper);
