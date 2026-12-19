// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/location_bar/location_bar_view.h"

#include <algorithm>
#include <map>
#include <memory>
#include <string_view>
#include <utility>

#include "chrome/browser/ui/views/bubble_anchor_util_views.h"
#include "chrome/browser/ui/views/location_bar/omnibox_popup_file_selector.h"
#include "chrome/browser/ui/views/omnibox/omnibox_context_menu.h"
#include "chrome/browser/ui/views/omnibox/omnibox_popup_aim_presenter.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "ui/base/metadata/metadata_impl_macros.h"

#if BUILDFLAG(IS_MAC)
#include "chrome/browser/web_applications/os_integration/mac/app_shim_registry.h"
#include "chrome/browser/web_applications/web_app_tab_helper.h"
#endif

// vimbrowser: gutted (anonymous-namespace helpers dropped).

using content::WebContents;
using metrics::OmniboxEventProto;
using views::View;

// LocationBarView -----------------------------------------------------------

// vimbrowser: gutted (LocationBarView::LocationBarView is never constructed).

LocationBarView::~LocationBarView() {
  NOTREACHED();
}

void LocationBarView::Init() {}

bool LocationBarView::IsInitialized() const {
  return {};
}

int LocationBarView::GetBorderRadius() const {
  return {};
}

std::unique_ptr<views::Background> LocationBarView::CreateRoundRectBackground(
    SkColor background_color,
    SkColor stroke_color,
    SkBlendMode blend_mode,
    bool antialias,
    bool should_border_scale) const {
  return {};
}

gfx::Point LocationBarView::GetOmniboxViewOrigin() const {
  return {};
}

void LocationBarView::SetImeInlineAutocompletion(std::u16string_view text) {}

std::u16string_view LocationBarView::GetImeInlineAutocompletion() const {
  return {};
}

void LocationBarView::SetOmniboxAdditionalText(std::u16string_view text) {}

std::u16string_view LocationBarView::GetOmniboxAdditionalText() const {
  return {};
}

void LocationBarView::SetOmniboxAdjacentText(views::Label* label,
                                             std::u16string_view text) {}

void LocationBarView::SelectAll() {}

void LocationBarView::FocusLocation(bool is_user_initiated,
                                    bool clear_focus_if_failed) {}

void LocationBarView::Revert() {}

OmniboxView* LocationBarView::GetOmniboxView() {
  return {};
}

OmniboxController* LocationBarView::GetOmniboxController() {
  return {};
}

const OmniboxController* LocationBarView::GetOmniboxController() const {
  return {};
}

void LocationBarView::AddedToWidget() {}

void LocationBarView::RemovedFromWidget() {}

void LocationBarView::OnDidChangeFocus(views::View* before, views::View* now) {}

bool LocationBarView::HasFocus() const {
  return {};
}

gfx::Size LocationBarView::GetMinimumSize() const {
  return {};
}

gfx::Size LocationBarView::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return {};
}

void LocationBarView::Layout(PassKey) {}

void LocationBarView::OnThemeChanged() {}

void LocationBarView::ChildPreferredSizeChanged(views::View* child) {}

bool LocationBarView::HasSecurityStateChanged() {
  return {};
}

void LocationBarView::Update(WebContents* contents) {}

void LocationBarView::ResetTabState(WebContents* contents) {}

bool LocationBarView::ShouldCloseOmniboxPopup(ui::MouseEvent* event) {
  return {};
}

ChipController* LocationBarView::GetChipController() {
  return {};
}

void LocationBarView::UpdateWithoutTabRestore() {}

LocationBarModel* LocationBarView::GetLocationBarModel() {
  return {};
}

WebContents* LocationBarView::GetWebContents() {
  return {};
}

std::optional<bubble_anchor_util::AnchorConfiguration>
LocationBarView::GetChipAnchor() {
  return {};
}

ui::TrackedElement* LocationBarView::GetAnchorOrNull() {
  return {};
}

Browser* LocationBarView::GetBrowser() {
  return {};
}

bool LocationBarView::IsVisible() const {
  return {};
}

bool LocationBarView::IsDrawn() const {
  return {};
}

bool LocationBarView::IsFullscreen() const {
  return {};
}

void LocationBarView::InvalidateLayout() {}

gfx::Rect LocationBarView::Bounds() const {
  return {};
}

gfx::Size LocationBarView::MinimumSize() const {
  return {};
}

gfx::Size LocationBarView::PreferredSize() const {
  return {};
}

SkColor LocationBarView::GetIconLabelBubbleSurroundingForegroundColor() const {
  return {};
}

SkAlpha LocationBarView::GetIconLabelBubbleSeparatorAlpha() const {
  return {};
}

SkColor LocationBarView::GetIconLabelBubbleBackgroundColor() const {
  return {};
}

bool LocationBarView::ShouldHideContentSettingImage() {
  return {};
}

