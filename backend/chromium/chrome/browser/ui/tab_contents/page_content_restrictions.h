// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TAB_CONTENTS_PAGE_CONTENT_RESTRICTIONS_H_
#define CHROME_BROWSER_UI_TAB_CONTENTS_PAGE_CONTENT_RESTRICTIONS_H_

#include "content/public/browser/page_user_data.h"

// PDF permissions belong to the page. They survive a failed navigation and a
// back-forward cache restore without affecting the next document in the tab.
class PageContentRestrictions final
    : public content::PageUserData<PageContentRestrictions> {
 public:
  static void Set(content::Page& page, int restrictions);
  static int Get(content::Page& page);

 private:
  friend class content::PageUserData<PageContentRestrictions>;
  PageContentRestrictions(content::Page& page, int restrictions);

  int restrictions_;
  PAGE_USER_DATA_KEY_DECL();
};

#endif  // CHROME_BROWSER_UI_TAB_CONTENTS_PAGE_CONTENT_RESTRICTIONS_H_
