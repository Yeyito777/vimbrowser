// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/extensions/chrome_extension_registrar_delegate.h"

#include <utility>

#include "base/check.h"
#include "base/logging.h"
#include "chrome/browser/extensions/component_loader.h"
#include "chrome/browser/extensions/extension_special_storage_policy.h"
#include "chrome/browser/profiles/profile.h"
#include "extensions/browser/permissions/permissions_updater.h"
#include "extensions/common/extension.h"
#include "extensions/common/manifest.h"

namespace extensions {

ChromeExtensionRegistrarDelegate::ChromeExtensionRegistrarDelegate(
    Profile* profile)
    : profile_(profile), component_loader_(ComponentLoader::Get(profile_)) {}

ChromeExtensionRegistrarDelegate::~ChromeExtensionRegistrarDelegate() = default;

void ChromeExtensionRegistrarDelegate::Init(ExtensionRegistrar* registrar) {
  extension_registrar_ = registrar;
}

void ChromeExtensionRegistrarDelegate::Shutdown() {
  // Avoid dangling pointers.
  profile_ = nullptr;
  extension_registrar_ = nullptr;
  component_loader_ = nullptr;
}

void ChromeExtensionRegistrarDelegate::PreAddExtension(
    const Extension* extension,
    const Extension* old_extension) {
  // Component extensions come from a trusted location: their permissions are
  // never treated as an increase.
  PermissionsUpdater(profile_).InitializePermissions(extension);
}

void ChromeExtensionRegistrarDelegate::OnAddNewOrUpdatedExtension(
    const Extension* extension) {}

void ChromeExtensionRegistrarDelegate::PostActivateExtension(
    scoped_refptr<const Extension> extension) {
  auto* special_storage_policy = profile_->GetExtensionSpecialStoragePolicy();
  CHECK(special_storage_policy);
  special_storage_policy->GrantRightsForExtension(extension.get(), profile_);
}

void ChromeExtensionRegistrarDelegate::PostDeactivateExtension(
    scoped_refptr<const Extension> extension) {
  auto* special_storage_policy = profile_->GetExtensionSpecialStoragePolicy();
  CHECK(special_storage_policy);
  special_storage_policy->RevokeRightsForExtension(extension.get(), profile_);
}

void ChromeExtensionRegistrarDelegate::PreUninstallExtension(
    scoped_refptr<const Extension> extension) {}

void ChromeExtensionRegistrarDelegate::PostUninstallExtension(
    scoped_refptr<const Extension> extension,
    base::OnceClosure done_callback) {
  // Component extensions have no install directory or data to delete.
  if (done_callback) {
    std::move(done_callback).Run();
  }
}

void ChromeExtensionRegistrarDelegate::LoadExtensionForReload(
    const ExtensionId& extension_id,
    const base::FilePath& path) {
  if (component_loader_->Exists(extension_id)) {
    component_loader_->Reload(extension_id);
  }
}

void ChromeExtensionRegistrarDelegate::LoadExtensionForReloadWithQuietFailure(
    const ExtensionId& extension_id,
    const base::FilePath& path) {
  LoadExtensionForReload(extension_id, path);
}

void ChromeExtensionRegistrarDelegate::ShowExtensionDisabledError(
    const Extension* extension,
    bool is_remote_install) {}

bool ChromeExtensionRegistrarDelegate::CanEnableExtension(
    const Extension* extension) {
  return true;
}

bool ChromeExtensionRegistrarDelegate::CanDisableExtension(
    const Extension* extension) {
  // Component extensions are not user-controlled.
  return !extension || !Manifest::IsComponentLocation(extension->location());
}

void ChromeExtensionRegistrarDelegate::GrantActivePermissions(
    const Extension* extension) {
  PermissionsUpdater(profile_).GrantActivePermissions(extension);
}

void ChromeExtensionRegistrarDelegate::UpdateExternalExtensionAlert() {}

base::flat_set<int>
ChromeExtensionRegistrarDelegate::GetDisableReasonsOnInstalled(
    const Extension* extension,
    int install_flags) {
  return extension_registrar_->GetDisableReasonsOnInstalled(extension);
}

void ChromeExtensionRegistrarDelegate::OnExtensionInstalled(
    const Extension* extension,
    const syncer::StringOrdinal& page_ordinal,
    int install_flags,
    base::DictValue ruleset_install_prefs) {
  extension_registrar_->AddNewOrUpdatedExtension(
      extension, install_flags, page_ordinal, /*install_parameter=*/"",
      std::move(ruleset_install_prefs));
}

}  // namespace extensions
