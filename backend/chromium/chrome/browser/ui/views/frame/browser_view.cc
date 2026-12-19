// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/frame/browser_view.h"

#include <stdint.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <utility>

#include "base/auto_reset.h"
#include "base/byte_size.h"
#include "base/check.h"
#include "base/check_deref.h"
#include "base/check_op.h"
#include "base/command_line.h"
#include "base/containers/flat_set.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/i18n/rtl.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/metrics/histogram_functions.h"
#include "base/metrics/histogram_macros.h"
#include "base/metrics/user_metrics.h"
#include "base/notreached.h"
#include "base/scoped_observation.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/stringprintf.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/single_thread_task_runner.h"
#include "base/trace_event/trace_event.h"
#include "build/build_config.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/app_mode/app_mode_utils.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/devtools/devtools_ui_controller.h"
#include "chrome/browser/devtools/devtools_window.h"
#include "chrome/browser/enterprise/data_protection/data_protection_navigation_observer.h"
#include "chrome/browser/enterprise/watermark/settings.h"
#include "chrome/browser/enterprise/watermark/watermark_view.h"
#include "chrome/browser/extensions/browser_extension_window_controller.h"
#include "chrome/browser/extensions/extension_util.h"
#include "chrome/browser/feature_engagement/tracker_factory.h"
#include "chrome/browser/headless/headless_mode_util.h"
#include "chrome/browser/optimization_guide/optimization_guide_keyed_service.h"
#include "chrome/browser/optimization_guide/optimization_guide_keyed_service_factory.h"
#include "chrome/browser/platform_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_entry.h"
#include "chrome/browser/profiles/profile_avatar_icon_util.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/profiles/profile_window.h"
#include "chrome/browser/profiles/profiles_state.h"
#include "chrome/browser/sessions/tab_restore_service_factory.h"
#include "chrome/browser/signin/chrome_signin_helper.h"
#include "chrome/browser/sync/sync_service_factory.h"
#include "chrome/browser/themes/theme_properties.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/accelerator_table.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/bookmarks/bookmark_bar_controller.h"
#include "chrome/browser/ui/bookmarks/bookmark_stats.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_actions.h"
#include "chrome/browser/ui/browser_command_controller.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_element_identifiers.h"
#include "chrome/browser/ui/browser_finder.h"
#include "chrome/browser/ui/browser_list.h"
#include "chrome/browser/ui/browser_navigator.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/browser_window_state.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/context_highlight/context_highlight_window_feature.h"
#include "chrome/browser/ui/dialogs/browser_dialogs.h"
#include "chrome/browser/ui/exclusive_access/exclusive_access_context.h"
#include "chrome/browser/ui/exclusive_access/exclusive_access_manager.h"
#include "chrome/browser/ui/find_bar/find_bar.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/omnibox/omnibox_popup_view.h"
#include "chrome/browser/ui/omnibox/omnibox_view.h"
#include "chrome/browser/ui/page_action/page_action_icon_type.h"
#include "chrome/browser/ui/recently_audible_helper.h"
#include "chrome/browser/ui/sad_tab_helper.h"
#include "chrome/browser/ui/side_panel/side_panel_registry.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/tabs/alert/tab_alert.h"
#include "chrome/browser/ui/tabs/alert/tab_alert_controller.h"
#include "chrome/browser/ui/tabs/features.h"
#include "chrome/browser/ui/tabs/projects/projects_panel_state_controller.h"
#include "chrome/browser/ui/tabs/public/tab_dialog_manager.h"
#include "chrome/browser/ui/tabs/saved_tab_groups/collaboration_messaging_tab_data.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_network_state.h"
#include "chrome/browser/ui/tabs/tab_strip_api/tab_strip_service_feature.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_prefs.h"
#include "chrome/browser/ui/tabs/tab_utils.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/toolbar/app_menu_model.h"
#include "chrome/browser/ui/toolbar/chrome_labs/chrome_labs_utils.h"
#include "chrome/browser/ui/toolbar/pinned_toolbar/tab_search_toolbar_button_controller.h"
#include "chrome/browser/ui/toolbar/toolbar_pref_names.h"
#include "chrome/browser/ui/ui_features.h"
#include "chrome/browser/ui/user_education/browser_user_education_interface.h"
#include "chrome/browser/ui/view_ids.h"
#include "chrome/browser/ui/views/accessibility/accessibility_focus_highlight.h"
#include "chrome/browser/ui/views/accessibility/caret_browsing_dialog_delegate.h"
#include "chrome/browser/ui/views/bookmarks/bookmark_bar_view.h"
#include "chrome/browser/ui/views/bookmarks/bookmark_bubble_view.h"
#include "chrome/browser/ui/views/bookmarks/bookmark_page_action_controller.h"
#include "chrome/browser/ui/views/bubble_anchor_util_views.h"
#include "chrome/browser/ui/views/color_provider_browser_helper.h"
#include "chrome/browser/ui/views/download/download_in_progress_dialog_view.h"
#include "chrome/browser/ui/views/exclusive_access_bubble_views.h"
#include "chrome/browser/ui/views/exclusive_access_bubble_views_context.h"
#include "chrome/browser/ui/views/extensions/extension_keybinding_registry_views.h"
#include "chrome/browser/ui/views/extensions/extensions_toolbar_desktop.h"
#include "chrome/browser/ui/views/eye_dropper/eye_dropper.h"
#include "chrome/browser/ui/views/find_bar_host.h"
#include "chrome/browser/ui/views/frame/app_menu_button.h"
#include "chrome/browser/ui/views/frame/browser_frame_view.h"
#include "chrome/browser/ui/views/frame/browser_native_widget.h"
#include "chrome/browser/ui/views/frame/browser_widget.h"
#include "chrome/browser/ui/views/frame/contents_container_view.h"
#include "chrome/browser/ui/views/frame/contents_layout_manager.h"
#include "chrome/browser/ui/views/frame/contents_separator.h"
#include "chrome/browser/ui/views/frame/custom_floating_corner.h"
#include "chrome/browser/ui/views/frame/horizontal_tab_strip_region_view.h"
#include "chrome/browser/ui/views/frame/layout/browser_view_layout.h"
#include "chrome/browser/ui/views/frame/layout/browser_view_layout_delegate_impl.h"
#include "chrome/browser/ui/views/frame/main_background_region_view.h"
#include "chrome/browser/ui/views/frame/multi_contents_view.h"
#include "chrome/browser/ui/views/frame/multi_contents_view_delegate.h"
#include "chrome/browser/ui/views/frame/multi_contents_view_drop_target_controller.h"
#include "chrome/browser/ui/views/frame/multi_contents_view_mini_toolbar.h"
#include "chrome/browser/ui/views/frame/scrim_view.h"
#include "chrome/browser/ui/views/frame/shadow_overlay_view.h"
#include "chrome/browser/ui/views/frame/tab_modal_dialog_host.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/frame/top_container_loading_bar.h"
#include "chrome/browser/ui/views/frame/top_container_view.h"
#include "chrome/browser/ui/views/frame/top_controls_slide_controller.h"
#include "chrome/browser/ui/views/frame/vertical_tab_strip_region_view.h"
#include "chrome/browser/ui/views/frame/web_contents_close_handler.h"
#include "chrome/browser/ui/views/fullscreen_control/fullscreen_control_host.h"
#include "chrome/browser/ui/views/hats/hats_next_web_dialog.h"
#include "chrome/browser/ui/views/incognito_clear_browsing_data_dialog_coordinator.h"
#include "chrome/browser/ui/views/infobars/infobar_container_view.h"
#include "chrome/browser/ui/views/interaction/browser_elements_views.h"
#include "chrome/browser/ui/views/location_bar/intent_chip_button.h"
#include "chrome/browser/ui/views/location_bar/intent_picker_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/location_bar/star_view.h"
#include "chrome/browser/ui/views/new_tab_footer/footer_web_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_popup_closer.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/page_action/page_action_icon_controller.h"
#include "chrome/browser/ui/views/page_action/page_action_icon_view.h"
#include "chrome/browser/ui/views/page_action/page_action_view.h"
#include "chrome/browser/ui/views/profiles/avatar_toolbar_button.h"
#include "chrome/browser/ui/views/profiles/profile_indicator_icon.h"
#include "chrome/browser/ui/views/profiles/profile_menu_coordinator.h"
#include "chrome/browser/ui/views/side_panel/side_panel.h"
#include "chrome/browser/ui/views/side_panel/side_panel_coordinator.h"
#include "chrome/browser/ui/views/side_panel/side_panel_util.h"
#include "chrome/browser/ui/views/status_bubble_views.h"
#include "chrome/browser/ui/views/tab_contents/chrome_web_contents_view_focus_helper.h"
#include "chrome/browser/ui/views/tab_search_bubble_host.h"
#include "chrome/browser/ui/views/tabs/browser_tab_strip_controller.h"
#include "chrome/browser/ui/views/tabs/new_tab_button.h"
#include "chrome/browser/ui/views/tabs/projects/projects_panel_view.h"
#include "chrome/browser/ui/views/tabs/shared/tab_strip_combo_button.h"
#include "chrome/browser/ui/views/tabs/shared/tab_strip_flat_edge_button.h"
#include "chrome/browser/ui/views/tabs/tab.h"
#include "chrome/browser/ui/views/tabs/tab/tab_accessibility.h"
#include "chrome/browser/ui/views/tabs/tab_search_button.h"
#include "chrome/browser/ui/views/tabs/tab_strip.h"
#include "chrome/browser/ui/views/tabs/vertical/vertical_tab_strip_top_container.h"
#include "chrome/browser/ui/views/theme_copying_widget.h"
#include "chrome/browser/ui/views/toolbar/browser_app_menu_button.h"
#include "chrome/browser/ui/views/toolbar/chrome_labs/chrome_labs_coordinator.h"
#include "chrome/browser/ui/views/toolbar/pinned_toolbar_actions_container.h"
#include "chrome/browser/ui/views/toolbar/reload_control.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/browser/ui/views/update_recommended_message_box.h"
#include "chrome/browser/ui/views/user_education/browser_user_education_service.h"
#include "chrome/browser/ui/views/web_apps/frame_toolbar/web_app_frame_toolbar_view.h"
#include "chrome/browser/ui/waap/initial_web_ui_manager.h"
#include "chrome/browser/ui/waap/initial_webui_window_metrics_manager.h"
#include "chrome/browser/ui/web_applications/app_browser_controller.h"
#include "chrome/browser/ui/webui/top_chrome/webui_contents_preload_manager.h"
#include "chrome/browser/ui/window_sizer/window_sizer.h"
#include "chrome/browser/user_education/user_education_service.h"
#include "chrome/browser/user_education/user_education_service_factory.h"
#include "chrome/common/channel_info.h"
#include "chrome/common/chrome_switches.h"
#include "chrome/common/pref_names.h"
#include "chrome/common/url_constants.h"
#include "chrome/grit/branded_strings.h"
#include "chrome/grit/generated_resources.h"
#include "chrome/grit/theme_resources.h"
#include "components/collaboration/public/messaging/message.h"
#include "components/content_settings/core/common/features.h"
#include "components/enterprise/buildflags/buildflags.h"
#include "components/feature_engagement/public/event_constants.h"
#include "components/feature_engagement/public/feature_constants.h"
#include "components/feature_engagement/public/tracker.h"
#include "components/infobars/content/content_infobar_manager.h"
#include "components/javascript_dialogs/app_modal_dialog_controller.h"
#include "components/javascript_dialogs/app_modal_dialog_queue.h"
#include "components/javascript_dialogs/app_modal_dialog_view.h"
#include "components/performance_manager/public/features.h"
#include "components/permissions/permission_request_manager.h"
#include "components/prefs/pref_service.h"
#include "components/reading_list/core/reading_list_pref_names.h"
#include "components/safe_browsing/core/browser/password_protection/metrics_util.h"
#include "components/saved_tab_groups/public/features.h"
#include "components/search/ntp_features.h"
#include "components/sessions/core/tab_restore_service.h"
#include "components/split_tabs/split_tab_id.h"
#include "components/split_tabs/split_tab_visual_data.h"
#include "components/startup_metric_utils/browser/startup_metric_utils.h"
#include "components/sync/service/sync_service.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/tabs/public/tab_group.h"
#include "components/tabs/public/tab_interface.h"
#include "components/user_education/common/feature_promo/feature_promo_handle.h"
#include "components/user_education/common/feature_promo/feature_promo_result.h"
#include "components/user_education/common/help_bubble/help_bubble_factory_registry.h"
#include "components/user_education/common/new_badge/new_badge_controller.h"
#include "components/user_education/common/user_education_features.h"
#include "components/user_education/views/help_bubble_view.h"
#include "components/user_education/views/view_subregion_anchor.h"
#include "components/version_info/channel.h"
#include "components/web_modal/web_contents_modal_dialog_manager.h"
#include "components/webapps/browser/banners/app_banner_manager.h"
#include "components/webapps/browser/banners/installable_web_app_check_result.h"
#include "components/webapps/browser/banners/web_app_banner_data.h"
#include "content/public/browser/browser_accessibility_state.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/keyboard_event_processing_result.h"
#include "content/public/browser/permission_controller.h"
#include "content/public/browser/permission_descriptor_util.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_view_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/content_switches.h"
#include "content/public/common/drop_data.h"
#include "extensions/common/command.h"
#include "third_party/blink/public/common/features.h"
#include "third_party/blink/public/common/permissions/permission_utils.h"
#include "ui/accessibility/ax_enums.mojom-shared.h"
#include "ui/accessibility/ax_node_data.h"
#include "ui/accessibility/platform/assistive_tech.h"
#include "ui/accessibility/platform/ax_mode_observer.h"
#include "ui/accessibility/platform/ax_platform.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/base/dragdrop/os_exchange_data.h"
#include "ui/base/hit_test.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/mojom/window_show_state.mojom.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/base/text/bytes_formatting.h"
#include "ui/base/theme_provider.h"
#include "ui/base/ui_base_features.h"
#include "ui/base/window_open_disposition.h"
#include "ui/base/window_open_disposition_utils.h"
#include "ui/color/color_id.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/paint_recorder.h"
#include "ui/content_accelerators/accelerator_util.h"
#include "ui/display/screen.h"
#include "ui/events/event_utils.h"
#include "ui/gfx/animation/animation_runner.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/outsets.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/scrollbar_size.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/accessibility/view_accessibility_utils.h"
#include "ui/views/animation/compositor_animation_runner.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/menu_button.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/interaction/element_tracker_views.h"
#include "ui/views/layout/fill_layout.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/views_features.h"
#include "ui/views/widget/native_widget.h"
#include "ui/views/widget/root_view.h"
#include "ui/views/widget/sublevel_manager.h"
#include "ui/views/widget/widget.h"
#include "ui/views/window/dialog_delegate.h"
#include "ui/views/window/hit_test_utils.h"

