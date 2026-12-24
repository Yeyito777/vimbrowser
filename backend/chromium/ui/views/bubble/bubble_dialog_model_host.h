// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_VIEWS_BUBBLE_BUBBLE_DIALOG_MODEL_HOST_H_
#define UI_VIEWS_BUBBLE_BUBBLE_DIALOG_MODEL_HOST_H_

#include <memory>

#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"

namespace ui {
class DialogModel;
}

namespace views {

// Shows a ui::DialogModel as a tab-modal (ModalType::kChild) dialog.
class VIEWS_EXPORT BubbleDialogModelHost : public BubbleDialogDelegate {
 public:
  explicit BubbleDialogModelHost(std::unique_ptr<ui::DialogModel> model);
  ~BubbleDialogModelHost() override;

  // BubbleDialogDelegate:
  View* GetInitiallyFocusedView() override;

 private:
  // The button to focus when the dialog opens, or kNone for the default.
  ui::mojom::DialogButton initially_focused_button_ =
      ui::mojom::DialogButton::kNone;
};

}  // namespace views

#endif  // UI_VIEWS_BUBBLE_BUBBLE_DIALOG_MODEL_HOST_H_
