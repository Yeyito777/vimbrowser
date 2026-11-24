// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: the extension toolbar, extensions menu, extension popups, the
// install dialog and the MV2 deprecation dialogs are not built. Nothing
// constructs the toolbar/menu classes any more; these out-of-line members
// are still named by code that holds (always null) pointers to them. The
// dialog entry points decline.

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "chrome/browser/extensions/extension_install_prompt.h"
#include "chrome/browser/extensions/extension_install_prompt_show_params.h"
#include "chrome/browser/ui/extensions/extensions_dialogs.h"
#include "chrome/browser/ui/views/extensions/extension_context_menu_controller.h"
#include "chrome/browser/ui/views/extensions/extension_keybinding_registry_views.h"
#include "chrome/browser/ui/views/extensions/extension_view_utils.h"
#include "chrome/browser/ui/views/extensions/extensions_menu_coordinator.h"
#include "chrome/browser/ui/views/extensions/extensions_toolbar_coordinator.h"
#include "chrome/browser/ui/views/extensions/extensions_toolbar_desktop.h"
#include "chrome/browser/ui/views/extensions/extensions_toolbar_desktop_view_controller.h"
#include "extensions/browser/extension_install_prompt_client.h"
#include "ui/views/widget/widget.h"

ExtensionsToolbarDesktop* GetExtensionsToolbarDesktop(gfx::NativeWindow parent) {
  return nullptr;
}

ToolbarActionView* ExtensionsToolbarDesktop::GetViewForId(
    const std::string& id) {
  return nullptr;
}

void ExtensionsToolbarDesktop::UpdateSidePanelState(bool is_active) {}

void ExtensionsToolbarDesktop::ShowWidgetForExtension(
    views::Widget* widget,
    const std::string& extension_id) {
  widget->Show();
}

ExtensionsToolbarCoordinator::~ExtensionsToolbarCoordinator() = default;

ExtensionsToolbarDesktopViewController::
    ~ExtensionsToolbarDesktopViewController() = default;

void ExtensionsToolbarDesktopViewController::
    WindowControlsOverlayEnabledChanged(bool enabled) {}

bool ExtensionsMenuCoordinator::IsShowing() const {
  return false;
}

void ExtensionsMenuCoordinator::Show(views::BubbleAnchor anchor,
                                     ExtensionsContainerViews* container) {}

void ExtensionsMenuCoordinator::Hide() {}

bool ExtensionContextMenuController::IsMenuRunning() const {
  return false;
}

void ExtensionKeybindingRegistryViews::OnHostActivationChanged(bool active) {}

namespace {

void DeclineInstallPrompt(
    std::unique_ptr<ExtensionInstallPromptShowParams> show_params,
    ExtensionInstallPrompt::DoneCallback done_callback,
    std::unique_ptr<ExtensionInstallPrompt::Prompt> prompt) {
  std::move(done_callback)
      .Run(ExtensionInstallPrompt::DoneCallbackPayload(
          extensions::ExtensionInstallPromptClient::Result::ABORTED));
}

}  // namespace

// static
ExtensionInstallPrompt::ShowDialogCallback
ExtensionInstallPrompt::GetDefaultShowDialogCallback() {
  return base::BindRepeating(&DeclineInstallPrompt);
}

namespace extensions {

void ShowMv2DeprecationDisabledDialog(
    Browser* browser,
    std::vector<Mv2DisabledDialogController::ExtensionInfo>& extensions_info,
    base::OnceClosure remove_callback,
    base::OnceClosure manage_callback,
    base::OnceClosure close_callback) {
  std::move(close_callback).Run();
}

void ShowMv2DeprecationKeepDialog(Browser* browser,
                                  const Extension& extension,
                                  base::OnceClosure accept_callback,
                                  base::OnceClosure cancel_callback) {
  std::move(cancel_callback).Run();
}

void ShowMv2DeprecationReEnableDialog(
    gfx::NativeWindow parent,
    const ExtensionId& extension_id,
    const std::string& extension_name,
    base::OnceCallback<void(bool)> done_callback) {
  std::move(done_callback).Run(false);
}

}  // namespace extensions
