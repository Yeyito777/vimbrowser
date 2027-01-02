#include "sidebar_pointer.h"

#if defined(__linux__)
#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <utility>

#include "platform_compat.h"
#endif

namespace vimbrowser {

#if !defined(__linux__)
void SidebarPointer::Start(unsigned long, Callback) {}
void SidebarPointer::Stop() {}
void SidebarPointer::FollowMotion(bool) {}
void SidebarPointer::SetArea(double, double, double) {}
#else

void SidebarPointer::Start(unsigned long window, Callback callback) {
  if (!window || thread_.joinable() || PipeCloseOnExec(wake_) != 0) return;
  running_ = true;
  thread_ = std::thread(&SidebarPointer::Run, this, window, std::move(callback));
}

void SidebarPointer::Stop() {
  if (!thread_.joinable()) return;
  running_ = false;
  Wake();
  thread_.join();
  close(wake_[0]);
  close(wake_[1]);
  wake_[0] = wake_[1] = -1;
}

void SidebarPointer::SetArea(double width, double height, double row_height) {
  const bool moved = width_.exchange(width) != width;
  const bool resized = height_.exchange(height) != height;
  row_height_ = row_height;
  if ((moved || resized) && thread_.joinable()) Wake();
}

void SidebarPointer::FollowMotion(bool follow) {
  if (follow_.exchange(follow) != follow && thread_.joinable()) Wake();
}

void SidebarPointer::Wake() {
  const char byte = 0;
  [[maybe_unused]] const auto written = write(wake_[1], &byte, 1);
}

void SidebarPointer::Run(unsigned long window, Callback callback) {
  Display* display = XOpenDisplay(nullptr);
  if (!display) return;
  int opcode = 0, event_base = 0, error_base = 0, major = 2, minor = 2;
  if (!XQueryExtension(display, "XInputExtension", &opcode, &event_base,
                       &error_base) ||
      XIQueryVersion(display, &major, &minor) != Success) {
    XCloseDisplay(display);
    return;
  }

  const auto select = [&](int type, bool on) {
    unsigned char bits[XIMaskLen(XI_LASTEVENT)] = {};
    if (on) XISetMask(bits, type);
    XIEventMask mask{XIAllMasterDevices, sizeof(bits), bits};
    XISelectEvents(display, window, &mask, 1);
  };

  // An invisible child window marks the sidebar. Only right presses stay with
  // it: everything else goes on to the browser's window as if it was not there.
  const Window area = XCreateWindow(display, window, 0, 0, 1, 1, 0, 0,
                                    InputOnly, CopyFromParent, 0, nullptr);
  unsigned char press_bits[XIMaskLen(XI_LASTEVENT)] = {};
  XISetMask(press_bits, XI_ButtonPress);
  XIEventMask press_mask{XIAllMasterDevices, sizeof(press_bits), press_bits};
  XIGrabModifiers modifiers{static_cast<int>(XIAnyModifier), 0};
  XIGrabButton(display, XIAllMasterDevices, 3, area, None, XIGrabModeAsync,
               XIGrabModeAsync, False, &press_mask, 1, &modifiers);
  XSelectInput(display, window, StructureNotifyMask);

  int width = 1, height = 1;
  XWindowAttributes attributes;
  if (XGetWindowAttributes(display, window, &attributes)) {
    width = std::max(1, attributes.width);
    height = std::max(1, attributes.height);
  }
  int area_width = 0, area_height = 0;
  const auto place_area = [&] {
    const int w = static_cast<int>(width_ * width);
    const int h = static_cast<int>(height_ * height);
    if (w == area_width && h == area_height) return;
    if (w <= 0 || h <= 0) {
      XUnmapWindow(display, area);
    } else {
      XMoveResizeWindow(display, area, 0, 0, w, h);
      XMapRaised(display, area);
    }
    area_width = w;
    area_height = h;
  };
  const auto inside = [&](double x, double y) {
    return x >= 0 && y >= 0 && x < width_ && y < height_;
  };

  bool following = false;
  int last_row = -1;
  while (running_) {
    while (XPending(display)) {
      XEvent event;
      XNextEvent(display, &event);
      if (event.type == ConfigureNotify && event.xconfigure.window == window) {
        width = std::max(1, event.xconfigure.width);
        height = std::max(1, event.xconfigure.height);
      }
      if (event.type != GenericEvent || event.xcookie.extension != opcode ||
          !XGetEventData(display, &event.xcookie)) {
        continue;
      }
      if (event.xcookie.evtype == XI_ButtonPress) {
        const auto* press = static_cast<XIDeviceEvent*>(event.xcookie.data);
        const double x = press->event_x / width, y = press->event_y / height;
        if (press->detail == 3 && inside(x, y)) callback(true, x, y);
      } else if (event.xcookie.evtype == XI_Motion && follow_) {
        const auto* motion = static_cast<XIDeviceEvent*>(event.xcookie.data);
        const double x = motion->event_x / width, y = motion->event_y / height;
        const int row = inside(x, y) ? static_cast<int>(y / row_height_) : -1;
        if (row != last_row && row >= 0) callback(false, x, y);
        last_row = row;
      }
      XFreeEventData(display, &event.xcookie);
    }

    if (const bool follow = follow_; follow != following) {
      following = follow;
      last_row = -1;
      select(XI_Motion, follow);
    }
    place_area();
    XFlush(display);
    pollfd waiting[2] = {{ConnectionNumber(display), POLLIN, 0},
                         {wake_[0], POLLIN, 0}};
    if (XPending(display)) continue;
    if (poll(waiting, 2, -1) < 0) continue;
    if (waiting[1].revents) {
      char drained[16];
      [[maybe_unused]] const auto count = read(wake_[0], drained, sizeof(drained));
    }
    if (waiting[0].revents & (POLLERR | POLLHUP)) break;
  }
  XCloseDisplay(display);
}
#endif

}  // namespace vimbrowser
