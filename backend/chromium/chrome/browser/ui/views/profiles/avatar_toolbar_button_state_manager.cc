// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/profiles/avatar_toolbar_button_state_manager.h"

#include <optional>


// vimbrowser: gutted (anonymous-namespace helpers dropped).

StateProvider::StateProvider(Profile* profile, StateObserver* state_observer)
    : profile_(*profile), state_observer_(*state_observer) {}

StateProvider::~StateProvider() {
  NOTREACHED();
}

void StateProvider::Init() {}

std::optional<SkColor> StateProvider::GetHighlightColor(
    const ui::ColorProvider& color_provider) const {
  return {};
}

std::optional<SkColor> StateProvider::GetHighlightTextColor(
    const ui::ColorProvider& color_provider) const {
  return {};
}

std::pair<ui::ImageModel, AvatarIconType> StateProvider::GetAvatarIcon(
    int icon_size,
    SkColor /*icon_color*/,
    const ui::ColorProvider& color_provider) const {
  return {};
}

std::u16string StateProvider::GetAvatarTooltipText() const {
  return {};
}

std::pair<ChromeColorIds, ChromeColorIds> StateProvider::GetInkdropColors()
    const {
  return {};
}

bool StateProvider::ShouldPaintBorder() const {
  return {};
}

std::optional<std::u16string> StateProvider::GetAccessibilityLabel() const {
  return {};
}

std::optional<base::RepeatingCallback<void(bool)>>
StateProvider::GetButtonActionOverride() {
  return {};
}

void StateProvider::ClearForTesting() {}

Profile& StateProvider::profile() const {
  NOTREACHED();
}

void StateProvider::RequestUpdate() {}

// vimbrowser: gutted (AvatarToolbarButtonStateManager::AvatarToolbarButtonStateManager is never constructed).

AvatarToolbarButtonStateManager::~AvatarToolbarButtonStateManager() {
  NOTREACHED();
}

void AvatarToolbarButtonStateManager::InitializeStates() {}

StateProvider* AvatarToolbarButtonStateManager::GetActiveStateProvider() const {
  return {};
}

base::ScopedClosureRunner AvatarToolbarButtonStateManager::SetExplicitState(
    const std::u16string& text,
    std::optional<std::u16string> accessibility_label,
    std::optional<base::RepeatingCallback<void(bool)>> action) {
  NOTREACHED();
}

bool AvatarToolbarButtonStateManager::HasExplicitButtonState() const {
  return {};
}

void AvatarToolbarButtonStateManager::CreateStatesAndListeners(
    Browser* browser) {}

void AvatarToolbarButtonStateManager::OnStateProviderUpdateRequest(
    StateProvider* requesting_state) {}

void AvatarToolbarButtonStateManager::ComputeButtonActiveState() {}

void AvatarToolbarButtonStateManager::UpdateButtonIcon() {}

void AvatarToolbarButtonStateManager::UpdateButtonText() {}

void AvatarToolbarButtonStateManager::UpdateAvatarButton() {}

void AvatarToolbarButtonStateManager::OnIdentityManagerShutdown(
    signin::IdentityManager*) {}

void AvatarToolbarButtonStateManager::OnRefreshTokensLoaded() {}

void AvatarToolbarButtonStateManager::OnAccountsInCookieUpdated(
    const signin::AccountsInCookieJarInfo&,
    const GoogleServiceAuthError&) {}

void AvatarToolbarButtonStateManager::OnExtendedAccountInfoUpdated(
    const AccountInfo&) {}

void AvatarToolbarButtonStateManager::OnExtendedAccountInfoRemoved(
    const AccountInfo&) {}

void AvatarToolbarButtonStateManager::OnProfileAvatarChanged(
    const base::FilePath&) {}

void AvatarToolbarButtonStateManager::OnProfileHighResAvatarLoaded(
    const base::FilePath&) {}

void AvatarToolbarButtonStateManager::OnProfileNameChanged(
    const base::FilePath&,
    const std::u16string&) {}

// static
base::AutoReset<std::optional<base::TimeDelta>>
AvatarToolbarButtonStateManager::CreateScopedInfiniteDelayOverrideForTesting(
    AvatarDelayType delay_type) {
  NOTREACHED();
}

#if BUILDFLAG(ENABLE_DICE_SUPPORT)
base::AutoReset<std::optional<base::TimeDelta>>
AvatarToolbarButtonStateManager::
    CreateScopedZeroDelayOverrideSigninPendingTextForTesting() {
  NOTREACHED();
}

void AvatarToolbarButtonStateManager::ForceShowingPromoForTesting() {}

bool AvatarToolbarButtonStateManager::
    GetStateAndFireSignedOutTriggerDelayTimerForTesting() {
  return {};
}
#endif  // BUILDFLAG(ENABLE_DICE_SUPPORT)

void SigninDetectionServiceFactoryEnsureFactoryBuilt() {}

