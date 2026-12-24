// Copyright 2016 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_VIEWS_TEXTFIELD_VIEW_H_
#define CEF_LIBCEF_BROWSER_VIEWS_TEXTFIELD_VIEW_H_
#pragma once

#include <optional>
#include <string>

#include "cef/include/views/cef_textfield.h"
#include "cef/include/views/cef_textfield_delegate.h"
#include "cef/libcef/browser/views/view_view.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/textfield/textfield_controller.h"

class CefTextfieldView
    : public CefViewView<views::Textfield, CefTextfieldDelegate>,
      public views::TextfieldController {
  METADATA_HEADER(CefTextfieldView, views::Textfield)

 public:
  using ParentClass = CefViewView<views::Textfield, CefTextfieldDelegate>;

  // |cef_delegate| may be nullptr.
  explicit CefTextfieldView(CefTextfieldDelegate* cef_delegate);

  CefTextfieldView(const CefTextfieldView&) = delete;
  CefTextfieldView& operator=(const CefTextfieldView&) = delete;

  void Initialize() override;

  // Keep the configured background separate from the transient hover
  // background so app-side restyles remain correct while the pointer is over
  // the field.
  void SetCefBackgroundColor(SkColor color);
  void SetHoverBackgroundColor(SkColor color);

  // The client restyles its fields whenever something may have changed. Only a
  // new value may cost a text layout or a repaint.
  void SetCefText(const std::u16string& text);
  void SetCefTextColor(SkColor color);
  void SetCefSelectionTextColor(SkColor color);
  void SetCefSelectionBackgroundColor(SkColor color);
  void SetCefFontList(const std::string& description);

  // Color the current text without changing the configured color.
  void SetDisplayedColor(SkColor color);
  void SetRangeColor(SkColor color, const gfx::Range& range);

  // Returns the CefTextfield associated with this view. See comments on
  // CefViewView::GetCefView.
  CefRefPtr<CefTextfield> GetCefTextfield() const {
    CefRefPtr<CefTextfield> textfield = GetCefView()->AsTextfield();
    DCHECK(textfield);
    return textfield;
  }

  // TextfieldController methods:
  bool HandleKeyEvent(views::Textfield* sender,
                      const ui::KeyEvent& key_event) override;
  bool HandleMouseEvent(views::Textfield* sender,
                        const ui::MouseEvent& event) override;
  void OnAfterUserAction(views::Textfield* sender) override;

  // views::Textfield methods:
  bool SkipDefaultKeyEventProcessing(const ui::KeyEvent& event) override;
  ui::Cursor GetCursor(const ui::MouseEvent& event) override;
  void OnMouseEntered(const ui::MouseEvent& event) override;
  void OnMouseExited(const ui::MouseEvent& event) override;

 private:
  void ShowBackgroundColor(SkColor color);

  std::optional<SkColor> configured_background_color_;
  std::optional<SkColor> hover_background_color_;
  std::optional<SkColor> shown_background_color_;
  // Set while the whole text is known to have the configured color.
  std::optional<SkColor> uniform_text_color_;
  bool has_range_colors_ = false;
  std::optional<SkColor> configured_selection_text_color_;
  std::optional<SkColor> configured_selection_background_color_;
  std::string font_description_;
  bool mouse_hovered_ = false;
};

#endif  // CEF_LIBCEF_BROWSER_VIEWS_TEXTFIELD_VIEW_H_
