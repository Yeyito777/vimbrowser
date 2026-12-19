#include "browser_window.h"
#include "browser_window_internal.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <iostream>
#include <optional>
#include <unordered_map>
#include <vector>

#if defined(__linux__)
#include <poll.h>
#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
#include "platform_compat.h"
#endif

#include "include/base/cef_callback.h"
#include "include/wrapper/cef_closure_task.h"

namespace vimbrowser {

void BrowserWindow::StartA26TouchWatcher() {
#if defined(__linux__)
  // Only the phone needs raw master-device contacts to classify a page
  // gesture separately from the system's bottom-edge swipe. Desktop mouse
  // input always travels through the target Views widget.
  if (!a26_shell_ || a26_touch_thread_.joinable() ||
      PipeCloseOnExec(a26_touch_shutdown_) != 0) return;
  UpdateA26MouseBounds();
  a26_touch_running_ = true;
  a26_touch_thread_ = std::thread(&BrowserWindow::RunA26TouchWatcher, this);
#endif
}

void BrowserWindow::StopA26TouchWatcher() {
#if defined(__linux__)
  if (!a26_touch_thread_.joinable()) return;
  a26_touch_running_ = false;
  close(a26_touch_shutdown_[1]);
  a26_touch_thread_.join();
  close(a26_touch_shutdown_[0]);
  a26_touch_shutdown_[0] = a26_touch_shutdown_[1] = -1;
#endif
}

void BrowserWindow::RunA26TouchWatcher() {
#if defined(__linux__)
  Display *display = XOpenDisplay(nullptr);
  if (!display) {
    a26_touch_running_.store(false);
    return;
  }

  int xi_opcode = 0;
  int xi_event = 0;
  int xi_error = 0;
  if (!XQueryExtension(display, "XInputExtension", &xi_opcode, &xi_event,
                       &xi_error)) {
    XCloseDisplay(display);
    a26_touch_running_.store(false);
    return;
  }

  int xi_major = 2;
  int xi_minor = 2;
  if (XIQueryVersion(display, &xi_major, &xi_minor) != Success) {
    XCloseDisplay(display);
    a26_touch_running_.store(false);
    return;
  }

  Window root = DefaultRootWindow(display);
  auto toplevel_for_window = [display, root](Window window) {
    Window current = window;
    while (current != 0 && current != root) {
      Window query_root = 0;
      Window parent = 0;
      Window *children = nullptr;
      unsigned int child_count = 0;
      if (!XQueryTree(display, current, &query_root, &parent, &children,
                      &child_count)) {
        return Window{0};
      }
      if (children) {
        XFree(children);
      }
      if (parent == root || parent == 0) {
        return current;
      }
      current = parent;
    }
    return current;
  };

  struct A26MouseHit {
    int control_index = -1;
    Window browser_toplevel = 0;
    int root_x = 0;
    int root_y = 0;
  };

  struct A26TouchHit {
    bool inside_page = false;
    int logical_x = 0;
    int logical_y = 0;
  };

  auto a26_hit_test = [&]() {
    A26MouseHit hit;
    const Window browser_window =
        static_cast<Window>(a26_mouse_window_.load());
    if (!browser_window || a26_menu_visible_) {
      return hit;
    }

    Window root_return = 0;
    Window child_return = 0;
    int root_x = 0;
    int root_y = 0;
    int win_x = 0;
    int win_y = 0;
    unsigned int buttons = 0;
    if (!XQueryPointer(display, root, &root_return, &child_return, &root_x,
                       &root_y, &win_x, &win_y, &buttons)) {
      return hit;
    }
    hit.root_x = root_x;
    hit.root_y = root_y;

    hit.browser_toplevel = toplevel_for_window(browser_window);
    if (hit.browser_toplevel == 0 || child_return != hit.browser_toplevel) {
      hit.browser_toplevel = 0;
      return hit;
    }

    const int layout_width = a26_layout_width_.load();
    const int layout_height = a26_layout_height_.load();
    XWindowAttributes attributes = {};
    int window_root_x = 0;
    int window_root_y = 0;
    Window translated_child = 0;
    if (layout_width <= 0 || layout_height <= 0 ||
        !XGetWindowAttributes(display, hit.browser_toplevel, &attributes) ||
        attributes.width <= 0 || attributes.height <= 0 ||
        !XTranslateCoordinates(display, hit.browser_toplevel, root, 0, 0,
                               &window_root_x, &window_root_y,
                               &translated_child) ||
        root_x < window_root_x || root_y < window_root_y ||
        root_x >= window_root_x + attributes.width ||
        root_y >= window_root_y + attributes.height) {
      hit.browser_toplevel = 0;
      return hit;
    }

    // XInput reports physical root pixels while CEF Views uses DIP. Derive the
    // current scale from the actual X11 top-level size so forced/non-integer
    // device scales hit the same logical rectangles that were laid out above.
    const int logical_x =
        (root_x - window_root_x) * layout_width / attributes.width;
    const int logical_y =
        (root_y - window_root_y) * layout_height / attributes.height;
    const int control_top = layout_height - kA26ChromeHeight + 6;
    if (logical_y < control_top ||
        logical_y >= control_top + kA26TouchControlHeight) {
      hit.browser_toplevel = 0;
      return hit;
    }

    const int back_left = 6;
    const int forward_left = back_left + kA26HistoryButtonWidth + 4;
    const int tabs_right = layout_width - 6;
    const int tabs_left = tabs_right - kA26TabsButtonWidth;
    const int reload_right = tabs_left - 4;
    const int reload_left = reload_right - kA26ReloadButtonWidth;
    const int url_left = forward_left + kA26HistoryButtonWidth + 4;
    const int url_right = reload_left - 4;
    if (logical_x >= back_left &&
        logical_x < back_left + kA26HistoryButtonWidth) {
      hit.control_index = 0;
    } else if (logical_x >= forward_left &&
               logical_x < forward_left + kA26HistoryButtonWidth) {
      hit.control_index = 1;
    } else if (logical_x >= url_left && logical_x < url_right) {
      hit.control_index = 2;
    } else if (logical_x >= reload_left && logical_x < reload_right) {
      hit.control_index = 3;
    } else if (logical_x >= tabs_left && logical_x < tabs_right) {
      hit.control_index = 4;
    } else {
      hit.browser_toplevel = 0;
    }
    return hit;
  };

  auto a26_touch_hit_test = [&](double raw_root_x, double raw_root_y) {
    A26TouchHit hit;
    const Window browser_window =
        static_cast<Window>(a26_mouse_window_.load());
    if (!browser_window || a26_menu_visible_ || !std::isfinite(raw_root_x) ||
        !std::isfinite(raw_root_y)) {
      return hit;
    }

    const Window browser_toplevel = toplevel_for_window(browser_window);
    const int layout_width = a26_layout_width_.load();
    const int layout_height = a26_layout_height_.load();
    XWindowAttributes attributes = {};
    int window_root_x = 0;
    int window_root_y = 0;
    Window translated_child = 0;
    if (browser_toplevel == 0 || layout_width <= 0 || layout_height <= 0 ||
        !XGetWindowAttributes(display, browser_toplevel, &attributes) ||
        attributes.map_state != IsViewable || attributes.width <= 0 ||
        attributes.height <= 0 ||
        !XTranslateCoordinates(display, browser_toplevel, root, 0, 0,
                               &window_root_x, &window_root_y,
                               &translated_child)) {
      return hit;
    }

    const int root_x = static_cast<int>(std::lround(raw_root_x));
    const int root_y = static_cast<int>(std::lround(raw_root_y));
    if (root_x < window_root_x || root_y < window_root_y ||
        root_x >= window_root_x + attributes.width ||
        root_y >= window_root_y + attributes.height) {
      return hit;
    }

    hit.logical_x =
        (root_x - window_root_x) * layout_width / attributes.width;
    hit.logical_y =
        (root_y - window_root_y) * layout_height / attributes.height;
    const int page_height = std::max(0, layout_height - kA26ChromeHeight);
    const int root_height = DisplayHeight(display, DefaultScreen(display));
    // Moon owns the physical bottom-edge close gesture. Do not scroll the page
    // for a contact that begins in its 180px reservation.
    hit.inside_page = hit.logical_y >= 0 && hit.logical_y < page_height &&
                      root_y < root_height - 180;
    return hit;
  };

  auto raw_touch_axis = [](const XIRawEvent* event,
                           int wanted) -> std::optional<double> {
    if (!event || !event->valuators.mask || !event->raw_values || wanted < 0) {
      return std::nullopt;
    }
    int value_index = 0;
    for (int axis = 0; axis < event->valuators.mask_len * 8; ++axis) {
      if (!XIMaskIsSet(event->valuators.mask, axis)) {
        continue;
      }
      const double value = event->raw_values[value_index++];
      if (axis == wanted) {
        return std::isfinite(value) ? std::optional<double>(value)
                                    : std::nullopt;
      }
    }
    return std::nullopt;
  };

  unsigned char mask[XIMaskLen(XI_LASTEVENT)] = {};
  XISetMask(mask, XI_RawButtonPress);
  XISetMask(mask, XI_RawButtonRelease);
  XISetMask(mask, XI_RawMotion);
  // Synthetic XTEST presses from Moon need not have a raw counterpart.
  XISetMask(mask, XI_ButtonPress);
  XISetMask(mask, XI_ButtonRelease);
  XISetMask(mask, XI_Motion);
  XIEventMask event_masks[2] = {};
  event_masks[0].deviceid = XIAllMasterDevices;
  event_masks[0].mask_len = sizeof(mask);
  event_masks[0].mask = mask;
  int event_mask_count = 1;
  unsigned char touch_mask[XIMaskLen(XI_LASTEVENT)] = {};
  const bool raw_touch_supported =
      xi_major > 2 || (xi_major == 2 && xi_minor >= 2);
  if (raw_touch_supported) {
    XISetMask(touch_mask, XI_RawTouchBegin);
    XISetMask(touch_mask, XI_RawTouchUpdate);
    XISetMask(touch_mask, XI_RawTouchEnd);
    // Raw touch is reported through the attached master as well as the slave.
    // Selecting all devices can duplicate a physical contact on some X servers.
    event_masks[1].deviceid = XIAllMasterDevices;
    event_masks[1].mask_len = sizeof(touch_mask);
    event_masks[1].mask = touch_mask;
    event_mask_count = 2;
    std::cerr << "vimbrowser: A26 raw touch gestures ready (XI " << xi_major
              << '.' << xi_minor << ")" << std::endl;
  }
  XISelectEvents(display, root, event_masks, event_mask_count);
  XFlush(display);

  const int fd = ConnectionNumber(display);
  Time last_button_time = 0;
  int last_button_detail = 0;
  bool last_button_event_was_raw = false;
  int a26_pressed_control = -1;
  bool a26_page_pressed = false;
  int a26_press_root_x = 0;
  int a26_press_root_y = 0;
  bool a26_press_moved = false;
  struct A26TouchContact {
    double start_root_x = 0.0;
    double start_root_y = 0.0;
    double root_x = 0.0;
    double root_y = 0.0;
    int start_logical_x = 0;
    int start_logical_y = 0;
    int logical_x = 0;
    int logical_y = 0;
    bool page_owned = false;
    bool scrolling = false;
  };
  std::unordered_map<int, A26TouchContact> a26_touches;
  double pinch_reference_distance = 0.0;
  while (a26_touch_running_.load()) {
    // Xlib can buffer input while querying window geometry. Drain it before
    // blocking on the connection. Closing the write end wakes an idle poll.
    if (!XPending(display)) {
      pollfd fds[] = {{fd, POLLIN, 0}, {a26_touch_shutdown_[0], POLLIN, 0}};
      if (poll(fds, 2, -1) < 0) {
        if (errno == EINTR) continue;
        break;
      }
      if (fds[1].revents || !(fds[0].revents & POLLIN)) break;
    }

    while (a26_touch_running_.load() && XPending(display) > 0) {
      XEvent xevent;
      XNextEvent(display, &xevent);
      if (xevent.xcookie.type != GenericEvent ||
          xevent.xcookie.extension != xi_opcode ||
          !XGetEventData(display, &xevent.xcookie)) {
        continue;
      }

      if (xevent.xcookie.evtype == XI_RawTouchBegin ||
          xevent.xcookie.evtype == XI_RawTouchUpdate ||
          xevent.xcookie.evtype == XI_RawTouchEnd) {
        auto* raw = static_cast<XIRawEvent*>(xevent.xcookie.data);
        if (raw) {
          if (xevent.xcookie.evtype == XI_RawTouchBegin) {
            const std::optional<double> root_x = raw_touch_axis(raw, 0);
            const std::optional<double> root_y = raw_touch_axis(raw, 1);
            if (root_x && root_y) {
              const A26TouchHit hit = a26_touch_hit_test(*root_x, *root_y);
              A26TouchContact contact;
              contact.start_root_x = contact.root_x = *root_x;
              contact.start_root_y = contact.root_y = *root_y;
              contact.start_logical_x = contact.logical_x = hit.logical_x;
              contact.start_logical_y = contact.logical_y = hit.logical_y;
              contact.page_owned = hit.inside_page;
              a26_touches[raw->detail] = contact;
            }
          } else if (xevent.xcookie.evtype == XI_RawTouchUpdate) {
            auto contact_it = a26_touches.find(raw->detail);
            if (contact_it != a26_touches.end()) {
              A26TouchContact& contact = contact_it->second;
              const int previous_logical_x = contact.logical_x;
              const int previous_logical_y = contact.logical_y;
              if (const std::optional<double> root_x = raw_touch_axis(raw, 0)) {
                contact.root_x = *root_x;
              }
              if (const std::optional<double> root_y = raw_touch_axis(raw, 1)) {
                contact.root_y = *root_y;
              }
              const A26TouchHit hit =
                  a26_touch_hit_test(contact.root_x, contact.root_y);
              if (hit.logical_x || hit.logical_y || hit.inside_page) {
                contact.logical_x = hit.logical_x;
                contact.logical_y = hit.logical_y;
              }

              std::vector<A26TouchContact*> page_contacts;
              for (auto& [id, candidate] : a26_touches) {
                (void)id;
                if (candidate.page_owned) {
                  page_contacts.push_back(&candidate);
                }
              }
              if (page_contacts.size() >= 2) {
                for (A26TouchContact* candidate : page_contacts) {
                  candidate->scrolling = true;
                }
                const double dx = page_contacts[0]->root_x -
                                  page_contacts[1]->root_x;
                const double dy = page_contacts[0]->root_y -
                                  page_contacts[1]->root_y;
                const double distance = std::hypot(dx, dy);
                if (pinch_reference_distance <= 0.0) {
                  pinch_reference_distance = distance;
                } else if (distance >= pinch_reference_distance * 1.18) {
                  CefRefPtr<BrowserWindow> self = this;
                  CefPostTask(TID_UI,
                              base::BindOnce(&BrowserWindow::HandleA26PinchZoom,
                                             self, true));
                  pinch_reference_distance = distance;
                } else if (distance <= pinch_reference_distance / 1.18) {
                  CefRefPtr<BrowserWindow> self = this;
                  CefPostTask(TID_UI,
                              base::BindOnce(&BrowserWindow::HandleA26PinchZoom,
                                             self, false));
                  pinch_reference_distance = distance;
                }
              } else {
                pinch_reference_distance = 0.0;
                if (contact.page_owned) {
                  const double total_dx = contact.root_x - contact.start_root_x;
                  const double total_dy = contact.root_y - contact.start_root_y;
                  if (contact.scrolling || std::hypot(total_dx, total_dy) >= 18.0) {
                    const int content_dx = contact.scrolling
                                               ? previous_logical_x - contact.logical_x
                                               : contact.start_logical_x -
                                                     contact.logical_x;
                    const int content_dy = contact.scrolling
                                               ? previous_logical_y - contact.logical_y
                                               : contact.start_logical_y -
                                                     contact.logical_y;
                    contact.scrolling = true;
                    if (content_dx != 0 || content_dy != 0) {
                      CefRefPtr<BrowserWindow> self = this;
                      CefPostTask(
                          TID_UI,
                          base::BindOnce(&BrowserWindow::HandleA26TouchScroll,
                                         self, contact.logical_x,
                                         contact.logical_y, content_dx,
                                         content_dy));
                    }
                  }
                }
              }
            }
          } else {
            a26_touches.erase(raw->detail);
            if (a26_touches.size() < 2) {
              pinch_reference_distance = 0.0;
            }
          }
        }
      } else if (xevent.xcookie.evtype == XI_RawMotion ||
          xevent.xcookie.evtype == XI_Motion) {
        if (a26_pressed_control >= 0 || a26_page_pressed) {
          const auto hit = a26_hit_test();
          const int dx = hit.root_x - a26_press_root_x;
          const int dy = hit.root_y - a26_press_root_y;
          if ((a26_pressed_control >= 0 &&
               hit.control_index != a26_pressed_control) ||
              dx * dx + dy * dy > 35 * 35) {
            a26_press_moved = true;
          }
        }
      } else if (xevent.xcookie.evtype == XI_RawButtonPress ||
                 xevent.xcookie.evtype == XI_ButtonPress) {
        int detail = 0;
        Time event_time = 0;
        if (xevent.xcookie.evtype == XI_RawButtonPress) {
          auto* raw = static_cast<XIRawEvent*>(xevent.xcookie.data);
          if (raw) {
            detail = raw->detail;
            event_time = raw->time;
          }
        } else {
          auto* device = static_cast<XIDeviceEvent*>(xevent.xcookie.data);
          if (device) {
            detail = device->detail;
            event_time = device->time;
          }
        }
        const bool button_event_is_raw =
            xevent.xcookie.evtype == XI_RawButtonPress;
        const bool duplicate_button_event =
            detail == last_button_detail && event_time == last_button_time &&
            button_event_is_raw != last_button_event_was_raw;
        if (!duplicate_button_event) {
          last_button_detail = detail;
          last_button_time = event_time;
          last_button_event_was_raw = button_event_is_raw;
        }
        if (detail == 1 && !duplicate_button_event) {
          const auto hit = a26_hit_test();
          if (hit.control_index >= 0) {
            // Phone navigation activates on release after gesture
            // classification. Acting on press races Moon's swipe-to-close
            // recognizer and can execute again when Moon forwards the tap.
            a26_pressed_control = hit.control_index;
            a26_press_root_x = hit.root_x;
            a26_press_root_y = hit.root_y;
            a26_press_moved = false;
          } else if (hit.browser_toplevel != 0) {
            // A page field can remain focused after Moon's Hide key. Remember
            // an ordinary page tap so the post-DOM-focus state can request the
            // keyboard again even when no new focus-change notification fires.
            a26_page_pressed = true;
            a26_press_root_x = hit.root_x;
            a26_press_root_y = hit.root_y;
            a26_press_moved = false;
          }
        }
      } else if (xevent.xcookie.evtype == XI_RawButtonRelease ||
                 xevent.xcookie.evtype == XI_ButtonRelease) {
        int detail = 0;
        if (xevent.xcookie.evtype == XI_RawButtonRelease) {
          auto* raw = static_cast<XIRawEvent*>(xevent.xcookie.data);
          if (raw) {
            detail = raw->detail;
          }
        } else {
          auto* device = static_cast<XIDeviceEvent*>(xevent.xcookie.data);
          if (device) {
            detail = device->detail;
          }
        }
        if (detail == 1 && (a26_pressed_control >= 0 || a26_page_pressed)) {
          const int pressed_control = a26_pressed_control;
          const bool page_pressed = a26_page_pressed;
          const auto hit = a26_hit_test();
          a26_pressed_control = -1;
          a26_page_pressed = false;
          if (!a26_press_moved && pressed_control >= 0 &&
              hit.control_index == pressed_control) {
            CefRefPtr<BrowserWindow> self = this;
            CefPostTask(
                TID_UI,
                base::BindOnce(&BrowserWindow::HandleA26MouseControl, self,
                               static_cast<size_t>(pressed_control)));
          } else if (!a26_press_moved && page_pressed &&
                     hit.browser_toplevel != 0 &&
                     hit.control_index < 0) {
            CefRefPtr<BrowserWindow> self = this;
            CefPostDelayedTask(
                TID_UI,
                base::BindOnce(&BrowserWindow::SyncA26KeyboardForActivePage,
                               self),
                180);
          }
        }
      }
      XFreeEventData(display, &xevent.xcookie);
    }
  }

  XCloseDisplay(display);
#endif
}

void BrowserWindow::UpdateA26MouseBounds() {
  if (!window_ || !a26_shell_ || !a26_navigation_panel_) {
    a26_layout_width_.store(0);
    a26_layout_height_.store(0);
    a26_mouse_window_.store(0);
    return;
  }

  const CefRect bounds = window_->GetBounds();
  a26_layout_width_.store(std::max(1, bounds.width));
  a26_layout_height_.store(std::max(1, bounds.height));
#if defined(__linux__)
  a26_mouse_window_.store(
      static_cast<unsigned long>(window_->GetWindowHandle()));
#else
  a26_mouse_window_.store(0);
#endif
}

}  // namespace vimbrowser
