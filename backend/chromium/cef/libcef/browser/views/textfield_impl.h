// Copyright 2016 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_VIEWS_TEXTFIELD_IMPL_H_
#define CEF_LIBCEF_BROWSER_VIEWS_TEXTFIELD_IMPL_H_
#pragma once

#include "cef/include/views/cef_textfield.h"
#include "cef/include/views/cef_textfield_delegate.h"
#include "cef/libcef/browser/views/textfield_view.h"
#include "cef/libcef/browser/views/view_impl.h"

class CefTextfieldImpl
    : public CefViewImpl<CefTextfieldView, CefTextfield, CefTextfieldDelegate> {
 public:
  using ParentClass =
      CefViewImpl<CefTextfieldView, CefTextfield, CefTextfieldDelegate>;

  CefTextfieldImpl(const CefTextfieldImpl&) = delete;
  CefTextfieldImpl& operator=(const CefTextfieldImpl&) = delete;

  // Create a new CefTextfield instance. |delegate| may be nullptr.
  static CefRefPtr<CefTextfieldImpl> Create(
      CefRefPtr<CefTextfieldDelegate> delegate);

  void SetReadOnly(bool read_only) override;
  CefString GetText() override;
  void SetText(const CefString& text) override;
  bool HasSelection() override;
  void SelectAll(bool reversed) override;
  void SelectRange(const CefRange& range) override;
  size_t GetCursorPosition() override;
  void SetTextColor(cef_color_t color) override;
  void SetSelectionTextColor(cef_color_t color) override;
  void SetSelectionBackgroundColor(cef_color_t color) override;
  void SetFontList(const CefString& font_list) override;
  void ApplyTextColor(cef_color_t color, const CefRange& range) override;
  void SetPlaceholderText(const CefString& text) override;
  void SetPlaceholderTextColor(cef_color_t color) override;
  void SetHoverBackgroundColor(cef_color_t color) override;
  void SetAccessibleName(const CefString& name) override;

  // CefView methods:
  CefRefPtr<CefTextfield> AsTextfield() override { return this; }
  void SetBackgroundColor(cef_color_t color) override;

  // CefViewAdapter methods:
  std::string GetDebugType() override { return "Textfield"; }

 private:
  // Create a new implementation object.
  // Always call Initialize() after creation.
  // |delegate| may be nullptr.
  explicit CefTextfieldImpl(CefRefPtr<CefTextfieldDelegate> delegate);

  // CefViewImpl methods:
  CefTextfieldView* CreateRootView() override;
  void InitializeRootView() override;

  IMPLEMENT_REFCOUNTING_DELETE_ON_UIT(CefTextfieldImpl);
};

#endif  // CEF_LIBCEF_BROWSER_VIEWS_TEXTFIELD_IMPL_H_
