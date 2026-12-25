// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_VIEWS_ANIMATION_SLIDE_OUT_CONTROLLER_DELEGATE_H_
#define UI_VIEWS_ANIMATION_SLIDE_OUT_CONTROLLER_DELEGATE_H_

#include "ui/views/views_export.h"

namespace ui {
class Layer;
}  // namespace ui

namespace views {

class VIEWS_EXPORT SlideOutControllerDelegate {
 public:
 protected:
  virtual ~SlideOutControllerDelegate() = default;
};

}  // namespace views

#endif  // UI_VIEWS_ANIMATION_SLIDE_OUT_CONTROLLER_DELEGATE_H_
