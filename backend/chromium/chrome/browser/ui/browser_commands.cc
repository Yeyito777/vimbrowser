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

#include "base/metrics/user_metrics.h"
#include "chrome/browser/lifetime/application_lifetime.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "components/lens/buildflags.h"
#include "pdf/buildflags.h"
#include "rlz/buildflags/buildflags.h"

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



#if BUILDFLAG(IS_MAC)
#include "chrome/browser/web_applications/extensions/launch.h"
#endif

#if BUILDFLAG(ENABLE_LENS_DESKTOP_GOOGLE_BRANDED_FEATURES)
#include "chrome/browser/lens/region_search/lens_region_search_controller.h"
#include "chrome/browser/lens/region_search/lens_region_search_helper.h"
#include "components/lens/lens_features.h"
#endif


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

