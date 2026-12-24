// Copyright 2015 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/browser/browser_platform_delegate.h"

#import <Cocoa/Cocoa.h>

#include "base/apple/owned_objc.h"
#include "base/notimplemented.h"
#include "cef/include/internal/cef_types_mac.h"
#include "cef/libcef/browser/native/smooth_scroll.h"
#include "components/input/native_web_keyboard_event.h"
#include "content/browser/renderer_host/render_widget_host_view_mac.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/web_contents.h"
#include "third_party/blink/public/common/input/web_input_event.h"
#include "third_party/blink/public/common/input/web_mouse_event.h"
#include "ui/events/base_event_utils.h"

namespace {

NSTimeInterval currentEventTimestamp() {
  NSEvent* currentEvent = [NSApp currentEvent];
  if (currentEvent) {
    return [currentEvent timestamp];
  } else {
    // FIXME(API): In case there is no current event, the timestamp could be
    // obtained by getting the time since the application started. This involves
    // taking some more static functions from Chromium code.
    // Another option is to have the timestamp as a field in CefEvent structures
    // and let the client provide it.
    return 0;
  }
}

NSUInteger NativeModifiers(int cef_modifiers) {
  NSUInteger native_modifiers = 0;
  if (cef_modifiers & EVENTFLAG_SHIFT_DOWN) {
    native_modifiers |= NSEventModifierFlagShift;
  }
  if (cef_modifiers & EVENTFLAG_CONTROL_DOWN) {
    native_modifiers |= NSEventModifierFlagControl;
  }
  if (cef_modifiers & EVENTFLAG_ALT_DOWN) {
    native_modifiers |= NSEventModifierFlagOption;
  }
  if (cef_modifiers & EVENTFLAG_COMMAND_DOWN) {
    native_modifiers |= NSEventModifierFlagCommand;
  }
  if (cef_modifiers & EVENTFLAG_CAPS_LOCK_ON) {
    native_modifiers |= NSEventModifierFlagCapsLock;
  }
  if (cef_modifiers & EVENTFLAG_NUM_LOCK_ON) {
    native_modifiers |= NSEventModifierFlagNumericPad;
  }

  return native_modifiers;
}

content::RenderWidgetHostViewMac* GetHostView(
    content::WebContents* web_contents) {
  return web_contents ? static_cast<content::RenderWidgetHostViewMac*>(
                            web_contents->GetRenderWidgetHostView())
                      : nullptr;
}

int TranslateWebModifiers(uint32_t cef_modifiers) {
  using blink::WebInputEvent;
  static constexpr struct {
    uint32_t cef;
    int web;
  } kModifiers[] = {
      {EVENTFLAG_CAPS_LOCK_ON, WebInputEvent::kCapsLockOn},
      {EVENTFLAG_SHIFT_DOWN, WebInputEvent::kShiftKey},
      {EVENTFLAG_CONTROL_DOWN, WebInputEvent::kControlKey},
      {EVENTFLAG_ALT_DOWN, WebInputEvent::kAltKey},
      {EVENTFLAG_LEFT_MOUSE_BUTTON, WebInputEvent::kLeftButtonDown},
      {EVENTFLAG_MIDDLE_MOUSE_BUTTON, WebInputEvent::kMiddleButtonDown},
      {EVENTFLAG_RIGHT_MOUSE_BUTTON, WebInputEvent::kRightButtonDown},
      {EVENTFLAG_COMMAND_DOWN, WebInputEvent::kMetaKey},
      {EVENTFLAG_NUM_LOCK_ON, WebInputEvent::kNumLockOn},
      {EVENTFLAG_IS_KEY_PAD, WebInputEvent::kIsKeyPad},
      {EVENTFLAG_IS_LEFT, WebInputEvent::kIsLeft},
      {EVENTFLAG_IS_RIGHT, WebInputEvent::kIsRight},
      {EVENTFLAG_ALTGR_DOWN, WebInputEvent::kAltGrKey},
      {EVENTFLAG_IS_REPEAT, WebInputEvent::kIsAutoRepeat},
  };
  int result = 0;
  for (const auto& modifier : kModifiers) {
    if (cef_modifiers & modifier.cef) {
      result |= modifier.web;
    }
  }
  return result;
}

blink::WebMouseEvent::Button ClickedButton(
    CefBrowserHost::MouseButtonType type) {
  switch (type) {
    case MBT_LEFT:
      return blink::WebMouseEvent::Button::kLeft;
    case MBT_MIDDLE:
      return blink::WebMouseEvent::Button::kMiddle;
    case MBT_RIGHT:
      return blink::WebMouseEvent::Button::kRight;
    default:
      return blink::WebMouseEvent::Button::kNoButton;
  }
}

blink::WebMouseEvent::Button HeldButton(uint32_t cef_modifiers) {
  if (cef_modifiers & EVENTFLAG_LEFT_MOUSE_BUTTON) {
    return blink::WebMouseEvent::Button::kLeft;
  }
  if (cef_modifiers & EVENTFLAG_MIDDLE_MOUSE_BUTTON) {
    return blink::WebMouseEvent::Button::kMiddle;
  }
  return cef_modifiers & EVENTFLAG_RIGHT_MOUSE_BUTTON
             ? blink::WebMouseEvent::Button::kRight
             : blink::WebMouseEvent::Button::kNoButton;
}

blink::WebMouseEvent MakeMouseEvent(blink::WebInputEvent::Type type,
                                    blink::WebMouseEvent::Button button,
                                    int click_count,
                                    const CefMouseEvent& event,
                                    const gfx::Point& screen_point) {
  blink::WebMouseEvent result;
  result.SetType(type);
  result.button = button;
  result.click_count = click_count;
  result.SetPositionInWidget(event.x, event.y);
  result.SetPositionInScreen(screen_point.x(), screen_point.y());
  result.SetModifiers(result.GetModifiers() |
                      TranslateWebModifiers(event.modifiers));
  result.SetTimeStamp(base::TimeTicks() +
                      base::Seconds(currentEventTimestamp()));
  result.pointer_type = blink::WebPointerProperties::PointerType::kMouse;
  return result;
}

}  // namespace

