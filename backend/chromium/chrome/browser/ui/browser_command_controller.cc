// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/browser_command_controller.h"

#include <stddef.h>

#include <algorithm>
#include <string>

#include "base/check_deref.h"
#include "chrome/browser/ui/lens/lens_overlay_controller.h"
#include "extensions/browser/extension_registrar.h"
#include "extensions/browser/extension_registry.h"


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