content::WebContents* LocationBarView::GetContentSettingWebContents() {
  return {};
}

ContentSettingBubbleModelDelegate*
LocationBarView::GetContentSettingBubbleModelDelegate() {
  return {};
}

#if BUILDFLAG(OS_LEVEL_GEOLOCATION_PERMISSION_SUPPORTED)
void LocationBarView::OnSystemPermissionUpdated(
    device::LocationSystemPermissionStatus new_status) {}

void LocationBarView::OnPermissionManagerShuttingDown() {}
#endif  // BUILDFLAG(OS_LEVEL_GEOLOCATION_PERMISSION_SUPPORTED)

WebContents* LocationBarView::GetWebContentsForPageActionIconView() {
  return {};
}

bool LocationBarView::ShouldHidePageActionIcons() const {
  return {};
}

bool LocationBarView::ShouldHidePageActionIcon(
    const PageActionIconView* icon_view) const {
  return {};
}

bool LocationBarView::ShouldHidePageActionIconForContext(
    const PageActionIconView* icon_view,
    metrics::OmniboxEventProto::PageClassification page_context) const {
  return {};
}

/*
 * The logic in this function is intended to inform callers about whether or not
 * the AIM page action is being shown as the right-most page action in the
 * location bar, how many migrated page actions are shown, and how many legacy
 * (non-migrated) page actions are shown.
 *
 * For context, given that there's ongoing page actions migrations work at the
 * moment, the location bar currently uses two page action containers in order
 * to render page actions as follows:
 *
 * | <migrated page actions> || <legacy page actions> |
 *
 * In particular, the migrated page actions are placed in a container that's
 * positioned to the LEFT of the container that holds legacy page actions.
 *
 * If the AIM page action has been migrated, then it will be shown as follows:
 *
 * | (AIM) (A) (B) (C) || (D) (E) (F) |
 *
 * In this case, AIM, A, B, and C are migrated page actions, while D, E, and F
 * are legacy page actions.
 *
 * On the other hand, if the AIM page action has NOT been migrated (i.e. legacy
 * state), it will shown as follows:
 *
 * | (A) (B) (C) || (AIM) (D) (E) (F) |
 *
 * Note that, in both cases, the AIM page action will, by definition, be shown
 * as the left-most page action in whichever container it's placed in.
 *
 * With all this in mind, the AIM page action will be considered as the last
 * (right-most) page action in the following scenarios:
 *
 * AIM page action is migrated: | (AIM) || |
 *
 * In other words, if the AIM page action is migrated, then it's the last page
 * action IFF it's visible in the migrated container AND the total number of
 * visible page actions (migrated + legacy) is exactly one.
 *
 * AIM page action is NOT migrated: | (A) (B) (C) || (AIM) |
 *
 * In other words, if the AIM page action is NOT migrated, then it's
 * considered the last page action IFF it's visible in the legacy container
 * AND the number of visible legacy page actions is exactly one (irrespective
 * of how many migrated page actions are visible).
 */
LocationBarView::PageActionInfo LocationBarView::GetPageActionInfo() const {
  return {};
}

// static
bool LocationBarView::IsVirtualKeyboardVisible(views::Widget* widget) {
  return {};
}

// static
int LocationBarView::GetAvailableTextHeight() {
  return {};
}

// static
int LocationBarView::GetAvailableDecorationTextHeight() {
  return {};
}

int LocationBarView::GetMinimumLeadingWidth() const {
  return {};
}

int LocationBarView::GetMinimumTrailingWidth() const {
  return {};
}

gfx::Rect LocationBarView::GetLocalBoundsWithoutEndcaps() const {
  return {};
}

void LocationBarView::RefreshBackground() {}

bool LocationBarView::RefreshContentSettingViews() {
  return {};
}

void LocationBarView::RefreshPageActionIconViews() {}

void LocationBarView::RefreshAiModePageActionIconView() {}

void LocationBarView::RefreshPageActionContainerViewAndIconsVisibility(
    bool should_hide_page_actions) {}

void LocationBarView::RefreshClearAllButtonIcon() {}

bool LocationBarView::ShouldShowKeywordBubble() const {
  return {};
}

void LocationBarView::OnPageInfoBubbleClosed(
    views::Widget::ClosedReason closed_reason,
    bool reload_prompt) {}

void LocationBarView::FocusSearch() {}

void LocationBarView::UpdateFocusBehavior(bool toolbar_visible) {}

void LocationBarView::UpdateContentSettingsIcons() {}

void LocationBarView::SaveStateToContents(WebContents* contents) {}

LocationBarTesting* LocationBarView::GetLocationBarForTesting() {
  return {};
}

bool LocationBarView::TestContentSettingImagePressed(size_t index) {
  return {};
}

bool LocationBarView::IsContentSettingBubbleShowing(size_t index) {
  return {};
}

void LocationBarView::OnBoundsChanged(const gfx::Rect& previous_bounds) {}

