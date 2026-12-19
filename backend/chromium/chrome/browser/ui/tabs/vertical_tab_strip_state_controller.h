// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_VERTICAL_TAB_STRIP_STATE_CONTROLLER_H_
#define CHROME_BROWSER_UI_TABS_VERTICAL_TAB_STRIP_STATE_CONTROLLER_H_

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;
class PrefService;

namespace actions {
class ActionItem;
}  // namespace actions

namespace tabs {

class VerticalTabStripStateController {
 public:
  DECLARE_USER_DATA(VerticalTabStripStateController);

  class ScopedEnableStateLock {
   public:
    explicit ScopedEnableStateLock(
        base::WeakPtr<VerticalTabStripStateController> controller);
    ScopedEnableStateLock(const ScopedEnableStateLock&) = delete;
    ScopedEnableStateLock& operator=(const ScopedEnableStateLock&) = delete;
    ~ScopedEnableStateLock();

   private:
    base::WeakPtr<VerticalTabStripStateController> controller_;
  };

  explicit VerticalTabStripStateController(
      BrowserWindowInterface* browser_window,
      PrefService* pref_service,
      actions::ActionItem* root_action_item);
  VerticalTabStripStateController(const VerticalTabStripStateController&) =
      delete;
  VerticalTabStripStateController& operator=(
      const VerticalTabStripStateController&) = delete;
  ~VerticalTabStripStateController() = default;

  static const VerticalTabStripStateController* From(
      const BrowserWindowInterface* browser_window);
  static VerticalTabStripStateController* From(
      BrowserWindowInterface* browser_window);

  bool ShouldDisplayVerticalTabs() const;
  void SetVerticalTabsEnabled(bool enabled);

  std::unique_ptr<ScopedEnableStateLock> GetEnableStateLock();

  bool IsCollapsed() const;
  void SetCollapsed(bool collapsed);

  int GetUncollapsedWidth() const;
  void SetUncollapsedWidth(int width);

  const VerticalTabStripState& GetState() const { return state_; }
  void SetState(const VerticalTabStripState& state);

  using StateChangedCallback =
      base::RepeatingCallback<void(VerticalTabStripStateController*)>;
  base::CallbackListSubscription RegisterOnCollapseChanged(
      StateChangedCallback callback);
  base::CallbackListSubscription RegisterOnModeWillChange(
      StateChangedCallback callback);
  base::CallbackListSubscription RegisterOnModeChanged(
      StateChangedCallback callback);

 private:
  void NotifyCollapseChanged();
  void NotifyModeWillChange();
  void NotifyModeChanged();

  void OnModeChanged();

  // Update the Collapse Button's Action Item (kActionToggleCollapseVertical)
  // based on the Vertical Tab Strip's Collapse State.
  void UpdateCollapseActionItem();

  void OnLockCreated();
  void OnLockDestroyed();

  const raw_ptr<PrefService> pref_service_;
  PrefChangeRegistrar pref_change_registrar_;
  raw_ptr<actions::ActionItem> root_action_item_;
  raw_ptr<BrowserWindowInterface> browser_window_;

  VerticalTabStripState state_;

  base::RepeatingCallbackList<void(VerticalTabStripStateController*)>
      on_collapse_changed_callback_list_;
  base::RepeatingCallbackList<void(VerticalTabStripStateController*)>
      on_mode_will_change_callback_list_;
  base::RepeatingCallbackList<void(VerticalTabStripStateController*)>
      on_mode_changed_callback_list_;
  ui::ScopedUnownedUserData<VerticalTabStripStateController>
      scoped_unowned_user_data_;

  bool is_vertical_tabs_enabled_ = false;
  int enable_state_lock_count_ = 0;

  base::WeakPtrFactory<VerticalTabStripStateController> weak_ptr_factory_{this};
};

}  // namespace tabs

#endif  // CHROME_BROWSER_UI_TABS_VERTICAL_TAB_STRIP_STATE_CONTROLLER_H_