#include "chrome/browser/ui/signin/signin_view_controller.h"
#include "chrome/browser/ui/views/download/bubble/download_toolbar_ui_controller.h"

#if BUILDFLAG(IS_MAC)
#include "chrome/browser/global_keyboard_shortcuts_mac.h"
#include "chrome/browser/ui/fullscreen_util_mac.h"
#include "chrome/browser/ui/views/frame/immersive_mode_overlay_views_mac.h"
#include "components/remote_cocoa/app_shim/application_bridge.h"
#include "components/remote_cocoa/browser/application_host.h"
#endif

#if defined(USE_AURA)
#include "chrome/browser/ui/views/theme_profile_key.h"
#include "ui/aura/client/window_parenting_client.h"
#include "ui/aura/window.h"
#include "ui/aura/window_tree_host.h"
#endif



#if BUILDFLAG(ENABLE_WEBUI_TAB_STRIP)
#include "chrome/browser/ui/views/frame/webui_tab_strip_container_view.h"
#endif  // BUILDFLAG(ENABLE_WEBUI_TAB_STRIP)

using base::UserMetricsAction;
using content::WebContents;
using input::NativeWebKeyboardEvent;
using web_modal::WebContentsModalDialogHost;

// vimbrowser: gutted (anonymous-namespace helpers dropped).

