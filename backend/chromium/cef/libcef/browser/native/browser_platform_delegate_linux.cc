// Copyright 2015 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include <stdio.h>
#include <stdlib.h>

#include "base/functional/bind.h"
#include "cef/include/cef_display_handler.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/browser_platform_delegate.h"
#include "cef/libcef/browser/frame_host_impl.h"
#include "cef/libcef/browser/native/native_host_window.h"
#include "cef/libcef/browser/native/smooth_scroll.h"
#include "components/input/native_web_keyboard_event.h"
#include "content/browser/renderer_host/render_widget_host_view_aura.h"
#include "content/public/browser/web_contents.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/dom/dom_key.h"
#include "ui/events/keycodes/dom/keycode_converter.h"
#include "ui/events/keycodes/keyboard_code_conversion_x.h"
#include "ui/events/keycodes/keyboard_code_conversion_xkb.h"
#include "ui/events/keycodes/keysym_to_unicode.h"

namespace {

content::RenderWidgetHostViewAura* GetHostView(
    content::WebContents* web_contents) {
  return web_contents ? static_cast<content::RenderWidgetHostViewAura*>(
                            web_contents->GetRenderWidgetHostView())
                      : nullptr;
}

int TranslateModifiers(uint32_t cef_modifiers) {
  static constexpr struct {
    uint32_t cef;
    int ui;
  } kModifiers[] = {
      {EVENTFLAG_CAPS_LOCK_ON, ui::EF_CAPS_LOCK_ON},
      {EVENTFLAG_SHIFT_DOWN, ui::EF_SHIFT_DOWN},
      {EVENTFLAG_CONTROL_DOWN, ui::EF_CONTROL_DOWN},
      {EVENTFLAG_ALT_DOWN, ui::EF_ALT_DOWN},
      {EVENTFLAG_LEFT_MOUSE_BUTTON, ui::EF_LEFT_MOUSE_BUTTON},
      {EVENTFLAG_MIDDLE_MOUSE_BUTTON, ui::EF_MIDDLE_MOUSE_BUTTON},
      {EVENTFLAG_RIGHT_MOUSE_BUTTON, ui::EF_RIGHT_MOUSE_BUTTON},
      {EVENTFLAG_COMMAND_DOWN, ui::EF_COMMAND_DOWN},
      {EVENTFLAG_NUM_LOCK_ON, ui::EF_NUM_LOCK_ON},
      {EVENTFLAG_IS_KEY_PAD, ui::EF_IS_EXTENDED_KEY},
      {EVENTFLAG_ALTGR_DOWN, ui::EF_ALTGR_DOWN},
      {EVENTFLAG_IS_REPEAT, ui::EF_IS_REPEAT},
      {EVENTFLAG_PRECISION_SCROLLING_DELTA, ui::EF_PRECISION_SCROLLING_DELTA},
      {EVENTFLAG_SCROLL_BY_PAGE, ui::EF_SCROLL_BY_PAGE},
  };
  int result = 0;
  for (const auto& modifier : kModifiers) {
    if (cef_modifiers & modifier.cef) {
      result |= modifier.ui;
    }
  }
  return result;
}

int ChangedButton(CefBrowserHost::MouseButtonType type) {
  switch (type) {
    case MBT_LEFT:
      return ui::EF_LEFT_MOUSE_BUTTON;
    case MBT_MIDDLE:
      return ui::EF_MIDDLE_MOUSE_BUTTON;
    case MBT_RIGHT:
      return ui::EF_RIGHT_MOUSE_BUTTON;
    default:
      return 0;
  }
}

int HeldButton(uint32_t cef_modifiers) {
  if (cef_modifiers & EVENTFLAG_LEFT_MOUSE_BUTTON) {
    return ui::EF_LEFT_MOUSE_BUTTON;
  }
  if (cef_modifiers & EVENTFLAG_MIDDLE_MOUSE_BUTTON) {
    return ui::EF_MIDDLE_MOUSE_BUTTON;
  }
  return cef_modifiers & EVENTFLAG_RIGHT_MOUSE_BUTTON
             ? ui::EF_RIGHT_MOUSE_BUTTON
             : 0;
}

ui::KeyEvent TranslateUiKeyEvent(const CefKeyEvent& event) {
  const int flags = TranslateModifiers(event.modifiers);
  const auto key_code = static_cast<ui::KeyboardCode>(event.windows_key_code);
  const ui::DomCode dom_code =
      ui::KeycodeConverter::NativeKeycodeToDomCode(event.native_key_code);
  const int keysym = ui::XKeysymForWindowsKeyCode(
      key_code, !!(event.modifiers & EVENTFLAG_SHIFT_DOWN));
  const char16_t character = ui::GetUnicodeCharacterFromXKeySym(keysym);
  const base::TimeTicks now = base::TimeTicks::Now();

  if (event.type == KEYEVENT_CHAR) {
    return ui::KeyEvent::FromCharacter(character, key_code, dom_code, flags,
                                       now);
  }
  return ui::KeyEvent(event.type == KEYEVENT_KEYUP ? ui::EventType::kKeyReleased
                                                   : ui::EventType::kKeyPressed,
                      key_code, dom_code, flags,
                      ui::XKeySymToDomKey(keysym, character), now);
}

}  // namespace

