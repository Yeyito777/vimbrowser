// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/omnibox/omnibox_popup_closer.h"

#include "base/feature_list.h"
#include "base/logging.h"
#include "chrome/browser/ui/location_bar/location_bar.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/view_ids.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "ui/views/view.h"

namespace omnibox {

// vimbrowser: gutted (anonymous-namespace helpers dropped).

// vimbrowser: gutted (OmniboxPopupCloser::OmniboxPopupCloser is never constructed).

OmniboxPopupCloser::~OmniboxPopupCloser() {
  NOTREACHED();
}

void OmniboxPopupCloser::OnMouseEvent(ui::MouseEvent* event) {}

void OmniboxPopupCloser::CloseWithReason(PopupCloseReason reason) {}

}  // namespace omnibox