// Implements the exclusive access context and bubble context.
class BrowserView::ExclusiveAccessContextImpl
    : public ExclusiveAccessContext,
      public ExclusiveAccessBubbleViewsContext {
 public:
  explicit ExclusiveAccessContextImpl(BrowserView& browser_view)
      : browser_view_(browser_view) {}
  ExclusiveAccessContextImpl(const ExclusiveAccessContextImpl&) = delete;
  void operator=(const ExclusiveAccessContextImpl&) = delete;
  ~ExclusiveAccessContextImpl() override = default;

  bool IsFullscreenBubbleVisible() const {
    return exclusive_access_bubble_ != nullptr;
  }

  ExclusiveAccessBubbleViews* exclusive_access_bubble() {
    return exclusive_access_bubble_.get();
  }

  bool IsFullscreen() const override { return browser_view_->IsFullscreen(); }

  Profile* GetProfile() override { return browser_view_->GetProfile(); }

  void UpdateUIForTabFullscreen() override {
    browser_view_->GetFrameView()->UpdateFullscreenTopUI();
    // Layout can change in vertical tabstrip mode when going from fullscreen
    // to tab fullscreen and vice-versa.
    browser_view_->InvalidateLayout();
  }

  WebContents* GetWebContentsForExclusiveAccess() override {
    return browser_view_->GetActiveWebContents();
  }

  bool CanUserEnterFullscreen() const override {
    return browser_view_->CanFullscreen();
  }

  bool CanUserExitFullscreen() const override {
    return !platform_util::IsBrowserLockedFullscreen(browser_view_->browser());
  }

  ExclusiveAccessManager* GetExclusiveAccessManager() override {
    return browser_view_->browser_->GetFeatures().exclusive_access_manager();
  }

  ui::AcceleratorProvider* GetAcceleratorProvider() override {
    return &browser_view_.get();
  }

  gfx::NativeView GetBubbleParentView() const override {
    return browser_view_->GetWidget()->GetNativeView();
  }

  gfx::Rect GetClientAreaBoundsInScreen() const override {
    return browser_view_->GetWidget()->GetClientAreaBoundsInScreen();
  }

  bool IsImmersiveModeEnabled() const override {
    return ImmersiveModeController::From(browser_view_->browser())->IsEnabled();
  }

  gfx::Rect GetTopContainerBoundsInScreen() override {
    return browser_view_->top_container_->GetBoundsInScreen();
  }

  void DestroyAnyExclusiveAccessBubble() override {
    exclusive_access_bubble_.reset();
    exclusive_access_bubble_destruction_task_id_.reset();
  }

  void EnterFullscreen(const url::Origin& origin,
                       ExclusiveAccessBubbleType bubble_type,
                       FullscreenTabParams fullscreen_tab_params) override {
    int64_t display_id = fullscreen_tab_params.display_id;
    if (base::FeatureList::IsEnabled(features::kAsyncFullscreenWindowState)) {
      browser_view_->RequestFullscreen(true, display_id);
    } else {
      auto* screen = display::Screen::Get();
      auto display =
          screen->GetDisplayNearestWindow(browser_view_->GetNativeWindow());
      const bool requesting_another_screen =
          display_id != display.id() &&
          display_id != display::kInvalidDisplayId;
      if (IsFullscreen() && !requesting_another_screen) {
        // Nothing to do.
        return;
      }
      browser_view_->ProcessFullscreen(true, display_id);
    }
  }

  void ExitFullscreen() override {
    if (browser_view_->IsForceFullscreen()) {
      return;
    }

    if (base::FeatureList::IsEnabled(features::kAsyncFullscreenWindowState)) {
      browser_view_->RequestFullscreen(false, display::kInvalidDisplayId);
    } else {
      if (!IsFullscreen()) {
        return;  // Nothing to do.
      }
      browser_view_->ProcessFullscreen(false, display::kInvalidDisplayId);
    }
  }

  void UpdateExclusiveAccessBubble(
      const ExclusiveAccessBubbleParams& params,
      ExclusiveAccessBubbleHideCallback first_hide_callback) override {
    // Trusted pinned mode does not allow to escape. So do not show the bubble.
    bool is_trusted_pinned =
        platform_util::IsBrowserLockedFullscreen(browser_view_->browser_.get());

    // Whether we should remove the bubble if it exists, or not show the bubble.
    // TODO(jamescook): Figure out what to do with mouse-lock.
    bool should_close_bubble = is_trusted_pinned;
    if (!params.has_download) {
      // ...TYPE_NONE indicates deleting the bubble, except when used with
      // download.
      should_close_bubble |= params.type == EXCLUSIVE_ACCESS_BUBBLE_TYPE_NONE;
    }

    if (should_close_bubble) {
      if (first_hide_callback) {
        std::move(first_hide_callback)
            .Run(ExclusiveAccessBubbleHideReason::kNotShown);
      }

      // If we intend to close the bubble but it has already been deleted no
      // action is needed.
      if (!exclusive_access_bubble_) {
        return;
      }
      // Exit if we've already queued up a task to close the bubble.
      if (exclusive_access_bubble_destruction_task_id_) {
        return;
      }
      // `HideImmediately()` will trigger a callback for the current bubble with
      // `ExclusiveAccessBubbleHideReason::kInterrupted` if available.
      exclusive_access_bubble_->HideImmediately();

      // Perform the destroy async. State updates in the exclusive access bubble
      // view may call back into this method. This otherwise results in
      // premature deletion of the bubble view and UAFs. See crbug.com/1426521.
      exclusive_access_bubble_destruction_task_id_ =
          exclusive_access_bubble_cancelable_task_tracker_.PostTask(
              base::SingleThreadTaskRunner::GetCurrentDefault().get(),
              FROM_HERE,
              base::BindOnce(
                  &ExclusiveAccessContextImpl::DestroyAnyExclusiveAccessBubble,
                  weak_ptr_factory_.GetWeakPtr()));
      return;
    }

    if (exclusive_access_bubble_) {
      if (exclusive_access_bubble_destruction_task_id_) {
        // We previously posted a destruction task, but now we want to reuse the
        // bubble. Cancel the destruction task.
        exclusive_access_bubble_cancelable_task_tracker_.TryCancel(
            exclusive_access_bubble_destruction_task_id_.value());
        exclusive_access_bubble_destruction_task_id_.reset();
      }
      exclusive_access_bubble_->Update(params, std::move(first_hide_callback));
      return;
    }

    exclusive_access_bubble_ = std::make_unique<ExclusiveAccessBubbleViews>(
        this, params, std::move(first_hide_callback));
  }

  bool IsExclusiveAccessBubbleDisplayed() const override {
    return exclusive_access_bubble_ && (exclusive_access_bubble_->IsShowing() ||
                                        exclusive_access_bubble_->IsVisible());
  }

  void OnExclusiveAccessUserInput() override {
    if (exclusive_access_bubble_.get()) {
      exclusive_access_bubble_->OnUserInput();
    }
  }

 private:
  const raw_ref<BrowserView> browser_view_;
  std::unique_ptr<ExclusiveAccessBubbleViews> exclusive_access_bubble_;
  // Tracks the task to asynchronously destroy the exclusive access bubble.
  base::CancelableTaskTracker exclusive_access_bubble_cancelable_task_tracker_;
  std::optional<base::CancelableTaskTracker::TaskId>
      exclusive_access_bubble_destruction_task_id_;
  base::WeakPtrFactory<ExclusiveAccessContextImpl> weak_ptr_factory_{this};
};

