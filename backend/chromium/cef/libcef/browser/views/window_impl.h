// Copyright 2016 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_VIEWS_WINDOW_IMPL_H_
#define CEF_LIBCEF_BROWSER_VIEWS_WINDOW_IMPL_H_
#pragma once

#include <map>

#include "base/memory/raw_ptr.h"
#include "build/build_config.h"
#include "cef/include/views/cef_window.h"
#include "cef/include/views/cef_window_delegate.h"
#include "cef/libcef/browser/menu_model_impl.h"
#include "cef/libcef/browser/views/panel_impl.h"
#include "cef/libcef/browser/views/window_view.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/widget/widget.h"

class CefWindowImpl
    : public CefPanelImpl<CefWindowView, CefWindow, CefWindowDelegate>,
      public ui::AcceleratorTarget {
 public:
  using ParentClass = CefPanelImpl<CefWindowView, CefWindow, CefWindowDelegate>;

  CefWindowImpl(const CefWindowImpl&) = delete;
  CefWindowImpl& operator=(const CefWindowImpl&) = delete;

  // Create a new CefWindow instance. |delegate| may be nullptr.
  static CefRefPtr<CefWindowImpl> Create(CefRefPtr<CefWindowDelegate> delegate);

  // CefWindow methods:
  void Show() override;
  void Hide() override;
  void CenterWindow(const CefSize& size) override;
  void Close() override;
  void Activate() override;
  bool IsActive() override;
  void Restore() override;
  void SetFullscreen(bool fullscreen) override;
  void SetTitle(const CefString& title) override;
  CefString GetTitle() override;
  CefRefPtr<CefOverlayController> AddOverlayView(
      CefRefPtr<CefView> view,
      cef_docking_mode_t docking_mode,
      bool can_activate) override;
  CefRect GetClientAreaBoundsInScreen() override;
  CefWindowHandle GetWindowHandle() override;
  void SetAccelerator(int command_id,
                      int key_code,
                      bool shift_pressed,
                      bool ctrl_pressed,
                      bool alt_pressed,
                      bool high_priority) override;
  void RemoveAccelerator(int command_id);
  void SetThemeColor(int color_id, cef_color_t color) override;
  void ThemeChanged() override;

  // CefViewAdapter methods:
  void Detach() override;

  // CefPanel methods:
  CefRefPtr<CefWindow> AsWindow() override { return this; }

  // CefView methods:
  void SetBounds(const CefRect& bounds) override;
  CefRect GetBounds() override;
  CefRect GetBoundsInScreen() override;
  void SetSize(const CefSize& bounds) override;
  void SetPosition(const CefPoint& position) override;
  void SizeToPreferredSize() override;
  void SetVisible(bool visible) override;
  bool IsVisible() override;
  bool IsDrawn() override;
  void SetBackgroundColor(cef_color_t color) override;

  // Called from CefWindowView. Returns true if the Widget can be closed.
  bool CanWidgetClose();
  // Called from CefWindowView when the platform window is closing.
  void OnWindowClosing();
  // Called from CefWindowView when it is about to be deleted.
  void OnWindowViewDeleted();

  // CefViewAdapter methods:
  std::string GetDebugType() override { return "Window"; }
  void GetDebugInfo(base::DictValue* info, bool include_children) override;

  // ui::AcceleratorTarget methods:
  bool AcceleratorPressed(const ui::Accelerator& accelerator) override;
  bool CanHandleAccelerators() const override;

  // Run |menu_model| as a context menu. Cancels any menu already showing.
  void ShowMenu(CefMenuModelImpl* menu_model, const gfx::Point& screen_point);
  void CancelMenu();

  // Called for key events that have not been handled by other controls in the
  // window. Returns true if the event was handled.
  bool OnKeyEvent(const CefKeyEvent& event);

  views::Widget* widget() const { return widget_; }
  bool initialized() const { return initialized_; }

 private:
  // Create a new implementation object.
  // Always call Initialize() after creation.
  // |delegate| may be nullptr.
  explicit CefWindowImpl(CefRefPtr<CefWindowDelegate> delegate);

  // CefViewImpl methods:
  CefWindowView* CreateRootView() override;
  void InitializeRootView() override;

  // Initialize the Widget.
  void CreateWidget();

  void MenuClosed();

  raw_ptr<views::Widget> widget_ = nullptr;

  // True if the window has been initialized.
  bool initialized_ = false;

  // True if the window has been destroyed.
  bool destroyed_ = false;

  // The currently active menu model and runner.
  CefRefPtr<CefMenuModelImpl> menu_model_;
  std::unique_ptr<views::MenuRunner> menu_runner_;

  // Map of command_id to accelerator.
  using AcceleratorMap = std::map<int, ui::Accelerator>;
  AcceleratorMap accelerator_map_;

#if defined(USE_AURA)
  // Native widget's handler to receive events after the event target.
  std::unique_ptr<ui::EventHandler> unhandled_key_event_handler_;
#endif

  IMPLEMENT_REFCOUNTING_DELETE_ON_UIT(CefWindowImpl);
};

#endif  // CEF_LIBCEF_BROWSER_VIEWS_WINDOW_IMPL_H_
