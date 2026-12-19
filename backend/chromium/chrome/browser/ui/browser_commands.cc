// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/browser_commands.h"

#include <memory>
#include <numeric>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/check_deref.h"
#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/i18n/rtl.h"
#include "base/memory/scoped_refptr.h"
#include "base/metrics/field_trial_params.h"
#include "base/metrics/histogram_functions.h"
#include "base/metrics/histogram_macros.h"
#include "base/metrics/user_metrics.h"
#include "base/strings/escape.h"
#include "base/strings/utf_string_conversions.h"
#include "base/trace_event/trace_event.h"
#include "build/build_config.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/browsing_data/chrome_browsing_data_remover_delegate.h"
#include "chrome/browser/chained_back_navigation_tracker.h"
#include "chrome/browser/contextual_tasks/contextual_tasks_side_panel_coordinator.h"
#include "chrome/browser/devtools/devtools_window.h"
#include "chrome/browser/download/download_prefs.h"
#include "chrome/browser/favicon/favicon_utils.h"
#include "chrome/browser/feedback/show_feedback_page.h"
#include "chrome/browser/lifetime/application_lifetime.h"
#include "chrome/browser/prefs/incognito_mode_prefs.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/reading_list/reading_list_model_factory.h"
#include "chrome/browser/search/search.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_base.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/sessions/session_service_lookup.h"
#include "chrome/browser/sessions/tab_restore_service_factory.h"
#include "chrome/browser/tab_group_sync/tab_group_sync_service_factory.h"
#include "chrome/browser/ui/accelerator_utils.h"
#include "chrome/browser/ui/bookmarks/bookmark_bar_controller.h"
#include "chrome/browser/ui/bookmarks/bookmark_stats.h"
#include "chrome/browser/ui/bookmarks/bookmark_utils.h"
#include "chrome/browser/ui/bookmarks/bookmark_utils_desktop.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/browser_command_controller.h"
#include "chrome/browser/ui/browser_live_tab_context.h"
#include "chrome/browser/ui/browser_navigator.h"
#include "chrome/browser/ui/browser_navigator_params.h"
#include "chrome/browser/ui/browser_tabstrip.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/dialogs/browser_dialogs.h"
#include "chrome/browser/ui/dialogs/outdated_upgrade_bubble.h"
#include "chrome/browser/ui/exclusive_access/exclusive_access_manager.h"
#include "chrome/browser/ui/exclusive_access/fullscreen_controller.h"
#include "chrome/browser/ui/find_bar/find_bar.h"
#include "chrome/browser/ui/find_bar/find_bar_controller.h"
#include "chrome/browser/ui/intent_picker_tab_helper.h"
#include "chrome/browser/ui/lens/lens_search_controller.h"
#include "chrome/browser/ui/location_bar/location_bar.h"
#include "chrome/browser/ui/scoped_tabbed_browser_displayer.h"
#include "chrome/browser/ui/side_panel/side_panel_entry.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_key.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/startup/startup_tab.h"
#include "chrome/browser/ui/status_bubble.h"
#include "chrome/browser/ui/tab_contents/core_tab_helper.h"
#include "chrome/browser/ui/tab_dialogs.h"
#include "chrome/browser/ui/tabs/back_to_opener/back_to_opener_controller.h"
#include "chrome/browser/ui/tabs/features.h"
#include "chrome/browser/ui/tabs/new_tab_grouping_user_data.h"
#include "chrome/browser/ui/tabs/organization/tab_organization_service.h"
#include "chrome/browser/ui/tabs/organization/tab_organization_service_factory.h"
#include "chrome/browser/ui/tabs/organization/tab_organization_session.h"
#include "chrome/browser/ui/tabs/saved_tab_groups/saved_tab_group_utils.h"
#include "chrome/browser/ui/tabs/split_tab_metrics.h"
#include "chrome/browser/ui/tabs/split_tab_util.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_user_gesture_details.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/ui_features.h"
#include "chrome/browser/ui/user_education/browser_user_education_interface.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/waap/initial_webui_window_metrics_manager.h"
#include "chrome/browser/ui/web_applications/app_browser_controller.h"
#include "chrome/browser/ui/web_applications/web_app_launch_utils.h"
#include "chrome/browser/ui/web_applications/web_app_tabbed_utils.h"
#include "chrome/browser/ui/webui/tab_search/tab_search.mojom.h"
#include "chrome/browser/upgrade_detector/upgrade_detector.h"
#include "chrome/browser/web_applications/web_app_constants.h"
#include "chrome/browser/web_applications/web_app_helpers.h"
#include "chrome/browser/web_applications/web_app_provider.h"
#include "chrome/browser/web_applications/web_app_registrar.h"
#include "chrome/common/chrome_features.h"
#include "chrome/common/content_restriction.h"
#include "chrome/common/pref_names.h"
#include "chrome/common/url_constants.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/grit/generated_resources.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/bookmarks/common/bookmark_pref_names.h"
#include "components/browsing_data/content/browsing_data_helper.h"
#include "components/commerce/core/pref_names.h"
#include "components/embedder_support/user_agent_utils.h"
#include "components/favicon/content/content_favicon_driver.h"
#include "components/feature_engagement/public/feature_constants.h"
#include "components/find_in_page/find_tab_helper.h"
#include "components/find_in_page/find_types.h"
#include "components/google/core/common/google_util.h"
#include "components/language_detection/core/constants.h"
#include "components/lens/buildflags.h"
#include "components/lens/lens_features.h"
#include "components/lens/lens_overlay_invocation_source.h"
#include "components/omnibox/browser/omnibox_prefs.h"
#include "components/policy/core/common/policy_pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/reading_list/core/reading_list_entry.h"
#include "components/reading_list/core/reading_list_model.h"
#include "components/reading_list/core/reading_list_pref_names.h"
#include "components/saved_tab_groups/public/tab_group_sync_service.h"
#include "components/services/app_service/public/cpp/app_launch_params.h"
#include "components/services/app_service/public/cpp/app_launch_util.h"
#include "components/sessions/core/live_tab_context.h"
#include "components/sessions/core/tab_restore_service.h"
#include "components/split_tabs/split_tab_visual_data.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/tabs/public/tab_collection.h"
#include "components/tabs/public/tab_group.h"
#include "components/tabs/public/tab_group_tab_collection.h"
#include "components/tabs/public/tab_interface.h"
#include "components/user_education/common/feature_promo/feature_promo_controller.h"
#include "components/web_modal/web_contents_modal_dialog_manager.h"
#include "components/webapps/common/web_app_id.h"
#include "components/zoom/page_zoom.h"
#include "components/zoom/zoom_controller.h"
#include "content/public/browser/browsing_data_remover.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/render_view_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/content_switches.h"
#include "content/public/common/url_constants.h"
#include "content/public/common/url_utils.h"
#include "extensions/buildflags/buildflags.h"
#include "pdf/buildflags.h"
#include "printing/buildflags/buildflags.h"
#include "rlz/buildflags/buildflags.h"
#include "ui/base/clipboard/clipboard_buffer.h"
#include "ui/base/clipboard/scoped_clipboard_writer.h"
#include "ui/base/models/list_selection_model.h"
#include "ui/base/window_open_disposition.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "url/gurl.h"
#include "url/url_constants.h"