void CefBrowserPlatformDelegate::RenderViewReady() {
  if (smooth_scroll_) {
    smooth_scroll_->Abort();
  }
}

void CefBrowserPlatformDelegate::SendKeyEvent(const CefKeyEvent& event) {
  if (!web_contents_) {
    return;
  }
  // RenderWidgetHostViewMac only knows which widget gets a key while AppKit is
  // dispatching one, and would drop this event.
  auto* frame = web_contents_->GetFocusedFrame();
  if (!frame) {
    frame = web_contents_->GetPrimaryMainFrame();
  }
  if (auto* host = frame ? frame->GetRenderWidgetHost() : nullptr) {
    host->ForwardKeyboardEvent(TranslateWebKeyEvent(event));
  }
}

void CefBrowserPlatformDelegate::SendMouseClickEvent(
    const CefMouseEvent& event,
    CefBrowserHost::MouseButtonType type,
    bool mouse_up,
    int click_count) {
  if (auto* view = GetHostView(web_contents_)) {
    blink::WebMouseEvent web_event = MakeMouseEvent(
        mouse_up ? blink::WebInputEvent::Type::kMouseUp
                 : blink::WebInputEvent::Type::kMouseDown,
        ClickedButton(type), click_count, event,
        GetScreenPoint(gfx::Point(event.x, event.y), /*want_dip_coords=*/true));
    view->RouteOrProcessMouseEvent(web_event);
  }
}

void CefBrowserPlatformDelegate::SendMouseMoveEvent(const CefMouseEvent& event,
                                                    bool mouse_leave) {
  if (auto* view = GetHostView(web_contents_)) {
    blink::WebMouseEvent web_event = MakeMouseEvent(
        mouse_leave ? blink::WebInputEvent::Type::kMouseLeave
                    : blink::WebInputEvent::Type::kMouseMove,
        mouse_leave ? blink::WebMouseEvent::Button::kNoButton
                    : HeldButton(event.modifiers),
        /*click_count=*/0, event,
        GetScreenPoint(gfx::Point(event.x, event.y), /*want_dip_coords=*/true));
    view->RouteOrProcessMouseEvent(web_event);
  }
}

input::NativeWebKeyboardEvent CefBrowserPlatformDelegate::TranslateWebKeyEvent(
    const CefKeyEvent& key_event) const {
  input::NativeWebKeyboardEvent result(
      blink::WebInputEvent::Type::kUndefined,
      blink::WebInputEvent::Modifiers::kNoModifiers, ui::EventTimeForNow());

  // Use a synthetic NSEvent in order to obtain the windowsKeyCode member from
  // the NativeWebKeyboardEvent constructor. This is the only member which can
  // not be easily translated (without hardcoding keyCodes)
  // Determining whether a modifier key is left or right seems to be done
  // through the key code as well.
  NSEventType event_type;
  if (key_event.character == 0 && key_event.unmodified_character == 0) {
    // Check if both character and unmodified_characther are empty to determine
    // if this was a NSEventTypeFlagsChanged event.
    // A dead key will have an empty character, but a non-empty unmodified
    // character
    event_type = NSEventTypeFlagsChanged;
  } else {
    switch (key_event.type) {
      case KEYEVENT_RAWKEYDOWN:
      case KEYEVENT_KEYDOWN:
      case KEYEVENT_CHAR:
        event_type = NSEventTypeKeyDown;
        break;
      case KEYEVENT_KEYUP:
        event_type = NSEventTypeKeyUp;
        break;
    }
  }

  NSString* charactersIgnoringModifiers =
      [[NSString alloc] initWithCharacters:reinterpret_cast<const unichar*>(
                                               &key_event.unmodified_character)
                                    length:1];
  NSString* characters = [[NSString alloc]
      initWithCharacters:reinterpret_cast<const unichar*>(&key_event.character)
                  length:1];

  NSEvent* synthetic_event =
      [NSEvent keyEventWithType:event_type
                             location:NSMakePoint(0, 0)
                        modifierFlags:NativeModifiers(key_event.modifiers)
                            timestamp:currentEventTimestamp()
                         windowNumber:0
                              context:nil
                           characters:characters
          charactersIgnoringModifiers:charactersIgnoringModifiers
                            isARepeat:NO
                              keyCode:key_event.native_key_code];

  result =
      input::NativeWebKeyboardEvent(base::apple::OwnedNSEvent(synthetic_event));
  if (key_event.type == KEYEVENT_CHAR) {
    result.SetType(blink::WebInputEvent::Type::kChar);
  }

  result.is_system_key = key_event.is_system_key;

  return result;
}

void CefBrowserPlatformDelegate::ViewText(const std::string& text) {
  // TODO(cef): Implement this functionality.
  NOTIMPLEMENTED();
}

CefEventHandle CefBrowserPlatformDelegate::GetEventHandle(
    const input::NativeWebKeyboardEvent& event) const {
  return CAST_NSEVENT_TO_CEF_EVENT_HANDLE(event.os_event.Get());
}