bool LocationBarView::GetNeedsNotificationWhenVisibleBoundsChange() const {
  return {};
}

void LocationBarView::OnVisibleBoundsChanged() {}

void LocationBarView::OnFocus() {}

void LocationBarView::OnPaintBorder(gfx::Canvas* canvas) {}

bool LocationBarView::OnMousePressed(const ui::MouseEvent& event) {
  return {};
}

bool LocationBarView::OnMouseDragged(const ui::MouseEvent& event) {
  return {};
}

void LocationBarView::OnMouseReleased(const ui::MouseEvent& event) {}

void LocationBarView::OnMouseMoved(const ui::MouseEvent& event) {}

void LocationBarView::OnMouseExited(const ui::MouseEvent& event) {}

void LocationBarView::ShowContextMenu(const gfx::Point& p,
                                      ui::mojom::MenuSourceType source_type) {}

void LocationBarView::WriteDragDataForView(views::View* sender,
                                           const gfx::Point& press_pt,
                                           OSExchangeData* data) {}

int LocationBarView::GetDragOperationsForView(views::View* sender,
                                              const gfx::Point& p) {
  return {};
}

bool LocationBarView::CanStartDragForView(View* sender,
                                          const gfx::Point& press_pt,
                                          const gfx::Point& p) {
  return {};
}

void LocationBarView::OnPopupStateChanged(OmniboxPopupState old_state,
                                          OmniboxPopupState new_state) {}

void LocationBarView::ValidatePopupState(OmniboxPopupState state) {}

void LocationBarView::ClearInPopupStateTransition() {}

void LocationBarView::AnimationProgressed(const gfx::Animation* animation) {}

void LocationBarView::AnimationEnded(const gfx::Animation* animation) {}

void LocationBarView::AnimationCanceled(const gfx::Animation* animation) {}

void LocationBarView::OnChildViewRemoved(View* observed_view, View* child) {}

void LocationBarView::OnChanged() {}

const LocationBarModel* LocationBarView::GetLocationBarModel() const {
  return {};
}

void LocationBarView::OnOmniboxFocused() {}

void LocationBarView::OnOmniboxBlurred() {}

void LocationBarView::OnOmniboxHovered(bool is_hovering) {}

void LocationBarView::OnTouchUiChanged() {}

bool LocationBarView::ShouldChipOverrideLocationIcon() {
  return {};
}

bool LocationBarView::IsEditingOrEmpty() const {
  return {};
}

bool LocationBarView::OpenContextMenu() {
  return {};
}

bool LocationBarView::ShouldShowAddContextButton() {
  return {};
}

bool LocationBarView::HasAllowedInputs() {
  return {};
}

OmniboxPopupUI* LocationBarView::GetOmniboxPopupUI() {
  return {};
}

content::WebContents* LocationBarView::GetWrappedWebContents() {
  return {};
}

void LocationBarView::OnLocationIconGestureEvent(ui::GestureEvent* event) {}

void LocationBarView::OnLocationIconPressed(const ui::MouseEvent& event) {}

void LocationBarView::OnMiddleClickPaste(base::TimeTicks event_timestamp,
                                         std::u16string text) {}

void LocationBarView::OnLocationIconDragged(const ui::MouseEvent& event) {}

SkColor LocationBarView::GetSecurityChipColor(
    security_state::SecurityLevel security_level) const {
  return {};
}

bool LocationBarView::ShowPageInfoDialog() {
  return {};
}

ui::ImageModel LocationBarView::GetLocationIcon(
    LocationIconView::Delegate::IconFetchedCallback on_icon_fetched) {
  return {};
}

void LocationBarView::UpdateChipVisibility() {}

ui::MouseEvent LocationBarView::AdjustMouseEventLocationForOmniboxView(
    const ui::MouseEvent& event) const {
  NOTREACHED();
}

bool LocationBarView::GetPopupMode() const {
  return {};
}

page_actions::PageActionController* LocationBarView::GetPageActionController() {
  return {};
}

#if BUILDFLAG(IS_MAC)
void LocationBarView::OnAppShimChanged(const webapps::AppId& app_id) {}
#endif

BEGIN_METADATA(LocationBarView)
ADD_READONLY_PROPERTY_METADATA(int, BorderRadius)
ADD_READONLY_PROPERTY_METADATA(gfx::Point, OmniboxViewOrigin)
ADD_PROPERTY_METADATA(std::u16string_view, ImeInlineAutocompletion)
ADD_PROPERTY_METADATA(std::u16string_view, OmniboxAdditionalText)
ADD_READONLY_PROPERTY_METADATA(int, MinimumLeadingWidth)
ADD_READONLY_PROPERTY_METADATA(int, MinimumTrailingWidth)
ADD_READONLY_PROPERTY_METADATA(gfx::Rect, LocalBoundsWithoutEndcaps)
ADD_READONLY_PROPERTY_METADATA(bool, PopupMode)
END_METADATA

