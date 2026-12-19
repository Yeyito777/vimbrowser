// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/location_bar/find_bar_icon.h"

#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/find_bar/find_bar.h"
#include "chrome/browser/ui/find_bar/find_bar_controller.h"
#include "chrome/grit/generated_resources.h"
#include "components/omnibox/browser/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/view_class_properties.h"

DEFINE_CLASS_ELEMENT_IDENTIFIER_VALUE(FindBarIcon, kElementId);

// vimbrowser: gutted (FindBarIcon::FindBarIcon is never constructed).

FindBarIcon::~FindBarIcon() {
  NOTREACHED();
}

void FindBarIcon::SetActive(bool activate, bool should_animate) {}

void FindBarIcon::OnExecuting(ExecuteSource execute_source) {}

views::BubbleDialogDelegate* FindBarIcon::GetBubble() const {
  return {};
}

const gfx::VectorIcon& FindBarIcon::GetVectorIcon() const {
  NOTREACHED();
}

void FindBarIcon::UpdateImpl() {}

BEGIN_METADATA(FindBarIcon)
END_METADATA

