// Copyright (c) 2014 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that
// can be found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_NAVIGATION_ENTRY_IMPL_H_
#define CEF_LIBCEF_BROWSER_NAVIGATION_ENTRY_IMPL_H_
#pragma once

#include "cef/include/cef_navigation_entry.h"
#include "cef/libcef/common/value_base.h"

namespace content {
class NavigationEntry;
}

// CefNavigationEntry implementation
class CefNavigationEntryImpl
    : public CefValueBase<CefNavigationEntry, content::NavigationEntry> {
 public:
  explicit CefNavigationEntryImpl(content::NavigationEntry* value);

  CefNavigationEntryImpl(const CefNavigationEntryImpl&) = delete;
  CefNavigationEntryImpl& operator=(const CefNavigationEntryImpl&) = delete;

  CefString GetTitle() override;
  CefRefPtr<CefSSLStatus> GetSSLStatus() override;
};

#endif  // CEF_LIBCEF_BROWSER_NAVIGATION_ENTRY_IMPL_H_
