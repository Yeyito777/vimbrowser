// Copyright 2016 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the LICENSE file.

#include "cef/libcef/browser/views/textfield_view.h"

#include "cef/libcef/browser/browser_event_util.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/views/border.h"

CefTextfieldView::CefTextfieldView(CefTextfieldDelegate* cef_delegate)
    : ParentClass(cef_delegate) {
  set_controller(this);
}

void CefTextfieldView::Initialize() {
  ParentClass::Initialize();

  // Use our defaults instead of the Views framework defaults.
  SetFontList(gfx::FontList(view_util::kDefaultFontList));

  // Vimbrowser draws chrome borders explicitly (for example, the command line
  // owns a single accent-colored top separator). CEF Views textfields are used
  // here as native text/caret/selection renderers, not as Material input boxes.
  // Strip Chromium's default FocusableBorder/FocusRing and internal Material
  // textfield padding from CEF textfields so vimbrowser can place command text
  // flush at the chrome edge and draw exactly one explicit top separator.
  SetBorder(views::CreateEmptyBorder(gfx::Insets()));
}

void CefTextfieldView::SetCefBackgroundColor(SkColor color) {
  configured_background_color_ = color;
  if (!mouse_hovered_ || !hover_background_color_) {
    ShowBackgroundColor(color);
  }
}

void CefTextfieldView::ShowBackgroundColor(SkColor color) {
  if (shown_background_color_ != color) {
    shown_background_color_ = color;
    views::Textfield::SetBackgroundColor(color);
  }
}

void CefTextfieldView::SetCefText(const std::u16string& text) {
  has_range_colors_ = false;
  SetText(text);
}

void CefTextfieldView::SetCefTextColor(SkColor color) {
  if (uniform_text_color_ != color) {
    views::Textfield::SetTextColor(color);
    if (!has_range_colors_) {
      uniform_text_color_ = color;
    }
  }
}

void CefTextfieldView::SetDisplayedColor(SkColor color) {
  uniform_text_color_.reset();
  views::Textfield::SetColor(color);
}

void CefTextfieldView::SetRangeColor(SkColor color, const gfx::Range& range) {
  // New text takes the color of the first character of the old text, so the
  // configured color must be set again after it.
  has_range_colors_ = true;
  uniform_text_color_.reset();
  ApplyColor(color, range);
}

void CefTextfieldView::SetCefSelectionTextColor(SkColor color) {
  if (configured_selection_text_color_ != color) {
    configured_selection_text_color_ = color;
    views::Textfield::SetSelectionTextColor(color);
  }
}

void CefTextfieldView::SetCefSelectionBackgroundColor(SkColor color) {
  if (configured_selection_background_color_ != color) {
    configured_selection_background_color_ = color;
    views::Textfield::SetSelectionBackgroundColor(color);
  }
}

void CefTextfieldView::SetCefFontList(const std::string& description) {
  if (font_description_ != description) {
    font_description_ = description;
    SetFontList(gfx::FontList(description));
  }
}

void CefTextfieldView::SetHoverBackgroundColor(SkColor color) {
  if (!configured_background_color_) {
    configured_background_color_ = views::Textfield::GetBackgroundColor();
  }
  hover_background_color_ = color;

  // Chromium's standard Textfield hover is an opaque animated ink-drop layer
  // above the glyphs. Sidebar rows need an immediate background-only state so
  // their normal and per-range text colors remain untouched.
  RemoveHoverEffect();
  mouse_hovered_ = IsMouseHovered();
  ShowBackgroundColor(mouse_hovered_ ? *hover_background_color_
                                     : *configured_background_color_);
}

bool CefTextfieldView::HandleKeyEvent(views::Textfield* sender,
                                      const ui::KeyEvent& key_event) {
  DCHECK_EQ(sender, this);

  if (!cef_delegate()) {
    return false;
  }

  CefKeyEvent cef_key_event;
  if (!GetCefKeyEvent(key_event, cef_key_event)) {
    return false;
  }

  return cef_delegate()->OnKeyEvent(GetCefTextfield(), cef_key_event);
}

bool CefTextfieldView::HandleMouseEvent(views::Textfield* sender,
                                         const ui::MouseEvent& event) {
  DCHECK_EQ(sender, this);
  if (!cef_delegate()) {
    return false;
  }
  if (event.type() == ui::EventType::kMousePressed &&
      event.IsOnlyLeftMouseButton()) {
    return cef_delegate()->OnTextfieldPressed(GetCefTextfield());
  }
  if (event.IsMouseWheelEvent()) {
    const int delta = event.AsMouseWheelEvent()->y_offset();
    return delta && cef_delegate()->OnTextfieldWheel(GetCefTextfield(), delta);
  }
  return false;
}

ui::Cursor CefTextfieldView::GetCursor(const ui::MouseEvent& event) {
  if (hover_background_color_) {
    return ui::mojom::CursorType::kHand;
  }
  return ParentClass::GetCursor(event);
}

void CefTextfieldView::OnAfterUserAction(views::Textfield* sender) {
  DCHECK_EQ(sender, this);
  if (cef_delegate()) {
    cef_delegate()->OnAfterUserAction(GetCefTextfield());
  }
}

bool CefTextfieldView::SkipDefaultKeyEventProcessing(
    const ui::KeyEvent& event) {
  // CEF delegates should get first claim on Tab. vimbrowser uses Tab and
  // Shift+Tab to cycle command autocomplete, but Views' FocusManager normally
  // intercepts them for focus traversal before TextfieldController sees them.
  if (event.key_code() == ui::VKEY_TAB) {
    return true;
  }
  return ParentClass::SkipDefaultKeyEventProcessing(event);
}

void CefTextfieldView::OnMouseEntered(const ui::MouseEvent& event) {
  ParentClass::OnMouseEntered(event);
  mouse_hovered_ = true;
  if (hover_background_color_) {
    ShowBackgroundColor(*hover_background_color_);
  }
}

void CefTextfieldView::OnMouseExited(const ui::MouseEvent& event) {
  ParentClass::OnMouseExited(event);
  mouse_hovered_ = false;
  if (hover_background_color_ && configured_background_color_) {
    ShowBackgroundColor(*configured_background_color_);
  }
}

BEGIN_METADATA(CefTextfieldView)
END_METADATA