class BrowserView::AccessibilityModeObserver : public ui::AXModeObserver {
 public:
  explicit AccessibilityModeObserver(BrowserView* browser_view)
      : browser_view_(browser_view) {
    ax_mode_observation_.Observe(&ui::AXPlatform::GetInstance());
  }

 private:
  // ui::AXModeObserver:
  void OnAssistiveTechChanged(ui::AssistiveTech assistive_tech) override {
    // The WebUI tablet/"touchable" tabstrip is not used when a screen reader is
    // active - see `WebUITabStripContainerView::UseTouchableTabStrip()`.
    // However, updating the assistive tech state in order to read it is slow,
    // so instead of trying to it synchronously at startup, respond to updates
    // here, then pass them to the browser via post so the tabstrip state can
    // be properly updated on a fresh call stack.
    if (ui::IsScreenReader(assistive_tech)) {
      base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE, base::BindOnce(&BrowserView::MaybeInitializeWebUITabStrip,
                                    browser_view_->GetAsWeakPtr()));
    }
  }

  const raw_ptr<BrowserView> browser_view_;
  base::ScopedObservation<ui::AXPlatform, ui::AXModeObserver>
      ax_mode_observation_{this};
};

///////////////////////////////////////////////////////////////////////////////
// BrowserView, public:

BrowserView::BrowserView() : BrowserView(nullptr) {}

// vimbrowser: gutted (BrowserView::BrowserView is never constructed).

void BrowserView::InitBrowser(Browser* browser) {}

BrowserView::~BrowserView() {
  NOTREACHED();
}

// static
BrowserWindow* BrowserWindow::FindBrowserWindowWithWebContents(
    content::WebContents* web_contents) {
  return {};
}

// static
BrowserView* BrowserView::GetBrowserViewForNativeWindow(
    gfx::NativeWindow window) {
  return {};
}

// static
BrowserView* BrowserView::GetBrowserViewForBrowser(
    const BrowserWindowInterface* browser) {
  return {};
}

// static
void BrowserView::SetDisableRevealerDelayForTesting(bool disable) {}

gfx::Rect BrowserView::GetFindBarBoundingBoxImpl() const {
  return {};
}

gfx::Rect BrowserView::GetFindBarBoundingBox() const {
  return {};
}

ClientFrameElementInfo BrowserView::GetFrameElementInfo() const {
  return {};
}

gfx::Size BrowserView::GetWebAppFrameToolbarPreferredSize() const {
  return {};
}

void BrowserView::SetSidePanelAnimationContent(views::View* content) {}

views::View* BrowserView::GetSidePanelAnimationContent() {
  return {};
}

ContentsContainerView* BrowserView::GetActiveContentsContainerView() {
  return {};
}

ContentsContainerView* BrowserView::GetContentsContainerViewFor(
    content::WebContents* web_contents) {
  return {};
}

std::vector<ContentsContainerView*> BrowserView::GetContentsContainerViews() {
  return {};
}

#if BUILDFLAG(IS_MAC)
bool BrowserView::UsesImmersiveFullscreenMode() const {
  return {};
}

bool BrowserView::UsesImmersiveFullscreenTabbedMode() const {
  return {};
}
#endif

TabStripRegionView* BrowserView::tab_strip_view() const {
  return {};
}

TabSearchBubbleHost* BrowserView::GetTabSearchBubbleHost() {
  return {};
}

ExclusiveAccessBubbleViews* BrowserView::GetExclusiveAccessBubble() {
  return {};
}

ExclusiveAccessBubbleViewsContext*
BrowserView::GetExclusiveAccessBubbleViewsContextForTesting() {
  return {};
}

bool BrowserView::GetTabStripVisible() const {
  return {};
}

bool BrowserView::ShouldDrawTabStrokes() const {
  return {};
}

bool BrowserView::ShouldDrawTabStrip() const {
  return {};
}

bool BrowserView::ShouldDrawVerticalTabStrip() const {
  return {};
}