#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "chrome/browser/ui/extensions/app_launch_params.h"
#include "chrome/browser/ui/extensions/application_launch.h"
#include "chrome/browser/ui/extensions/settings_api_bubble_helpers.h"
#include "chrome/common/extensions/extension_metrics.h"
#include "chrome/common/extensions/manifest_handlers/app_launch_info.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_system.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#endif

#if BUILDFLAG(ENABLE_PDF)
#include "chrome/browser/pdf/pdf_extension_util.h"
#include "pdf/pdf_features.h"
#endif

#if BUILDFLAG(ENABLE_PRINTING)
#include "chrome/browser/printing/print_view_manager_common.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#if BUILDFLAG(ENABLE_PRINT_PREVIEW)
#include "chrome/browser/printing/print_preview_dialog_controller.h"
#endif  // BUILDFLAG(ENABLE_PRINT_PREVIEW)
#endif  // BUILDFLAG(ENABLE_PRINTING)

#if BUILDFLAG(ENABLE_RLZ)
#include "components/rlz/rlz_tracker.h"  // nogncheck
#endif


#include "chrome/browser/apps/link_capturing/enable_link_capturing_infobar_delegate.h"

#if BUILDFLAG(IS_MAC)
#include "chrome/browser/web_applications/extensions/launch.h"
#endif

