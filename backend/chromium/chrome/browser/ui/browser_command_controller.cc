// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/browser_command_controller.h"

#include <stddef.h>

#include <algorithm>
#include <string>

#include "base/check_deref.h"
#include "base/command_line.h"
#include "base/debug/debugging_buildflags.h"
#include "base/debug/profiler.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/i18n/rtl.h"
#include "base/metrics/histogram_functions.h"
#include "base/metrics/user_metrics.h"
#include "base/time/time.h"
#include "build/branding_buildflags.h"
#include "build/build_config.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/defaults.h"
#include "chrome/browser/devtools/devtools_window.h"
#include "chrome/browser/devtools/features.h"
#include "chrome/browser/feedback/public/feedback_source.h"
#include "chrome/browser/feedback/show_feedback_page.h"
#include "chrome/browser/lifetime/application_lifetime.h"
#include "chrome/browser/prefs/incognito_mode_prefs.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_window.h"
#include "chrome/browser/sessions/tab_restore_service_factory.h"
#include "chrome/browser/shell_integration.h"
#include "chrome/browser/signin/identity_manager_factory.h"
#include "chrome/browser/signin/signin_promo.h"
#include "chrome/browser/signin/signin_ui_util.h"
#include "chrome/browser/sync/sync_ui_util.h"
#include "chrome/browser/ui/bookmarks/bookmark_tab_helper.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_actions.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_finder.h"
#include "chrome/browser/ui/browser_navigator.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/bubble_anchor_util.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/browser/ui/customize_chrome/side_panel_controller.h"
#include "chrome/browser/ui/dialogs/browser_dialogs.h"
#include "chrome/browser/ui/lens/lens_overlay_controller.h"
#include "chrome/browser/ui/managed_ui.h"
#include "chrome/browser/ui/page_info/page_info_dialog.h"
#include "chrome/browser/ui/profiles/profile_picker.h"
#include "chrome/browser/ui/profiles/profile_view_utils.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_id.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/singleton_tabs.h"
#include "chrome/browser/ui/startup/default_browser_prompt/default_browser_prompt_manager.h"
#include "chrome/browser/ui/startup/default_browser_prompt/default_browser_prompt_prefs.h"
#include "chrome/browser/ui/tabs/features.h"
#include "chrome/browser/ui/tabs/public/tab_features.h"
#include "chrome/browser/ui/tabs/split_tab_metrics.h"
#include "chrome/browser/ui/tabs/tab_change_type.h"
#include "chrome/browser/ui/tabs/tab_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_user_gesture_details.h"
#include "chrome/browser/ui/toolbar/chrome_labs/chrome_labs_utils.h"
#include "chrome/browser/ui/ui_features.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/web_applications/app_browser_controller.h"
#include "chrome/browser/ui/web_applications/web_app_dialog_utils.h"
#include "chrome/browser/ui/web_applications/web_app_launch_utils.h"
#include "chrome/browser/ui/web_applications/web_app_tabbed_utils.h"
#include "chrome/browser/ui/webui/inspect/inspect_ui.h"
#include "chrome/browser/ui/webui/side_panel/customize_chrome/customize_chrome_section.h"
#include "chrome/browser/web_applications/web_app_install_params.h"
#include "chrome/browser/web_applications/web_app_utils.h"
#include "chrome/common/chrome_features.h"
#include "chrome/common/content_restriction.h"
#include "chrome/common/pref_names.h"
#include "chrome/common/url_constants.h"
#include "chrome/common/webui_url_constants.h"
#include "components/bookmarks/common/bookmark_pref_names.h"
#include "components/dom_distiller/core/dom_distiller_features.h"
#include "components/input/native_web_keyboard_event.h"
#include "components/lens/buildflags.h"
#include "components/policy/core/common/policy_pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sessions/core/tab_restore_service.h"
#include "components/signin/public/base/signin_buildflags.h"
#include "components/signin/public/base/signin_metrics.h"
#include "components/signin/public/base/signin_pref_names.h"
#include "components/signin/public/identity_manager/identity_manager.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/common/profiling.h"
#include "content/public/common/url_constants.h"
#include "extensions/browser/extension_registrar.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension_urls.h"
#include "printing/buildflags/buildflags.h"
#include "ui/accessibility/accessibility_features.h"
#include "ui/actions/actions.h"
#include "ui/base/ui_base_features.h"
#include "ui/base/window_open_disposition.h"
#include "ui/events/keycodes/keyboard_codes.h"

