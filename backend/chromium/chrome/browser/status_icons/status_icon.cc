// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/status_icons/status_icon.h"

#include <utility>

#include "base/observer_list.h"
#include "build/build_config.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/paint_vector_icon.h"

StatusIcon::StatusIcon() = default;

StatusIcon::~StatusIcon() = default;

void StatusIcon::SetIcon(const gfx::VectorIcon& icon) {
  SetImage(gfx::CreateVectorIcon(icon, SK_ColorBLACK));
}



void StatusIcon::SetContextMenu(std::unique_ptr<StatusIconMenuModel> menu) {
  // The UI may been showing a menu for the current model, don't destroy it
  // until we've notified the UI of the change.
  std::unique_ptr<StatusIconMenuModel> old_menu =
      std::move(context_menu_contents_);
  context_menu_contents_ = std::move(menu);
  UpdatePlatformContextMenu(context_menu_contents_.get());
}
