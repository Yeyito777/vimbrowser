// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/aura_extra/window_position_in_root_monitor.h"

#include <map>
#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted.h"
#include "base/no_destructor.h"
#include "ui/aura/window.h"
#include "ui/aura/window_observer.h"

namespace aura_extra {

// Watches one window, and its ancestors through the watcher of its parent. All
// the tabs of a browser window have the same ancestors. With an observer per
// tab on each of them, every notification of those windows, such as the one for
// showing a tab, would visit all the tabs.
class WindowPositionInRootMonitor::Watcher
    : public base::RefCounted<WindowPositionInRootMonitor::Watcher>,
      public aura::WindowObserver {
 public:
  // Returns the watcher of `window`.
  static scoped_refptr<Watcher> Get(aura::Window* window) {
    if (auto it = GetWatchers().find(window); it != GetWatchers().end()) {
      return it->second;
    }
    return base::WrapRefCounted(new Watcher(window));
  }

  Watcher(const Watcher&) = delete;
  Watcher& operator=(const Watcher&) = delete;

  base::CallbackListSubscription Add(base::RepeatingClosure callback) {
    return callbacks_.Add(std::move(callback));
  }

 private:
  friend class base::RefCounted<Watcher>;

  explicit Watcher(aura::Window* window) : window_(window) {
    GetWatchers().emplace(window, this);
    window->AddObserver(this);
    SetParent(window->parent());
  }

  ~Watcher() override {
    if (window_) {
      GetWatchers().erase(window_);
      window_->RemoveObserver(this);
    }
  }

  static std::map<aura::Window*, Watcher*>& GetWatchers() {
    static base::NoDestructor<std::map<aura::Window*, Watcher*>> watchers;
    return *watchers;
  }

  void SetParent(aura::Window* parent) {
    parent_subscription_ = {};
    parent_ = parent ? Get(parent) : nullptr;
    if (parent_) {
      parent_subscription_ = parent_->Add(
          base::BindRepeating(&Watcher::Notify, base::Unretained(this)));
    }
  }

  void Notify() {
    // A callback may delete the last monitor that uses this.
    scoped_refptr<Watcher> protect(this);
    callbacks_.Notify();
  }

  // aura::WindowObserver:
  void OnWindowDestroyed(aura::Window* window) override {
    // The window was removed from its parent before this, and it no longer has
    // observers.
    DCHECK(!parent_);
    GetWatchers().erase(window);
    window_ = nullptr;
  }

  void OnWindowParentChanged(aura::Window* window,
                             aura::Window* parent) override {
    SetParent(parent);
    // When adding to a root, notify the callbacks.
    if (window->GetRootWindow()) {
      Notify();
    }
  }

  void OnWindowBoundsChanged(aura::Window* window,
                             const gfx::Rect& old_bounds,
                             const gfx::Rect& new_bounds,
                             ui::PropertyChangeReason reason) override {
    if (old_bounds.origin() != new_bounds.origin() && window->GetRootWindow()) {
      Notify();
    }
  }

  // Null once the window is destroyed.
  raw_ptr<aura::Window> window_;
  scoped_refptr<Watcher> parent_;
  base::CallbackListSubscription parent_subscription_;
  base::RepeatingClosureList callbacks_;
};

WindowPositionInRootMonitor::WindowPositionInRootMonitor(
    aura::Window* window,
    base::RepeatingClosure callback)
    : watcher_(Watcher::Get(window)),
      subscription_(watcher_->Add(std::move(callback))) {}

WindowPositionInRootMonitor::~WindowPositionInRootMonitor() = default;

}  // namespace aura_extra
