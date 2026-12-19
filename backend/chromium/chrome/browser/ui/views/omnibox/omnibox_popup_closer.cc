// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/omnibox/omnibox_popup_closer.h"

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