void CefBrowserPlatformDelegate::RenderViewReady() {
  if (smooth_scroll_) {
    smooth_scroll_->Abort();
  }
  auto* view = GetHostView(web_contents_);
  CHECK(view);
  view->SetRootWindowBoundsCallback(base::BindRepeating(
      [](base::WeakPtr<CefBrowserPlatformDelegate> self) {
        return self ? self->GetRootWindowBounds() : std::nullopt;
      },
      weak_ptr_factory_.GetWeakPtr()));
}

std::optional<gfx::Rect> CefBrowserPlatformDelegate::GetRootWindowBounds() {
  auto client = browser_ ? browser_->client() : nullptr;
  auto handler = client ? client->GetDisplayHandler() : nullptr;
  CefRect rect;
  if (handler && handler->GetRootWindowScreenRect(browser_.get(), rect) &&
      !rect.IsEmpty()) {
    return gfx::Rect(rect.x, rect.y, rect.width, rect.height);
  }
  return std::nullopt;
}

void CefBrowserPlatformDelegate::SendKeyEvent(const CefKeyEvent& event) {
  if (auto* view = GetHostView(web_contents_)) {
    ui::KeyEvent ui_event = TranslateUiKeyEvent(event);
    view->OnKeyEvent(&ui_event);
  }
}

void CefBrowserPlatformDelegate::SendMouseClickEvent(
    const CefMouseEvent& event,
    CefBrowserHost::MouseButtonType type,
    bool mouse_up,
    int click_count) {
  DCHECK_GE(click_count, 1);
  auto* view = GetHostView(web_contents_);
  if (!view) {
    return;
  }
  const gfx::Point location(event.x, event.y);
  ui::MouseEvent ui_event(
      mouse_up ? ui::EventType::kMouseReleased : ui::EventType::kMousePressed,
      gfx::PointF(location),
      gfx::PointF(GetScreenPoint(location, /*want_dip_coords=*/false)),
      base::TimeTicks::Now(), TranslateModifiers(event.modifiers),
      ChangedButton(type));
  ui_event.SetClickCount(click_count);
  view->OnMouseEvent(&ui_event);
}

void CefBrowserPlatformDelegate::SendMouseMoveEvent(const CefMouseEvent& event,
                                                    bool mouse_leave) {
  auto* view = GetHostView(web_contents_);
  if (!view) {
    return;
  }
  const gfx::Point location(event.x, event.y);
  ui::MouseEvent ui_event(
      mouse_leave ? ui::EventType::kMouseExited : ui::EventType::kMouseMoved,
      gfx::PointF(location),
      gfx::PointF(GetScreenPoint(location, /*want_dip_coords=*/false)),
      base::TimeTicks::Now(), TranslateModifiers(event.modifiers),
      mouse_leave ? 0 : HeldButton(event.modifiers));
  view->OnMouseEvent(&ui_event);
}

input::NativeWebKeyboardEvent CefBrowserPlatformDelegate::TranslateWebKeyEvent(
    const CefKeyEvent& event) const {
  ui::KeyEvent ui_event = TranslateUiKeyEvent(event);
  return event.type == KEYEVENT_CHAR
             ? input::NativeWebKeyboardEvent(ui_event, event.character)
             : input::NativeWebKeyboardEvent(ui_event);
}

void CefBrowserPlatformDelegate::NotifyMoveOrResizeStarted() {
  // Dismiss any existing popups.
  auto frame = browser_ ? browser_->GetMainFrame() : nullptr;
  if (frame && frame->IsValid()) {
    static_cast<CefFrameHostImpl*>(frame.get())->NotifyMoveOrResizeStarted();
  }
  if (native_window_) {
    native_window_->UpdateScreenBounds();
  }
}

void CefBrowserPlatformDelegate::SizeTo(int width, int height) {
  if (native_window_) {
    native_window_->SizeTo(width, height);
  }
}

void CefBrowserPlatformDelegate::ViewText(const std::string& text) {
  char path[] = "/tmp/CEFSourceXXXXXX";
  const int fd = mkstemp(path);
  if (fd == -1) {
    return;
  }

  FILE* file = fdopen(fd, "w+");
  if (!file) {
    return;
  }
  const bool written = fputs(text.c_str(), file) >= 0;
  fclose(file);

  const std::string name = std::string(path) + ".txt";
  if (!written || rename(path, name.c_str()) != 0) {
    return;
  }
  [[maybe_unused]] int result = system(("xdg-open " + name).c_str());
}

CefEventHandle CefBrowserPlatformDelegate::GetEventHandle(
    const input::NativeWebKeyboardEvent& event) const {
  // TODO(cef): We need to return an XEvent* from this method, but
  // |event.os_event->native_event()| now returns a ui::Event* instead.
  // See https://crbug.com/965991.
  return nullptr;
}
