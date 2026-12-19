// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/location_bar/location_bar_view.h"

#include <algorithm>
#include <map>
#include <memory>
#include <string_view>
#include <utility>

#include "base/containers/adapters.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/i18n/rtl.h"
#include "base/metrics/field_trial_params.h"
#include "base/strings/utf_string_conversions.h"
#include "base/trace_event/trace_event.h"
#include "base/trace_event/typed_macros.h"
#include "build/build_config.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/autocomplete/aim_eligibility_service_factory.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/command_updater.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/extensions/api/omnibox/omnibox_api.h"
#include "chrome/browser/extensions/extension_ui_util.h"
#include "chrome/browser/extensions/tab_helper.h"
#include "chrome/browser/page_info/merchant_trust_service_factory.h"
#include "chrome/browser/page_info/page_info_features.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/themes/theme_properties.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_actions.h"
#include "chrome/browser/ui/browser_element_identifiers.h"
#include "chrome/browser/ui/browser_finder.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/content_settings/content_setting_bubble_model.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/lens/lens_overlay_entry_point_controller.h"
#include "chrome/browser/ui/omnibox/ai_mode_page_action_controller.h"
#include "chrome/browser/ui/omnibox/chrome_omnibox_client.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/omnibox/omnibox_next_features.h"
#include "chrome/browser/ui/omnibox/omnibox_popup_state_manager.h"
#include "chrome/browser/ui/omnibox/omnibox_popup_view.h"
#include "chrome/browser/ui/page_action/page_action_icon_type.h"
#include "chrome/browser/ui/tabs/public/tab_features.h"
#include "chrome/browser/ui/tabs/saved_tab_groups/saved_tab_group_utils.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/ui_features.h"
#include "chrome/browser/ui/views/bubble_anchor_util_views.h"
#include "chrome/browser/ui/views/chrome_layout_provider.h"
#include "chrome/browser/ui/views/chrome_typography.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/content_setting_image_view.h"
#include "chrome/browser/ui/views/location_bar/intent_chip_button.h"
#include "chrome/browser/ui/views/location_bar/location_bar_layout.h"
#include "chrome/browser/ui/views/location_bar/location_icon_view.h"
#include "chrome/browser/ui/views/location_bar/merchant_trust_chip_button_controller.h"
#include "chrome/browser/ui/views/location_bar/omnibox_chip_button.h"
#include "chrome/browser/ui/views/location_bar/omnibox_popup_file_selector.h"
#include "chrome/browser/ui/views/location_bar/selected_keyword_view.h"
#include "chrome/browser/ui/views/location_bar/star_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_context_menu.h"
#include "chrome/browser/ui/views/omnibox/omnibox_popup_aim_presenter.h"
#include "chrome/browser/ui/views/omnibox/omnibox_popup_closer.h"
#include "chrome/browser/ui/views/omnibox/omnibox_popup_presenter_base.h"
#include "chrome/browser/ui/views/omnibox/omnibox_popup_view_views.h"
#include "chrome/browser/ui/views/omnibox/omnibox_popup_view_webui.h"
#include "chrome/browser/ui/views/omnibox/omnibox_popup_webui_base_content.h"
#include "chrome/browser/ui/views/omnibox/omnibox_popup_webui_content.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/page_action/action_ids.h"
#include "chrome/browser/ui/views/page_action/page_action_container_view.h"
#include "chrome/browser/ui/views/page_action/page_action_controller.h"
#include "chrome/browser/ui/views/page_action/page_action_icon_container.h"
#include "chrome/browser/ui/views/page_action/page_action_icon_controller.h"
#include "chrome/browser/ui/views/page_action/page_action_icon_params.h"
#include "chrome/browser/ui/views/page_action/page_action_icon_view.h"
#include "chrome/browser/ui/views/page_action/page_action_properties_provider.h"
#include "chrome/browser/ui/views/page_action/page_action_view_params.h"
#include "chrome/browser/ui/views/page_info/page_info_bubble_specification.h"
#include "chrome/browser/ui/views/page_info/page_info_bubble_view.h"
#include "chrome/browser/ui/views/permissions/chip/permission_chip_view.h"
#include "chrome/browser/ui/views/permissions/chip/permission_dashboard_view.h"
#include "chrome/browser/ui/views/toolbar/pinned_toolbar_actions_container.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/browser/ui/views/user_education/browser_help_bubble.h"
#include "chrome/browser/ui/web_applications/app_browser_controller.h"
#include "chrome/browser/ui/webui/cr_components/composebox/composebox_handler.h"
#include "chrome/browser/ui/webui/omnibox_popup/omnibox_popup_ui.h"
#include "chrome/browser/web_applications/link_capturing_features.h"
#include "chrome/common/chrome_features.h"
#include "chrome/grit/branded_strings.h"
#include "chrome/grit/generated_resources.h"
#include "components/commerce/core/commerce_feature_list.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/content_settings/core/common/features.h"
#include "components/contextual_search/input_state_model.h"
#include "components/dom_distiller/core/dom_distiller_features.h"
#include "components/favicon/content/content_favicon_driver.h"
#include "components/lens/lens_features.h"
#include "components/omnibox/browser/location_bar_model.h"
#include "components/omnibox/browser/omnibox_client.h"
#include "components/omnibox/browser/omnibox_field_trial.h"
#include "components/omnibox/browser/omnibox_prefs.h"
#include "components/omnibox/browser/omnibox_text_util.h"
#include "components/omnibox/browser/page_classification_functions.h"
#include "components/omnibox/browser/vector_icons.h"
#include "components/omnibox/common/input_state.h"
#include "components/omnibox/common/omnibox_feature_configs.h"
#include "components/omnibox/common/omnibox_features.h"
#include "components/optimization_guide/core/optimization_guide_features.h"
#include "components/page_info/core/features.h"
#include "components/performance_manager/public/features.h"
#include "components/permissions/features.h"
#include "components/permissions/permission_request_manager.h"
#include "components/prefs/pref_service.h"
#include "components/safe_browsing/core/common/features.h"
#include "components/search/search.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "components/security_state/content/security_state_tab_helper.h"
#include "components/security_state/core/security_state.h"
#include "components/strings/grit/components_strings.h"
#include "components/variations/variations_associated_data.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/common/content_features.h"
#include "content/public/common/url_constants.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/feature_switch.h"
#include "services/device/public/cpp/device_features.h"
#include "third_party/blink/public/common/features.h"
#include "third_party/metrics_proto/omnibox_event.pb.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/accessibility/accessibility_features.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/accessibility/ax_node_data.h"
#include "ui/actions/actions.h"
#include "ui/base/clipboard/clipboard.h"
#include "ui/base/dragdrop/drag_drop_types.h"
#include "ui/base/ime/input_method.h"
#include "ui/base/ime/virtual_keyboard_controller.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/menu_source_type.mojom-forward.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/base/ui_base_features.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/paint_recorder.h"
#include "ui/events/event.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/text_utils.h"
#include "ui/gfx/vector_icon_types.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/button_drag_utils.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/label.h"
#include "ui/views/interaction/element_tracker_views.h"
#include "ui/views/property_effects.h"
#include "ui/views/style/typography.h"
#include "ui/views/style/typography_provider.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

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