bool BrowserView::ShouldDrawWebAppFrameToolbar() const {
  return {};
}

bool BrowserView::IsVerticalTabStripCollapsed() const {
  return {};
}

bool BrowserView::GetIncognito() const {
  return {};
}

bool BrowserView::GetGuestSession() const {
  return {};
}

bool BrowserView::GetRegularOrGuestSession() const {
  return {};
}

bool BrowserView::GetAccelerator(int cmd_id,
                                 ui::Accelerator* accelerator) const {
  return {};
}

bool BrowserView::IsAcceleratorRegistered(const ui::Accelerator& accelerator) {
  return {};
}

WebContents* BrowserView::GetActiveWebContents() {
  return {};
}

bool BrowserView::GetSupportsTabStrip() const {
  return {};
}

bool BrowserView::GetIsNormalType() const {
  return {};
}

bool BrowserView::GetIsWebAppType() const {
  return {};
}

bool BrowserView::GetIsPictureInPictureType() const {
  return {};
}

std::optional<blink::mojom::PictureInPictureWindowOptions>
BrowserView::GetDocumentPictureInPictureOptions() const {
  return {};
}

bool BrowserView::GetTopControlsSlideBehaviorEnabled() const {
  return {};
}

float BrowserView::GetTopControlsSlideBehaviorShownRatio() const {
  return {};
}

views::Widget* BrowserView::GetWidgetForAnchoring() {
  return {};
}

bool BrowserView::IsInSplitView() const {
  return {};
}

void BrowserView::OnVerticalTabStripModeChanged(
    tabs::VerticalTabStripStateController* controller) {}

void BrowserView::OnProjectsPanelStateChanged(
    ProjectsPanelStateController* controller) {}

///////////////////////////////////////////////////////////////////////////////
// BrowserView, BrowserWindow implementation:

void BrowserView::Show() {}

void BrowserView::ShowInactive() {}

void BrowserView::Hide() {}

bool BrowserView::IsVisible() const {
  return {};
}

void BrowserView::SetBounds(const gfx::Rect& bounds) {}

void BrowserView::Close() {}

void BrowserView::Activate() {}

void BrowserView::Deactivate() {}

bool BrowserView::IsActive() const {
  return {};
}

void BrowserView::FlashFrame(bool flash) {}

ui::ZOrderLevel BrowserView::GetZOrderLevel() const {
  return {};
}

void BrowserView::SetZOrderLevel(ui::ZOrderLevel level) {}

gfx::NativeWindow BrowserView::GetNativeWindow() const {
  return {};
}

bool BrowserView::IsOnCurrentWorkspace() const {
  return {};
}

bool BrowserView::IsVisibleOnScreen() const {
  return {};
}

void BrowserView::SetTopControlsShownRatio(content::WebContents* web_contents,
                                           float ratio) {}

bool BrowserView::DoBrowserControlsShrinkRendererSize(
    const content::WebContents* contents) const {
  return {};
}

ui::NativeTheme* BrowserView::GetNativeTheme() {
  return {};
}

const ui::ThemeProvider* BrowserView::GetThemeProvider() const {
  return {};
}

const ui::ColorProvider* BrowserView::GetColorProvider() const {
  return {};
}

ui::ElementContext BrowserView::GetElementContext() {
  return {};
}

int BrowserView::GetTopControlsHeight() const {
  return {};
}

void BrowserView::SetTopControlsGestureScrollInProgress(bool in_progress) {}

std::vector<StatusBubble*> BrowserView::GetStatusBubbles() {
  return {};
}

void BrowserView::UpdateTitleBar() {}

void BrowserView::BookmarkBarStateChanged(
    BookmarkBar::AnimateChangeType change_type) {}

void BrowserView::TemporarilyShowBookmarkBar(base::TimeDelta duration) {}

void BrowserView::UpdateDevTools(content::WebContents* inspected_web_contents) {}

bool BrowserView::CanDockDevTools() const {
  return {};
}

void BrowserView::UpdateLoadingAnimations(bool is_visible) {}

void BrowserView::SetLoadingAnimationStateChangeClosureForTesting(
    base::OnceClosure closure) {}

gfx::Point BrowserView::GetThemeOffsetFromBrowserView() const {
  return {};
}

void BrowserView::WillDestroyToolbar() {}

bool BrowserView::IsLoadingAnimationRunning() const {
  return {};
}

void BrowserView::SetStarredState(bool is_starred) {}

void BrowserView::OnActiveTabChanged(content::WebContents* old_contents,
                                     content::WebContents* new_contents,
                                     int index,
                                     int reason) {}

void BrowserView::OnTabDetached(content::WebContents* contents,
                                bool was_active) {}

void BrowserView::ZoomChangedForActiveTab(bool can_show_bubble) {}

gfx::Rect BrowserView::GetRestoredBounds() const {
  return {};
}

ui::mojom::WindowShowState BrowserView::GetRestoredState() const {
  return {};
}

gfx::Rect BrowserView::GetBounds() const {
  return {};
}

gfx::Size BrowserView::GetContentsSize() const {
  return {};
}

void BrowserView::SetContentsSize(const gfx::Size& size) {}

bool BrowserView::IsMaximized() const {
  return {};
}

bool BrowserView::IsMinimized() const {
  return {};
}

void BrowserView::Maximize() {}

void BrowserView::Minimize() {}

void BrowserView::Restore() {}

bool BrowserView::ShouldHideUIForFullscreen() const {
  return {};
}

bool BrowserView::IsFullscreen() const {
  return {};
}

bool BrowserView::IsFullscreenBubbleVisible() const {
  return {};
}

bool BrowserView::IsForceFullscreen() const {
  return {};
}

void BrowserView::SetForceFullscreen(bool force_fullscreen) {}

void BrowserView::RestoreFocus() {}

void BrowserView::FullscreenStateChanging() {}

void BrowserView::FullscreenStateChanged() {}

void BrowserView::SetToolbarButtonProvider(ToolbarButtonProvider* provider) {}

void BrowserView::UpdatePageActionIcon(PageActionIconType type) {}

void BrowserView::ExecutePageActionIconForTesting(PageActionIconType type) {}

LocationBar* BrowserView::GetLocationBar() const {
  return {};
}

void BrowserView::SetFocusToLocationBar(bool is_user_initiated) {}

void BrowserView::UpdateReloadStopState(bool is_loading, bool force) {}

void BrowserView::UpdateToolbar(content::WebContents* contents) {}

bool BrowserView::UpdateToolbarSecurityState() {
  return {};
}

void BrowserView::UpdateCustomTabBarVisibility(bool visible, bool animate) {}

void BrowserView::SetDevToolsScrimVisibility(bool visible) {}

void BrowserView::ResetToolbarTabState(content::WebContents* contents) {}

void BrowserView::FocusToolbar() {}

void BrowserView::ToolbarSizeChanged(bool is_animating) {}

void BrowserView::TabDraggingStatusChanged(bool is_dragging) {}

