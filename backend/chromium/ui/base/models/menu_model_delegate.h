// Copyright 2010 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_BASE_MODELS_MENU_MODEL_DELEGATE_H_
#define UI_BASE_MODELS_MENU_MODEL_DELEGATE_H_

namespace ui {

class MenuModelDelegate {
 public:
  // Invoked when |MenuModel| is clearing its current delegate field. This
  // indicates to |this| that it is not that MenuModel's delegate anymore.
  virtual void OnMenuClearingDelegate() {}

 protected:
  virtual ~MenuModelDelegate() = default;
};

}  // namespace ui

#endif  // UI_BASE_MODELS_MENU_MODEL_DELEGATE_H_
