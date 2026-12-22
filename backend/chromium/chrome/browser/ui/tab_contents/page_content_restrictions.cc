// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/tab_contents/page_content_restrictions.h"

PageContentRestrictions::PageContentRestrictions(content::Page& page,
                                                 int restrictions)
    : PageUserData(page), restrictions_(restrictions) {}

// static
void PageContentRestrictions::Set(content::Page& page, int restrictions) {
  if (auto* data = GetForPage(page)) {
    data->restrictions_ = restrictions;
  } else if (restrictions) {
    CreateForPage(page, restrictions);
  }
}

// static
int PageContentRestrictions::Get(content::Page& page) {
  const auto* data = GetForPage(page);
  return data ? data->restrictions_ : 0;
}

PAGE_USER_DATA_KEY_IMPL(PageContentRestrictions);