TabDragTarget* BrowserView::GetTabDragTarget(
    const gfx::Point& point_in_screen) {
  return {};
}


base::CallbackListSubscription BrowserView::AddOnLinkOpeningFromGestureCallback(
    OnLinkOpeningFromGestureCallback callback) {
  return {};
}

void BrowserView::LinkOpeningFromGesture(WindowOpenDisposition disposition) {}

bool BrowserView::AppUsesWindowControlsOverlay() const {
  return {};
}

bool BrowserView::AppUsesTabbed() const {
  return {};
}

bool BrowserView::IsWindowControlsOverlayEnabled() const {
  return {};
}

void BrowserView::UpdateWindowControlsOverlayEnabled() {}

void BrowserView::UpdateWindowControlsOverlayToggleVisible() {}

void BrowserView::UpdateUnframedModeEnabled() {}

void BrowserView::UpdateWindowManagementPermission(
    content::PermissionResult result) {}

void BrowserView::SetWindowManagementPermissionSubscriptionForUnframedMode(
    content::WebContents* web_contents) {}

void BrowserView::ToggleWindowControlsOverlayEnabled(base::OnceClosure done) {}

bool BrowserView::WidgetOwnedByAnchorContainsPoint(
    const gfx::Point& point_in_browser_view_coords) {
  return {};
}

bool BrowserView::IsUnframedModeEnabled() const {
  return {};
}

void BrowserView::ShowChromeLabs() {}

views::WebView* BrowserView::GetActiveContentsWebView() {
  return {};
}

BrowserView* BrowserView::AsBrowserView() {
  return {};
}

bool BrowserView::AppUsesUnframedMode() const {
  return {};
}

bool BrowserView::AreDraggableRegionsEnabled() const {
  return {};
}

void BrowserView::FocusBookmarksToolbar() {}

void BrowserView::FocusInactivePopupForAccessibility() {}

void BrowserView::FocusAppMenu() {}

void BrowserView::RotatePaneFocus(bool forwards) {}

void BrowserView::FocusWebContentsPane() {}

bool BrowserView::ActivateFirstInactiveBubbleForAccessibility() {
  return {};
}

void BrowserView::TryNotifyWindowBoundsChanged(const gfx::Rect& widget_bounds) {}

void BrowserView::OnWidgetVisibilityChanged(views::Widget* widget,
                                            bool visible) {}

std::optional<bool> BrowserView::GetWebApiWindowResizable() const {
  return {};
}

bool BrowserView::GetCanResize() {
  return {};
}

// TODO(laurila, crbug.com/1466855): Map into new `ui::DisplayState` enum
// instead of `ui::mojom::WindowShowState`.
ui::mojom::WindowShowState BrowserView::GetWindowShowState() const {
  return {};
}

void BrowserView::SetResizableFromWebApi(std::optional<bool> resizable) {}

void BrowserView::SynchronizeRenderWidgetHostVisualPropertiesForMainFrame() {}

void BrowserView::NotifyWidgetSizeConstraintsChanged() {}

void BrowserView::OnWidgetShowStateChanged(views::Widget* widget) {}

void BrowserView::OnWidgetWindowModalVisibilityChanged(views::Widget* widget,
                                                       bool visible) {}

void BrowserView::TitleWasSet(content::NavigationEntry* entry) {}

void BrowserView::TouchModeChanged() {}

void BrowserView::MaybeShowReadingListInSidePanelIPH() {}

void BrowserView::MaybeShowTabStripToolbarButtonIPH() {}

bool BrowserView::IsBookmarkBarVisible() const {
  return {};
}

bool BrowserView::IsBookmarkBarAnimating() const {
  return {};
}

bool BrowserView::IsTabStripEditable() const {
  return {};
}

void BrowserView::DisableTabStripEditingForTesting() {}

bool BrowserView::IsToolbarVisible() const {
  return {};
}

bool BrowserView::IsToolbarShowing() const {
  return {};
}

bool BrowserView::IsLocationBarVisible() const {
  return {};
}

void BrowserView::ShowUpdateChromeDialog() {}

void BrowserView::ShowIntentPickerBubble(
    std::vector<IntentPickerBubbleView::AppInfo> app_info,
    bool show_stay_in_chrome,
    bool show_remember_selection,
    apps::IntentPickerBubbleType bubble_type,
    const std::optional<url::Origin>& initiating_origin,
    IntentPickerResponse callback) {}

void BrowserView::ShowBookmarkBubble(const GURL& url, bool already_bookmarked) {}

DownloadBubbleUIController* BrowserView::GetDownloadBubbleUIController() {
  return {};
}

void BrowserView::ConfirmBrowserCloseWithPendingDownloads(
    int download_count,
    Browser::DownloadCloseType dialog_type,
    base::OnceCallback<void(bool)> callback) {}

void BrowserView::UserChangedTheme(BrowserThemeChangeType theme_change_type) {}

void BrowserView::ShowAppMenu() {}

content::KeyboardEventProcessingResult BrowserView::PreHandleKeyboardEvent(
    const NativeWebKeyboardEvent& event) {
  return {};
}

void BrowserView::PreHandleDragUpdate(const content::DropData& drop_data,
                                      const gfx::PointF& point) {}

void BrowserView::PreHandleDragExit() {}

void BrowserView::HandleDragEnded() {}

bool BrowserView::HandleKeyboardEvent(const NativeWebKeyboardEvent& event) {
  return {};
}

#if BUILDFLAG(IS_MAC)
// vimbrowser: gutted (anonymous-namespace helpers dropped).
#endif

void BrowserView::Cut() {}
void BrowserView::Copy() {}
void BrowserView::Paste() {}

// TODO(devint): http://b/issue?id=1117225 Cut, Copy, and Paste are always
// enabled in the page menu regardless of whether the command will do
// anything. When someone selects the menu item, we just act as if they hit
// the keyboard shortcut for the command by sending the associated key press
// to windows. The real fix to this bug is to disable the commands when they
// won't do anything. We'll need something like an overall clipboard command
// manager to do that.
void BrowserView::CutCopyPaste(int command_id) {}

std::unique_ptr<FindBar> BrowserView::CreateFindBar() {
  return {};
}

WebContentsModalDialogHost* BrowserView::GetWebContentsModalDialogHost() {
  return {};
}

WebContentsModalDialogHost* BrowserView::GetWebContentsModalDialogHostFor(
    content::WebContents* web_contents) {
  return {};
}

BookmarkBarView* BrowserView::GetBookmarkBarView() const {
  return {};
}

