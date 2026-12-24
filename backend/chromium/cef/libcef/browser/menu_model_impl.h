// Copyright (c) 2012 The Chromium Embedded Framework Authors.
// Portions copyright (c) 2012 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_MENU_MODEL_IMPL_H_
#define CEF_LIBCEF_BROWSER_MENU_MODEL_IMPL_H_
#pragma once

#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/threading/platform_thread.h"
#include "cef/include/cef_menu_model.h"
#include "third_party/blink/public/mojom/context_menu/context_menu.mojom-forward.h"
#include "ui/base/models/menu_model.h"

class CefMenuModelImpl : public CefMenuModel {
 public:
  class Delegate {
   public:
    // Perform the action associated with the specified |command_id| and
    // optional |event_flags|.
    virtual void ExecuteCommand(CefRefPtr<CefMenuModelImpl> source,
                                int command_id,
                                cef_event_flags_t event_flags) = 0;

    // Called when the user moves the mouse outside the menu and over the owning
    // window.
    virtual void MouseOutsideMenu(CefRefPtr<CefMenuModelImpl> source,
                                  const gfx::Point& screen_point) {}

    // Called on unhandled open/close submenu keyboard commands. |is_rtl| will
    // be true if the menu is displaying a right-to-left language.
    virtual void UnhandledOpenSubmenu(CefRefPtr<CefMenuModelImpl> source,
                                      bool is_rtl) {}
    virtual void UnhandledCloseSubmenu(CefRefPtr<CefMenuModelImpl> source,
                                       bool is_rtl) {}

    // Called when the menu is about to show.
    virtual void MenuWillShow(CefRefPtr<CefMenuModelImpl> source) = 0;

    // Called when the menu has closed.
    virtual void MenuClosed(CefRefPtr<CefMenuModelImpl> source) = 0;

    // Allows the delegate to modify a menu item label before it's displayed.
    virtual bool FormatLabel(CefRefPtr<CefMenuModelImpl> source,
                             std::u16string& label) = 0;

   protected:
    virtual ~Delegate() = default;
  };

  // |delegate| must be non-nullptr and outlive this class.
  explicit CefMenuModelImpl(Delegate* delegate);

  CefMenuModelImpl(const CefMenuModelImpl&) = delete;
  CefMenuModelImpl& operator=(const CefMenuModelImpl&) = delete;

  ~CefMenuModelImpl() override;

  bool Clear() override;
  size_t GetCount();
  bool AddSeparator();
  bool AddItem(int command_id, const CefString& label) override;
  bool AddCheckItem(int command_id, const CefString& label);
  bool AddRadioItem(int command_id,
                    const CefString& label,
                    int group_id);
  CefRefPtr<CefMenuModel> AddSubMenu(int command_id,
                                     const CefString& label);
  int GetIndexOf(int command_id);
  int GetCommandIdAt(size_t index);
  CefString GetLabelAt(size_t index);
  MenuItemType GetTypeAt(size_t index);
  int GetGroupIdAt(size_t index);
  CefRefPtr<CefMenuModel> GetSubMenuAt(size_t index);
  bool IsEnabledAt(size_t index);
  bool SetEnabled(int command_id, bool enabled);
  bool SetEnabledAt(size_t index, bool enabled);
  bool IsCheckedAt(size_t index);
  bool SetChecked(int command_id, bool checked);
  bool SetCheckedAt(size_t index, bool checked);

  // Callbacks from the ui::MenuModel implementation.
  void ActivatedAt(size_t index, cef_event_flags_t event_flags);
  void MouseOutsideMenu(const gfx::Point& screen_point);
  void UnhandledOpenSubmenu(bool is_rtl);
  void UnhandledCloseSubmenu(bool is_rtl);
  void MenuWillShow();
  void MenuWillClose();
  std::u16string GetFormattedLabelAt(size_t index);

  // Verify that only a single reference exists to all CefMenuModelImpl objects.
  bool VerifyRefCount();

  // Helper for adding custom menu items originating from the renderer process.
  void AddMenuItem(const blink::mojom::CustomContextMenuItem& menu_item);

  ui::MenuModel* model() const { return model_.get(); }

  // Used when created via CefMenuManager.
  Delegate* delegate() const { return delegate_; }
  void set_delegate(Delegate* delegate) { delegate_ = delegate; }

  // Used for menus run via CefWindowImpl::ShowMenu to provide more accurate
  // menu close notification.
  void set_auto_notify_menu_closed(bool val) { auto_notify_menu_closed_ = val; }
  void NotifyMenuClosed();

 private:
  struct Item;

  using ItemVector = std::vector<Item>;

  // Functions for inserting items into |items_|.
  void AppendItem(const Item& item);
  void ValidateItem(const Item& item);

  // Notify the delegate asynchronously.
  void OnMouseOutsideMenu(const gfx::Point& screen_point);
  void OnUnhandledOpenSubmenu(bool is_rtl);
  void OnUnhandledCloseSubmenu(bool is_rtl);
  void OnMenuClosed();

  // Verify that the object is being accessed from the correct thread.
  bool VerifyContext();

  base::PlatformThreadId supported_thread_id_;

  raw_ptr<Delegate> delegate_;

  ItemVector items_;
  std::unique_ptr<ui::MenuModel> model_;

  bool auto_notify_menu_closed_ = true;

  IMPLEMENT_REFCOUNTING(CefMenuModelImpl);
};

#endif  // CEF_LIBCEF_BROWSER_MENU_MODEL_IMPL_H_
