// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/side_panel/side_panel_util.h"

#include <string_view>


// vimbrowser: gutted (anonymous-namespace helpers dropped).

// static
void SidePanelUtil::PopulateGlobalEntries(Browser* browser,
                                          SidePanelRegistry* window_registry) {}

SidePanelContentProxy* SidePanelUtil::GetSidePanelContentProxy(
    views::View* content_view) {
  return {};
}

actions::ActionItem* SidePanelUtil::GetActionItem(
    Browser* browser,
    SidePanelEntry::Key entry_key) {
  return {};
}