LocationBarView* BrowserView::GetLocationBarView() const {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// BrowserView, TabStripModelObserver implementation:

void BrowserView::OnSplitTabChanged(const SplitTabChange& change) {}

void BrowserView::OnTabChangedAt(tabs::TabInterface* tab,
                                 int index,
                                 TabChangeType change_type) {}

void BrowserView::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {}

void BrowserView::TabStripEmpty() {}

void BrowserView::WillCloseAllTabs(TabStripModel* tab_strip_model) {}

void BrowserView::CloseAllTabsStopped(TabStripModel* tab_strip_model,
                                      CloseAllStoppedReason reason) {}

///////////////////////////////////////////////////////////////////////////////
// BrowserView, ui::AcceleratorProvider implementation:

bool BrowserView::GetAcceleratorForCommandId(
    int command_id,
    ui::Accelerator* accelerator) const {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// BrowserView, views::WidgetDelegate implementation:

bool BrowserView::CanResize() const {
  return {};
}

bool BrowserView::CanFullscreen() const {
  return {};
}

bool BrowserView::CanMaximize() const {
  return {};
}

bool BrowserView::CanActivate() const {
  return {};
}

std::u16string BrowserView::GetWindowTitle() const {
  return {};
}

std::u16string BrowserView::GetAccessibleWindowTitle() const {
  return {};
}

std::u16string BrowserView::GetAccessibleWindowTitleForChannelAndProfile(
    version_info::Channel channel,
    Profile* profile) const {
  return {};
}

void BrowserView::UpdateAccessibleNameForAllTabs() {}

std::vector<views::NativeViewHost*>
BrowserView::GetNativeViewHostsForTopControlsSlide() {
  return {};
}

void BrowserView::ReparentTopContainerForStartOfImmersive() {}

void BrowserView::ReparentTopContainerForEndOfImmersive() {}

void BrowserView::ReparentTabStripAndWebAppViewsToTopContainer(
    TabStripAndWebAppViewsReparentedState mode) {}

void BrowserView::ReparentTabStripAndWebAppViewsToBrowserView(
    TabStripAndWebAppViewsReparentedState mode) {}

void BrowserView::EnsureFocusOrder() {}

bool BrowserView::CanChangeWindowIcon() const {
  return {};
}

views::View* BrowserView::GetInitiallyFocusedView() {
  return {};
}

bool BrowserView::ShouldShowWindowTitle() const {
  return {};
}

bool BrowserView::ShouldShowWindowIcon() const {
  return {};
}

ui::ImageModel BrowserView::GetWindowAppIcon() {
  return {};
}

ui::ImageModel BrowserView::GetWindowIcon() {
  return {};
}

bool BrowserView::ExecuteWindowsCommand(int command_id) {
  return {};
}

std::string BrowserView::GetWindowName() const {
  return {};
}

bool BrowserView::ShouldSaveWindowPlacement() const {
  return {};
}

void BrowserView::SaveWindowPlacement(const gfx::Rect& bounds,
                                      ui::mojom::WindowShowState show_state) {}

bool BrowserView::GetSavedWindowPlacement(
    const views::Widget* widget,
    gfx::Rect* bounds,
    ui::mojom::WindowShowState* show_state) const {
  return {};
}

views::View* BrowserView::GetContentsView() {
  return {};
}

views::ClientView* BrowserView::CreateClientView(views::Widget* widget) {
  return {};
}

views::View* BrowserView::CreateOverlayView() {
  return {};
}

#if BUILDFLAG(IS_MAC)
views::View* BrowserView::CreateMacOverlayView() {
  return {};
}
#endif  // IS_MAC

void BrowserView::OnWidgetDestroying(views::Widget* widget) {}

void BrowserView::OnWidgetActivationChanged(views::Widget* widget,
                                            bool active) {}

void BrowserView::OnWidgetBoundsChanged(views::Widget* widget,
                                        const gfx::Rect& new_bounds) {}

void BrowserView::OnWindowBeginUserBoundsChange() {}

void BrowserView::OnWindowEndUserBoundsChange() {}

void BrowserView::OnWidgetMove() {}

views::Widget* BrowserView::GetWidget() {
  return {};
}

const views::Widget* BrowserView::GetWidget() const {
  return {};
}

void BrowserView::CreateTabSearchBubble(
    const tab_search::mojom::TabSearchSection section) {}

void BrowserView::CloseTabSearchBubble() {}

void BrowserView::DeleteBrowserWindow() {}

void BrowserView::SetForceShowBookmarkBarFlag(
    BookmarkBarController::ForceShowFlag flag) {}

void BrowserView::ClearForceShowBookmarkBarFlag(
    BookmarkBarController::ForceShowFlag flag) {}

BookmarkBar::State BrowserView::bookmark_bar_state() const {
  return {};
}

void BrowserView::UpdateTabSearchBubbleHost() {}

void BrowserView::ShowSplitView(bool focus_active_view) {}

void BrowserView::HideSplitView() {}

void BrowserView::UpdateActiveTabInSplitView() {}

void BrowserView::UpdateContentsInSplitView(
    const std::vector<std::pair<tabs::TabInterface*, int>>& prev_tabs,
    const std::vector<std::pair<tabs::TabInterface*, int>>& new_tabs) {}

bool BrowserView::IsTabChangeInSplitView(content::WebContents* old_contents,
                                         content::WebContents* new_contents) {
  return {};
}

void BrowserView::UpdateTabModalDialogHost() {}

void BrowserView::MaybeUpdateStoredFocusForWebContents(
    content::WebContents* web_contents) {}

std::vector<ContentsWebView*> BrowserView::GetAllVisibleContentsWebViews() {
  return {};
}

void BrowserView::RevealTabStripIfNeeded() {}

void BrowserView::GetAccessiblePanes(std::vector<views::View*>* panes) {}

bool BrowserView::ShouldDescendIntoChildForEventHandling(
    gfx::NativeView child,
    const gfx::Point& location) {
  return {};
}

bool BrowserView::RotatePaneFocusFromView(views::View* focused_view,
                                          bool forward,
                                          bool enable_wrapping) {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// BrowserView, views::ClientView overrides:

views::CloseRequestResult BrowserView::OnWindowCloseRequested() {
  return {};
}

int BrowserView::NonClientHitTest(const gfx::Point& point) {
  return {};
}

gfx::Size BrowserView::GetMinimumSize() const {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// BrowserView, views::View overrides:

void BrowserView::Layout(PassKey) {}

void BrowserView::OnGestureEvent(ui::GestureEvent* event) {}

void BrowserView::ViewHierarchyChanged(
    const views::ViewHierarchyChangedDetails& details) {}

void BrowserView::AddedToWidget() {}

void BrowserView::RemovedFromWidget() {}

void BrowserView::PaintChildren(const views::PaintInfo& paint_info) {}

void BrowserView::OnThemeChanged() {}

bool BrowserView::GetDropFormats(
    int* formats,
    std::set<ui::ClipboardFormatType>* format_types) {
  return {};
}

bool BrowserView::AreDropTypesRequired() {
  return {};
}

bool BrowserView::CanDrop(const ui::OSExchangeData& data) {
  return {};
}

void BrowserView::OnDragEntered(const ui::DropTargetEvent& event) {}

views::View* BrowserView::GetViewByElementId(ui::ElementIdentifier element_id) {
  return {};
}

const views::View* BrowserView::GetViewByElementId(
    ui::ElementIdentifier element_id) const {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// BrowserView, ui::AcceleratorTarget overrides:

bool BrowserView::AcceleratorPressed(const ui::Accelerator& accelerator) {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// BrowserView, infobars::InfoBarContainer::Delegate overrides:

void BrowserView::InfoBarContainerStateChanged(bool is_animating) {}

void BrowserView::MaybeInitializeWebUITabStrip() {}

void BrowserView::LoadingAnimationTimerCallback() {}

void BrowserView::LoadingAnimationCallback(base::TimeTicks timestamp) {}


bool BrowserView::ShouldShowAvatarToolbarIPH() {
  return {};
}

BrowserFrameView* BrowserView::GetFrameView() {
  return {};
}

const BrowserFrameView* BrowserView::GetFrameView() const {
  return {};
}

BrowserViewLayout* BrowserView::GetBrowserViewLayout() const {
  return {};
}

ContentsLayoutManager* BrowserView::GetContentsLayoutManager() const {
  return {};
}

bool BrowserView::MaybeShowBookmarkBar(WebContents* contents) {
  return {};
}

bool BrowserView::MaybeShowInfoBar(WebContents* contents) {
  return {};
}

bool BrowserView::MaybeUpdateSplitView(content::WebContents* contents) {
  return {};
}

bool BrowserView::MaybeUpdateDevtools(content::WebContents* contents) {
  return {};
}

void BrowserView::UpdateUIForContents(WebContents* contents,
                                      bool should_layout_immediately) {}

void BrowserView::UpdateFastResizeForContentViews(bool fast_resize) {}

int BrowserView::GetClientAreaTop() {
  return {};
}

void BrowserView::PrepareFullscreen(bool fullscreen) {}

void BrowserView::ProcessFullscreen(bool fullscreen, const int64_t display_id) {}

void BrowserView::RequestFullscreen(bool fullscreen, int64_t display_id) {}

void BrowserView::LoadAccelerators() {}

int BrowserView::GetCommandIDForAppCommandID(int app_command_id) const {
  return {};
}

void BrowserView::UpdateAcceleratorMetrics(const ui::Accelerator& accelerator,
                                           int command_id) {}

void BrowserView::ShowAvatarBubbleFromAvatarButton(bool is_source_accelerator) {}

void BrowserView::MaybeShowProfileSwitchIPH() {}

void BrowserView::MaybeShowSupervisedUserProfileSignInIPH() {}

void BrowserView::MaybeShowSignInBenefitsIPH() {}

void BrowserView::ShowHatsDialog(
    const std::string& site_id,
    const std::optional<std::string>& hats_histogram_name,
    const std::optional<uint64_t> hats_survey_ukm_id,
    base::OnceClosure success_callback,
    base::OnceClosure failure_callback,
    const SurveyBitsData& product_specific_bits_data,
    const SurveyStringData& product_specific_string_data) {}

void BrowserView::ShowIncognitoClearBrowsingDataDialog() {}

void BrowserView::ShowIncognitoHistoryDisclaimerDialog() {}

bool BrowserView::IsTabModalPopupDeprecated() const {
  return {};
}

void BrowserView::SetIsTabModalPopupDeprecated(
    bool is_tab_modal_popup_deprecated) {}

void BrowserView::UpdateWebAppStatusIconsVisiblity() {}

ExclusiveAccessContext* BrowserView::GetExclusiveAccessContext() {
  return {};
}

std::string BrowserView::GetWorkspace() const {
  return {};
}

bool BrowserView::IsVisibleOnAllWorkspaces() const {
  return {};
}

void BrowserView::ShowEmojiPanel() {}

void BrowserView::ShowCaretBrowsingDialog() {}

std::unique_ptr<content::EyeDropper> BrowserView::OpenEyeDropper(
    content::RenderFrameHost* frame,
    content::EyeDropperListener* listener) {
  return {};
}

void BrowserView::ActivateAppModalDialog() const {}

bool BrowserView::FindCommandIdForAccelerator(
    const ui::Accelerator& accelerator,
    int* command_id) const {
  return {};
}

void BrowserView::ObserveAppBannerManager(
    webapps::AppBannerManager* new_manager) {}

///////////////////////////////////////////////////////////////////////////////
// BrowserView, ExclusiveAccessContext implementation:
Profile* BrowserView::GetProfile() const {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// BrowserView, ImmersiveModeController::Observer implementation:
void BrowserView::OnImmersiveFullscreenEntered() {}

void BrowserView::OnImmersiveFullscreenExited() {}

void BrowserView::OnImmersiveModeControllerDestroyed() {}

///////////////////////////////////////////////////////////////////////////////
// BrowserView, webapps::AppBannerManager::Observer implementation:
void BrowserView::OnInstallableWebAppStatusUpdated(
    webapps::InstallableWebAppCheckResult result,
    const std::optional<webapps::WebAppBannerData>& data) {}

void BrowserView::OnWillChangeFocus(View* focused_before, View* focused_now) {}
void BrowserView::OnDidChangeFocus(View* focused_before, View* focused_now) {}

WebAppFrameToolbarView* BrowserView::web_app_frame_toolbar() {
  return {};
}

const WebAppFrameToolbarView* BrowserView::web_app_frame_toolbar() const {
  return {};
}

void BrowserView::PaintAsActiveChanged() {}

void BrowserView::FrameColorsChanged() {}

void BrowserView::UpdateAccessibleNameForRootView() {}

void BrowserView::UpdateAccessibleURLForRootView(const GURL& url) {}

void BrowserView::UpdateFullscreenAllowedFromPolicy(
    bool allowed_without_policy) {}

void BrowserView::OnFirstPresentation(
    const viz::FrameTimingDetails& frame_timing_details) {}

#if BUILDFLAG(ENTERPRISE_SCREENSHOT_PROTECTION)
void BrowserView::ApplyScreenshotSettings(bool allow) {}
#endif  // BUILDFLAG(ENTERPRISE_SCREENSHOT_PROTECTION)

BEGIN_METADATA(BrowserView)
ADD_READONLY_PROPERTY_METADATA(gfx::Rect, FindBarBoundingBox)
ADD_READONLY_PROPERTY_METADATA(bool, TabStripVisible)
ADD_READONLY_PROPERTY_METADATA(bool, Incognito)
ADD_READONLY_PROPERTY_METADATA(bool, GuestSession)
ADD_READONLY_PROPERTY_METADATA(bool, RegularOrGuestSession)
ADD_READONLY_PROPERTY_METADATA(bool, SupportsTabStrip)
ADD_READONLY_PROPERTY_METADATA(bool, IsNormalType)
ADD_READONLY_PROPERTY_METADATA(bool, IsWebAppType)
ADD_READONLY_PROPERTY_METADATA(bool, TopControlsSlideBehaviorEnabled)
ADD_READONLY_PROPERTY_METADATA(float, TopControlsSlideBehaviorShownRatio)
END_METADATA

