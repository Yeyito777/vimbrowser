// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/profiles/avatar_toolbar_button.h"

#include <vector>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/notreached.h"
#include "base/observer_list.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/avatar_menu.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_avatar_icon_util.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/signin/identity_manager_factory.h"
#include "chrome/browser/sync/sync_ui_util.h"
#include "chrome/browser/themes/theme_properties.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_element_identifiers.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/profiles/profile_colors_util.h"
#include "chrome/browser/ui/signin/dice_migration_service.h"
#include "chrome/browser/ui/ui_features.h"
#include "chrome/browser/ui/view_ids.h"
#include "chrome/browser/ui/views/chrome_layout_provider.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/profiles/avatar_toolbar_button_state_manager.h"
#include "chrome/browser/ui/views/profiles/profile_menu_coordinator.h"
#include "chrome/browser/ui/views/toolbar/toolbar_button.h"
#include "chrome/browser/ui/views/toolbar/toolbar_ink_drop_util.h"
#include "chrome/browser/ui/web_applications/app_browser_controller.h"
#include "chrome/grit/branded_strings.h"
#include "chrome/grit/generated_resources.h"
#include "components/feature_engagement/public/feature_constants.h"
#include "components/feature_engagement/public/tracker.h"
#include "components/prefs/pref_service.h"
#include "components/signin/public/base/signin_pref_names.h"
#include "components/signin/public/base/signin_prefs.h"
#include "components/signin/public/base/signin_switches.h"
#include "components/signin/public/identity_manager/tribool.h"
#include "components/sync/base/features.h"
#include "components/user_education/common/user_education_class_properties.h"
#include "content/public/common/url_utils.h"
#include "google_apis/gaia/gaia_id.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model_utils.h"
#include "ui/base/models/menu_model.h"
#include "ui/base/theme_provider.h"
#include "ui/base/ui_base_features.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/color_palette.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_animation_duration_scale_mode.h"
#include "ui/gfx/text_constants.h"
#include "ui/native_theme/native_theme.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/animation/ink_drop_host.h"
#include "ui/views/controls/button/button_controller.h"
#include "ui/views/controls/button/label_button_border.h"
#include "ui/views/view_class_properties.h"

// vimbrowser: gutted (anonymous-namespace helpers dropped).

// static
base::TimeDelta AvatarToolbarButton::g_iph_min_delay_after_creation =
    base::Seconds(2);

// vimbrowser: gutted (AvatarToolbarButton::AvatarToolbarButton is never constructed).

AvatarToolbarButton::~AvatarToolbarButton() {
  NOTREACHED();
}

void AvatarToolbarButton::UpdateIcon() {}

void AvatarToolbarButton::AddedToWidget() {}

void AvatarToolbarButton::OnBoundsChanged(const gfx::Rect& previous_bounds) {}

void AvatarToolbarButton::Layout(PassKey) {}

void AvatarToolbarButton::AnimateTextChange(
    StateProvider* state_provider,
    const ui::ColorProvider* color_provider) {}

void AvatarToolbarButton::UpdateText() {}

void AvatarToolbarButton::UpdateAccessibilityLabel() {}

gfx::Size AvatarToolbarButton::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return {};
}

void AvatarToolbarButton::AnimationProgressed(const gfx::Animation* animation) {}

void AvatarToolbarButton::AnimationEnded(const gfx::Animation* animation) {}

std::optional<SkColor> AvatarToolbarButton::GetHighlightTextColor() const {
  return {};
}

std::optional<SkColor> AvatarToolbarButton::GetHighlightBorderColor() const {
  return {};
}

void AvatarToolbarButton::UpdateInkdrop() {}

bool AvatarToolbarButton::ShouldPaintBorder() const {
  return {};
}

bool AvatarToolbarButton::ShouldBlendHighlightColor() const {
  return {};
}

base::ScopedClosureRunner AvatarToolbarButton::SetExplicitButtonState(
    const std::u16string& text,
    std::optional<std::u16string> accessibility_label,
    std::optional<base::RepeatingCallback<void(bool)>> explicit_action) {
  NOTREACHED();
}

bool AvatarToolbarButton::HasExplicitButtonState() const {
  return {};
}

void AvatarToolbarButton::SetButtonActionDisabled(bool disabled) {}

bool AvatarToolbarButton::IsButtonActionDisabled() const {
  return {};
}

void AvatarToolbarButton::MaybeShowProfileSwitchIPH() {}

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
void AvatarToolbarButton::MaybeShowSupervisedUserSignInIPH() {}

void AvatarToolbarButton::MaybeShowSignInBenefitsIPH() {}
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)

void AvatarToolbarButton::MaybeShowExplicitBrowserSigninPreferenceRememberedIPH(
    const AccountInfo& account_info) {}

void AvatarToolbarButton::OnMouseExited(const ui::MouseEvent& event) {}

void AvatarToolbarButton::OnBlur() {}

void AvatarToolbarButton::OnThemeChanged() {}

// static
base::AutoReset<base::TimeDelta>
AvatarToolbarButton::SetScopedIPHMinDelayAfterCreationForTesting(
    base::TimeDelta delay) {
  NOTREACHED();
}

void AvatarToolbarButton::ButtonPressed(bool is_source_accelerator) {}

void AvatarToolbarButton::OnPrimaryAccountChanged(
    const signin::PrimaryAccountChangeEvent& event_details) {}

void AvatarToolbarButton::OnExtendedAccountInfoUpdated(
    const AccountInfo& info) {}

void AvatarToolbarButton::AfterPropertyChange(const void* key,
                                              int64_t old_value) {}

SkColor AvatarToolbarButton::GetForegroundColor(ButtonState state) const {
  return {};
}

bool AvatarToolbarButton::IsLabelPresentAndVisible() const {
  return {};
}

void AvatarToolbarButton::UpdateLayoutInsets() {}

void AvatarToolbarButton::OnInkDropHighlightedChanged() {}

void AvatarToolbarButton::AddObserver(Observer* observer) {}

void AvatarToolbarButton::RemoveObserver(Observer* observer) {}

// static
base::AutoReset<std::optional<base::TimeDelta>>
AvatarToolbarButton::CreateScopedInfiniteDelayOverrideForTesting(
    AvatarDelayType delay_type) {
  NOTREACHED();
}

void AvatarToolbarButton::ClearActiveStateForTesting() {}

#if BUILDFLAG(ENABLE_DICE_SUPPORT)
// static
base::AutoReset<std::optional<base::TimeDelta>> AvatarToolbarButton::
    CreateScopedZeroDelayOverrideSigninPendingTextForTesting() {
  NOTREACHED();
}

void AvatarToolbarButton::ForceShowingPromoForTesting() {}

bool AvatarToolbarButton::
    GetStateAndFireSignedOutTriggerDelayTimerForTesting() {
  return {};
}
#endif  // BUILDFLAG(ENABLE_DICE_SUPPORT)

BEGIN_METADATA(AvatarToolbarButton)
END_METADATA