#if BUILDFLAG(ENABLE_LENS_DESKTOP_GOOGLE_BRANDED_FEATURES)
#include "chrome/browser/lens/region_search/lens_region_search_controller.h"
#include "chrome/browser/lens/region_search/lens_region_search_helper.h"
#include "components/lens/lens_features.h"
#endif

#include "chrome/browser/ui/toasts/api/toast_id.h"
#include "chrome/browser/ui/toasts/toast_controller.h"
#include "chrome/browser/ui/toasts/toast_features.h"

// vimbrowser: gutted (anonymous-namespace helpers dropped).

using base::UserMetricsAction;
using bookmarks::BookmarkModel;
using content::NavigationController;
using content::NavigationEntry;
using content::OpenURLParams;
using content::Referrer;
using content::WebContents;

namespace chrome {
// vimbrowser: gutted (anonymous-namespace helpers dropped).

bool IsCommandEnabled(Browser* browser, int command) {
  return {};
}

bool SupportsCommand(Browser* browser, int command) {
  return {};
}

bool ExecuteCommand(BrowserWindowInterface* bwi,
                    int command,
                    base::TimeTicks time_stamp) {
  return {};
}

bool ExecuteCommandWithDisposition(Browser* browser,
                                   int command,
                                   WindowOpenDisposition disposition) {
  return {};
}

void UpdateCommandEnabled(Browser* browser, int command, bool enabled) {}

void AddCommandObserver(Browser* browser,
                        int command,
                        CommandObserver* observer) {}

void RemoveCommandObserver(Browser* browser,
                           int command,
                           CommandObserver* observer) {}

int GetContentRestrictions(const BrowserWindowInterface* bwi) {
  return {};
}

void NewEmptyWindow(Profile* profile, bool should_trigger_session_restore) {}

Browser* OpenEmptyWindow(Profile* profile,
                         bool should_trigger_session_restore) {
  return {};
}

void OpenWindowWithRestoredTabs(Profile* profile) {}

void OpenURLOffTheRecord(Profile* profile, const GURL& url) {}


bool CanGoBack(const Browser* browser) {
  return {};
}

bool CanGoBack(content::WebContents* web_contents) {
  return web_contents && web_contents->GetController().CanGoBack();
}

bool ShouldEnableBackButton(const Browser* browser) {
  return {};
}

enum class BackNavigationMenuIPHTrigger : int {
  kUserPerformsManyBackNavigation = 0,
  kUserPerformsChainedBackNavigation,
  kUserPerformsChainedBackNavigationWithBackButton
};

const char kBackNavigationMenuIPHExperimentParamName[] = "x_experiment";

void MaybeShowFeatureBackNavigationMenuPromo(Browser* browser,
                                             WebContents* web_contents) {}

void GoBack(Browser* browser, WindowOpenDisposition disposition) {}

void GoBack(content::WebContents* web_contents) {
  base::RecordAction(UserMetricsAction("Back"));

  if (!web_contents) {
    return;
  }

  // Try regular back navigation first.
  if (web_contents->GetController().CanGoBack()) {
    web_contents->GetController().GoBack();
    Browser* browser = chrome::FindBrowserWithTab(web_contents);
    if (browser) {
      MaybeShowFeatureBackNavigationMenuPromo(browser, web_contents);
    }
    return;
  }
}

bool CanGoForward(const Browser* browser) {
  return {};
}

bool CanGoForward(content::WebContents* web_contents) {
  return web_contents->GetController().CanGoForward();
}

bool ShouldEnableForwardButton(const Browser* browser) {
  return {};
}

void GoForward(Browser* browser, WindowOpenDisposition disposition) {}

void GoForward(content::WebContents* web_contents) {
  base::RecordAction(UserMetricsAction("Forward"));
  if (CanGoForward(web_contents)) {
    web_contents->GetController().GoForward();
  }
}

void NavigateToIndexWithDisposition(Browser* browser,
                                    int index,
                                    WindowOpenDisposition disposition) {}

void Reload(BrowserWindowInterface* browser,
            WindowOpenDisposition disposition) {}

void ReloadBypassingCache(Browser* browser, WindowOpenDisposition disposition) {}

bool CanReload(const Browser* browser) {
  return {};
}

void Home(Browser* browser, WindowOpenDisposition disposition) {}

base::WeakPtr<content::NavigationHandle> OpenCurrentURL(Browser* browser) {
  return {};
}

void Stop(Browser* browser) {}

void NewWindow(BrowserWindowInterface* browser) {}

void NewIncognitoWindow(Profile* profile) {}

void CloseWindow(BrowserWindowInterface* browser) {}

content::WebContents& NewTab(Browser* browser, NewTabTypes context) {
  NOTREACHED();
}

void NewTabToRight(Browser* browser) {}

void CloseTab(BrowserWindowInterface* browser) {}

bool CanZoomIn(content::WebContents* contents) {
  return contents && !contents->IsCrashed() &&
         zoom::ZoomController::FromWebContents(contents)->GetZoomPercent() !=
             contents->GetMaximumZoomPercent();
}

bool CanZoomOut(content::WebContents* contents) {
  return contents && !contents->IsCrashed() &&
         zoom::ZoomController::FromWebContents(contents)->GetZoomPercent() !=
             contents->GetMinimumZoomPercent();
}

bool CanResetZoom(content::WebContents* contents) {
  zoom::ZoomController* zoom_controller =
      zoom::ZoomController::FromWebContents(contents);
  return !zoom_controller->IsAtDefaultZoom() ||
         !zoom_controller->PageScaleFactorIsOne();
}

void SelectNextTab(Browser* browser,
                   TabStripUserGestureDetails gesture_detail) {}

void SelectPreviousTab(Browser* browser,
                       TabStripUserGestureDetails gesture_detail) {}

void MoveTabNext(Browser* browser) {}

void MoveTabPrevious(Browser* browser) {}

void SelectNumberedTab(Browser* browser,
                       int index,
                       TabStripUserGestureDetails gesture_detail) {}

void SelectLastTab(Browser* browser,
                   TabStripUserGestureDetails gesture_detail) {}

void DuplicateTab(Browser* browser) {}

bool CanDuplicateTab(const Browser* browser) {
  return {};
}

bool CanDuplicateKeyboardFocusedTab(const Browser* browser) {
  return {};
}

bool CanMoveActiveTabToNewWindow(Browser* browser) {
  return {};
}

// TODO(crbug.com/435178910) Remove this usage of ListSelectionModel.
void MoveActiveTabToNewWindow(Browser* browser) {}

bool CanMoveTabsToNewWindow(Browser* browser,
                            const std::vector<int>& tab_indices) {
  return {};
}

void MoveGroupToNewWindow(Browser* browser, tab_groups::TabGroupId group) {}

void MoveTabsToNewWindow(Browser* browser,
                         const std::vector<int>& tab_indices) {}

bool CanCloseTabsToRight(const Browser* browser) {
  return {};
}

bool CanCloseOtherTabs(const Browser* browser) {
  return {};
}

WebContents* DuplicateTabAt(Browser* browser, int index) {
  return {};
}

void DuplicateSplit(Browser* browser, split_tabs::SplitTabId split) {}

bool CanDuplicateTabAt(const Browser* browser, int index) {
  return {};
}

void MoveTabsToExistingWindow(Browser* source,
                              Browser* target,
                              const std::vector<int>& tab_indices) {}

void MoveGroupToExistingWindow(Browser* source,
                               Browser* target,
                               tab_groups::TabGroupId group) {}

void PinTab(Browser* browser) {}

void GroupTab(Browser* browser) {}

void NewSplitTab(BrowserWindowInterface* browser,
                 split_tabs::SplitTabCreatedSource source) {}

void AddNewTabToGroup(Browser* browser) {}

void CreateNewTabGroup(Browser* browser) {}

void CloseTabGroup(Browser* browser) {}

void FocusNextTabGroup(Browser* browser) {}

void FocusPreviousTabGroup(Browser* browser) {}

bool GroupAllUngroupedTabs(Browser* browser) {
  return {};
}

void AddNewTabToRecentGroup(Browser* browser) {}

void UnfocusTabGroup(Browser* browser) {}

void MuteSite(Browser* browser) {}

void MuteSiteForKeyboardFocusedTab(Browser* browser) {}

void PinKeyboardFocusedTab(Browser* browser) {}

void GroupKeyboardFocusedTab(Browser* browser) {}

void DuplicateKeyboardFocusedTab(Browser* browser) {}

bool HasKeyboardFocusedTab(const Browser* browser) {
  return {};
}

void ConvertPopupToTabbedBrowser(Browser* browser) {}

void CloseTabsToRight(Browser* browser) {}

void CloseOtherTabs(Browser* browser) {}

void Exit() {
  base::RecordAction(UserMetricsAction("Exit"));
  chrome::AttemptUserExit();
}

void BookmarkCurrentTab(Browser* browser) {}

void BookmarkCurrentTabInFolder(Browser* browser,
                                BookmarkModel* model,
                                int64_t folder_id) {}

bool CanBookmarkCurrentTab(const Browser* browser) {
  return {};
}

void BookmarkAllTabs(Browser* browser) {}

bool CanBookmarkAllTabs(const Browser* browser) {
  return {};
}

bool CanMoveActiveTabToReadLater(Browser* browser) {
  return {};
}

void MoveCurrentTabToReadLater(Browser* browser) {}

void MoveTabsToReadLater(Browser* browser,
                         std::vector<content::WebContents*> web_contentses) {}

bool MarkCurrentTabAsReadInReadLater(Browser* browser) {
  return {};
}

bool IsCurrentTabUnreadInReadLater(Browser* browser) {
  return {};
}

// vimbrowser: autofill and payments are removed.
void ShowOffersAndRewardsForPage(BrowserWindowInterface* bwi) {}

void SaveCreditCard(Browser* browser) {}

void SaveIban(Browser* browser) {}

void ShowMandatoryReauthOptInPrompt(Browser* browser) {}

void SaveAutofillAddress(Browser* browser) {}

void ShowFilledCardInformationBubble(Browser* browser) {}

void ShowVirtualCardEnrollBubble(Browser* browser) {}

void StartTabOrganizationRequest(Browser* browser) {}

// vimbrowser: the password manager is removed.
void ManagePasswordsForPage(BrowserWindowInterface* bwi) {}

// vimbrowser: send-tab-to-self, the QR code generator, the sharing hub and
// its screenshot tool are not built.
bool CanSendTabToSelf(BrowserWindowInterface* bwi) {
  return {};
}

bool CanGenerateQrCode(const Browser* browser) {
  return {};
}

void SavePage(Browser* browser) {}

bool CanSavePage(const Browser* browser) {
  return {};
}

void Print(BrowserWindowInterface* bwi) {}

bool CanPrint(BrowserWindowInterface* bwi) {
  return {};
}

#if BUILDFLAG(ENABLE_PRINTING)
void BasicPrint(Browser* browser) {}

bool CanBasicPrint(Browser* browser) {
  return {};
}
#endif  // BUILDFLAG(ENABLE_PRINTING)

bool CanRouteMedia(BrowserWindowInterface* bwi) {
  return {};
}

void Find(Browser* browser) {}

void FindNext(Browser* browser) {}

void FindPrevious(Browser* browser) {}

void FindInPage(Browser* browser, bool find_next, bool forward_direction) {}

void ShowTabSearch(BrowserWindowInterface* bwi) {}

void CloseTabSearch(Browser* browser) {}

void ToggleContextualTasksSidePanel(BrowserWindowInterface* browser) {}

void ToggleVerticalTabs(Browser* browser) {}

bool CanCloseFind(Browser* browser) {
  return {};
}

void CloseFind(Browser* browser) {}

void Zoom(Browser* browser, content::PageZoom zoom) {}

void FocusToolbar(Browser* browser) {}

void FocusLocationBar(Browser* browser) {}

void FocusSearch(Browser* browser) {}

void FocusAppMenu(Browser* browser) {}

void FocusBookmarksToolbar(Browser* browser) {}

void FocusInactivePopupForAccessibility(Browser* browser) {}

void FocusNextPane(Browser* browser) {}

void FocusPreviousPane(Browser* browser) {}

void FocusWebContentsPane(Browser* browser) {}

void ToggleDevToolsWindow(BrowserWindowInterface* bwi,
                          DevToolsToggleAction action,
                          DevToolsOpenedByAction opened_by) {}

bool CanOpenTaskManager() {
  return {};
}

void OpenTaskManager(BrowserWindowInterface* bwi,
                     task_manager::StartAction start_action) {}

void OpenFeedbackDialog(BrowserWindowInterface* bwi,
                        feedback::FeedbackSource source,
                        const std::string& description_template,
                        const std::string& category_tag) {}

void ToggleBookmarkBar(Browser* browser) {}

void ToggleShowFullURLs(Browser* browser) {}

void ToggleShowGoogleLensShortcut(Browser* browser) {}

void ToggleShowAiModeOmniboxButton(Browser* browser) {}

void ToggleShowSearchTools(Browser* browser) {}

void ShowAppMenu(Browser* browser) {}

void ShowAvatarMenu(Browser* browser) {}

// TODO(crbug.com/345770406): Rename the function name.
// We removed the extra confirmation step in the Chrome update flow. After the
// full rollout of the code, this name will be misleading. We will clean up the
// code and its related source enums.
void OpenUpdateChromeDialog(Browser* browser) {}

bool CanRequestTabletSite(WebContents* current_tab) {
  return {};
}

bool IsRequestingTabletSite(Browser* browser) {
  return {};
}

void ToggleRequestTabletSite(Browser* browser) {}

void SetAndroidOsForTabletSite(content::WebContents* current_tab) {}

void ToggleFullscreenMode(BrowserWindowInterface* browser,
                          bool user_initiated) {}

void ClearCache(Browser* browser) {}

bool IsDebuggerAttachedToCurrentTab(Browser* browser) {
  return {};
}

void CopyURL(BrowserWindowInterface* bwi, content::WebContents* web_contents) {}

bool CanCopyUrl(BrowserWindowInterface* bwi) {
  return {};
}

bool IsWebAppOrCustomTab(const BrowserWindowInterface* bwi) {
  return {};
}

Browser* OpenInChrome(Browser* hosted_app_browser) {
  return {};
}

bool CanViewSource(const Browser* browser) {
  return {};
}

bool CanToggleCaretBrowsing(Browser* browser) {
  return {};
}

void ToggleCaretBrowsing(Browser* browser) {}

void PromptToNameWindow(Browser* browser) {}


#if !defined(TOOLKIT_VIEWS)
std::optional<int> GetKeyboardFocusedTabIndex(const Browser* browser) {
  return {};
}
#endif

void ShowIncognitoClearBrowsingDataDialog(BrowserWindowInterface* bwi) {}

void ShowIncognitoHistoryDisclaimerDialog(Browser* browser) {}

bool ShouldInterceptChromeURLNavigationInIncognito(Browser* browser,
                                                   const GURL& url) {
  return {};
}

void ProcessInterceptedChromeURLNavigationInIncognito(Browser* browser,
                                                      const GURL& url) {}

void ExecLensOverlay(Browser* browser) {}

void ExecLensRegionSearch(Browser* browser) {}

}  // namespace chrome

