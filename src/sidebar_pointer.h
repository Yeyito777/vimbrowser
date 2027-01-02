#pragma once

#include <atomic>
#include <functional>
#include <thread>

namespace vimbrowser {

// The sidebar's rows report left presses and the wheel. This adds the rest on
// X11: right presses, which would otherwise open the text menu that Chromium
// gives every textfield (Undo, Cut, Copy...), and motion while that is wanted.
// Elsewhere it does nothing.
class SidebarPointer {
 public:
  // Called on the watching thread with a place inside the window, each
  // coordinate from 0 to 1.
  using Callback = std::function<void(bool right_press, double x, double y)>;

  ~SidebarPointer() { Stop(); }

  void Start(unsigned long window, Callback callback);
  void Stop();
  // The part of the window that matters, as fractions, and the height of one
  // row. Motion is only reported inside it and once per row.
  void SetArea(double width, double height, double row_height);
  void FollowMotion(bool follow);

 private:
  void Run(unsigned long window, Callback callback);
  void Wake();

  std::thread thread_;
  int wake_[2] = {-1, -1};
  std::atomic<bool> running_{false};
  std::atomic<bool> follow_{false};
  std::atomic<double> width_{0}, height_{0}, row_height_{1};
};

}  // namespace vimbrowser
