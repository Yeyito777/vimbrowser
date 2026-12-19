// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/tabs/public/tab_features.h"

#include "base/notreached.h"

namespace tabs {

TabFeatures::TabFeatures() = default;
TabFeatures::~TabFeatures() {
  NOTREACHED();
}

LensOverlayController* TabFeatures::lens_overlay_controller() {
  return {};
}

const LensOverlayController* TabFeatures::lens_overlay_controller() const {
  return {};
}

void TabFeatures::Init(TabInterface& tab, Profile* profile) {}



void TabFeatures::WillDiscardContents(tabs::TabInterface* tab,
                                      content::WebContents* old_contents,
                                      content::WebContents* new_contents) {}



// static
ui::UserDataFactoryWithOwner<TabInterface>& TabFeatures::GetUserDataFactory() {
  NOTREACHED();
}

// static
ui::UserDataFactoryWithOwner<TabInterface>&
TabFeatures::GetUserDataFactoryForTesting() {
  NOTREACHED();
}

}  // namespace tabs