#include "chrome/browser/devtools/devtools_policy_dialog.h"

#if BUILDFLAG(IS_MAC)
#include "chrome/browser/ui/browser_commands_mac.h"
#endif



#if BUILDFLAG(IS_LINUX)
#include "ui/base/ime/text_edit_commands.h"
#include "ui/base/ime/text_input_flags.h"
#include "ui/linux/linux_ui.h"
#endif

#if BUILDFLAG(IS_OZONE)
#include "ui/ozone/public/ozone_platform.h"
#endif

#if BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_WIN)
#include "chrome/browser/ui/shortcuts/desktop_shortcuts_utils.h"
#endif  // BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX) || BUILDFLAG(IS_WIN)


static_assert(BUILDFLAG(ENABLE_EXTENSIONS));

using Extension = extensions::Extension;
using ExtensionRegistry = extensions::ExtensionRegistry;
using ExtensionRegistryObserver = extensions::ExtensionRegistryObserver;
using UnloadedExtensionReason = extensions::UnloadedExtensionReason;
using WebExposedIsolationLevel = content::WebExposedIsolationLevel;

namespace chrome {

// vimbrowser: gutted (anonymous-namespace helpers dropped).

///////////////////////////////////////////////////////////////////////////////
// BrowserCommandController::ExtensionStateObserver

// Observes for extension state changes and notifies the controller.
class BrowserCommandController::ExtensionStateObserver
    : public ExtensionRegistryObserver {
 public:
  ExtensionStateObserver(BrowserCommandController* controller, Profile* profile)
      : controller_(CHECK_DEREF(controller)) {
    registry_observation_.Observe(ExtensionRegistry::Get(profile));
  }
  ExtensionStateObserver(const ExtensionStateObserver&) = delete;
  ExtensionStateObserver& operator=(const ExtensionStateObserver&) = delete;
  ~ExtensionStateObserver() override = default;

  // ExtensionRegistryObserver:
  void OnExtensionLoaded(content::BrowserContext* browser_context,
                         const Extension* extension) override {
    controller_->ExtensionStateChanged();
  }
  void OnExtensionUnloaded(content::BrowserContext* browser_context,
                           const Extension* extension,
                           UnloadedExtensionReason reason) override {
    controller_->ExtensionStateChanged();
  }

 private:
  raw_ref<BrowserCommandController> controller_;
  base::ScopedObservation<ExtensionRegistry, ExtensionRegistryObserver>
      registry_observation_{this};
};

///////////////////////////////////////////////////////////////////////////////
// BrowserCommandController, public:

// TODO(crbug.com/434734349): Implement dependency injection for this class to
// allow removing the Browser dependency.
// vimbrowser: gutted (BrowserCommandController::BrowserCommandController is never constructed).

BrowserCommandController::~BrowserCommandController() {
  NOTREACHED();
}

bool BrowserCommandController::IsReservedCommandOrKey(
    int command_id,
    const input::NativeWebKeyboardEvent& event) {
  return {};
}

void BrowserCommandController::TabStateChanged() {}

void BrowserCommandController::ZoomStateChanged() {}

void BrowserCommandController::ContentRestrictionsChanged() {}

void BrowserCommandController::FullscreenStateChanged() {}


void BrowserCommandController::PrintingStateChanged() {}

void BrowserCommandController::LoadingStateChanged(bool is_loading,
                                                   bool force) {}

void BrowserCommandController::FindBarVisibilityChanged() {}

void BrowserCommandController::ExtensionStateChanged() {}

void BrowserCommandController::TabKeyboardFocusChangedTo(
    std::optional<int> index) {}

void BrowserCommandController::WebContentsFocusChanged() {}

void BrowserCommandController::ShowCustomizeChromeSidePanel(
    SidePanelOpenTrigger trigger,
    std::optional<CustomizeChromeSection> section) {}

////////////////////////////////////////////////////////////////////////////////
// BrowserCommandController, CommandUpdater implementation:

bool BrowserCommandController::SupportsCommand(int id) const {
  return {};
}

bool BrowserCommandController::IsCommandEnabled(int id) const {
  return {};
}

bool BrowserCommandController::ExecuteCommand(int id,
                                              base::TimeTicks time_stamp) {
  return {};
}

bool BrowserCommandController::ExecuteCommandWithDisposition(
    int id,
    WindowOpenDisposition disposition,
    base::TimeTicks time_stamp) {
  return {};
}

void BrowserCommandController::AddCommandObserver(int id,
                                                  CommandObserver* observer) {}

void BrowserCommandController::RemoveCommandObserver(
    int id,
    CommandObserver* observer) {}

void BrowserCommandController::RemoveCommandObserver(
    CommandObserver* observer) {}

bool BrowserCommandController::UpdateCommandEnabled(int id, bool state) {
  return {};
}

// BrowserCommandController, TabStripModelObserver implementation:

void BrowserCommandController::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {}

void BrowserCommandController::OnTabChangedAt(tabs::TabInterface* tab,
                                              int index,
                                              TabChangeType change_type) {}

////////////////////////////////////////////////////////////////////////////////
// BrowserCommandController, TabRestoreServiceObserver implementation:

void BrowserCommandController::TabRestoreServiceChanged(
    sessions::TabRestoreService* service) {}

void BrowserCommandController::TabRestoreServiceDestroyed(
    sessions::TabRestoreService* service) {}

void BrowserCommandController::TabRestoreServiceLoaded(
    sessions::TabRestoreService* service) {}

////////////////////////////////////////////////////////////////////////////////
// BrowserCommandController, private:

bool BrowserCommandController::IsShowingMainUI() {
  return {};
}

bool BrowserCommandController::IsShowingLocationBar() {
  return {};
}

void BrowserCommandController::InitCommandState() {}

// static
void BrowserCommandController::UpdateSharedCommandsForIncognitoAvailability(
    CommandUpdater* command_updater,
    Profile* profile) {}

void BrowserCommandController::UpdateCommandsForIncognitoAvailability() {}

void BrowserCommandController::UpdateCommandsForExtensionsMenu() {}

void BrowserCommandController::UpdateCommandsForTabState() {}

void BrowserCommandController::UpdateCommandsForZoomState() {}

void BrowserCommandController::UpdateCommandsForContentRestrictionState() {}

// TODO(crbug.com/442892562): Remove this function once the feature is launched.
void BrowserCommandController::UpdateCommandsForDevTools() {}

void BrowserCommandController::UpdateCommandsForBookmarkEditing() {}

void BrowserCommandController::UpdateCommandsForBookmarkBar() {}

void BrowserCommandController::UpdateCommandsForFileSelectionDialogs() {}

void BrowserCommandController::UpdateCommandsForFullscreenMode() {}

void BrowserCommandController::UpdateCommandsForHostedAppAvailability() {}


void BrowserCommandController::UpdatePrintingState() {}

void BrowserCommandController::UpdateSaveAsState() {}

void BrowserCommandController::UpdateReloadStopState(bool is_loading,
                                                     bool force) {}

void BrowserCommandController::UpdateTabRestoreCommandState() {}

void BrowserCommandController::UpdateCommandsForFind() {}

void BrowserCommandController::UpdateCloseFindOrStop() {}

void BrowserCommandController::UpdateCommandsForMediaRouter() {}

void BrowserCommandController::UpdateCommandsForTabKeyboardFocus(
    std::optional<int> target_index) {}

void BrowserCommandController::UpdateCommandsForWebContentsFocus() {}

void BrowserCommandController::UpdateCommandsForTabStripStateChanged() {}

actions::ActionItem* BrowserCommandController::FindAction(
    actions::ActionId action_id) {
  return {};
}

void BrowserCommandController::UpdateCommandAndActionEnabled(
    int command_id,
    actions::ActionId action_id,
    bool enabled) {}

BrowserWindow* BrowserCommandController::window() {
  return {};
}

Profile* BrowserCommandController::profile() {
  return {};
}

}  // namespace chrome

