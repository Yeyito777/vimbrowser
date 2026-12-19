// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_BROWSER_WINDOW_PUBLIC_BROWSER_WINDOW_FEATURES_H_
#define CHROME_BROWSER_UI_BROWSER_WINDOW_PUBLIC_BROWSER_WINDOW_FEATURES_H_

#include <memory>

#include "base/memory/raw_ptr.h"
#include "chrome/common/buildflags.h"
#include "extensions/buildflags/buildflags.h"
#include "ui/base/unowned_user_data/user_data_factory.h"

class ContextHighlightWindowFeature;

class BookmarkBarController;
class BookmarksSidePanelCoordinator;
class BreadcrumbManagerBrowserAgent;
class Browser;
class BrowserActions;
class BrowserContentSettingBubbleModelDelegate;
class BrowserElements;
class BrowserLiveTabContext;
class BrowserLocationBarModelDelegate;
class BrowserUserEducationInterface;
class BrowserView;
class BrowserWindowInterface;
class CallToActionLock;
class ChromeLabsCoordinator;
class ColorProviderBrowserHelper;
class LocationBar;
class CommentsSidePanelCoordinator;
class ContentsBorderController;
class ContextualTasksEphemeralButtonController;
class ContextualTasksCloseButtonController;
class CookieControlsBubbleCoordinator;
class DesktopBrowserWindowCapabilities;
class DevtoolsUIController;
class EmbedderBrowserWindowFeatures;
class ExtensionInstalledWatcher;
class ExtensionKeybindingRegistryViews;
class ExclusiveAccessManager;
class FindBarController;
class FindBarOwner;
class FullscreenControlHost;
class HistorySidePanelCoordinator;
class IncognitoClearBrowsingDataDialogCoordinator;
class ImmersiveModeController;
class InitialWebUIManager;
class InitialWebUIWindowMetricsManager;
class LocationBarModel;
class PinnedToolbarActionsController;
class ProfileMenuCoordinator;
class ProjectsPanelStateController;
class ReadingListSidePanelCoordinator;
class RecentActivityBubbleCoordinator;
class BrowserSelectFileDialogController;
class ScrimViewController;
class SearchboxContextData;
class SidePanelCoordinator;
class SidePanelRegistry;
class SidePanelUI;
class SigninViewController;
class SplitViewIphController;
class TabMenuModelDelegate;
class TabSearchToolbarButtonController;
class TabListBridge;
class TabStripModel;
class TabStripServiceFeature;
class ToastController;
class ToastService;
class UpgradeNotificationController;
class VerticalTabIphController;
class WebUIBrowserExclusiveAccessContext;
class WebUIBrowserSidePanelUI;
class ZoomBubbleCoordinator;

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC)
namespace pdf::infobar {
class PdfInfoBarController;
}  // namespace pdf::infobar
#endif

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
class ProfileCustomizationBubbleSyncController;
namespace session_restore_infobar {
class SessionRestoreInfobarController;
}
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)

class DownloadToolbarUIController;

#if defined(USE_AURA)
class OverscrollPrefManager;
#endif  // defined(USE_AURA)

#if BUILDFLAG(ENABLE_EXTENSIONS) && (BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC))
class DefaultSearchExtensionControlledController;
#endif

namespace extensions {
class BrowserExtensionWindowController;
#if BUILDFLAG(ENABLE_EXTENSIONS)
class ExtensionBrowserWindowHelper;
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)
class ExtensionSidePanelManager;
class Mv2DisabledDialogController;
}  // namespace extensions

namespace tabs {
class VerticalTabStripStateController;
}  // namespace tabs

namespace chrome {
class BrowserCommandController;
}  // namespace chrome

namespace content {
class WebContents;
}
namespace contextual_tasks {
class ActiveTaskContextProvider;
class ContextualTasksSidePanelCoordinator;
class EntryPointEligibilityManager;
}  // namespace contextual_tasks

namespace tab_groups {
class DeletionDialogController;
}  // namespace tab_groups

namespace lens {
class LensOverlayEntryPointController;
class LensRegionSearchController;
}  // namespace lens

namespace tab_groups {
class SessionServiceTabGroupSyncObserver;
class SharedTabGroupFeedbackController;
class MostRecentSharedTabUpdateStore;
}  // namespace tab_groups

namespace split_tabs {
class SplitTabHighlightController;
}  // namespace split_tabs

namespace ui {
class AcceleratorProvider;
}  // namespace ui

namespace web_app {
class AppBrowserController;
}  // namespace web_app

namespace omnibox {
class AiModePageActionController;
class OmniboxPopupCloser;
}  // namespace omnibox

// This class owns the core controllers for features that are scoped to a given
// browser window on desktop.
//
// To inject alternative versions of features or mocks for testing, make your
// feature compatible with `UnownedUserDataHost` and then use
// `GetUserDataFactoryForTesting()` to inject your test-specific feature
// object(s).
//
// Do not add more public accessors. Instead use the UnownedUserData design
// pattern, see ui/base/unowned_user_data/README.md.
// TODO(crbug.com/481268779a): Remove existing public accessors.
class BrowserWindowFeatures {
 public:
  BrowserWindowFeatures();
  ~BrowserWindowFeatures();

  static bool IsNormalBrowser(const Browser* browser);

  BrowserWindowFeatures(const BrowserWindowFeatures&) = delete;
  BrowserWindowFeatures& operator=(const BrowserWindowFeatures&) = delete;

  // Called exactly once to initialize features. This is called prior to
  // instantiating BrowserView, to allow the view hierarchy to depend on state
  // in this class.
  void Init(BrowserWindowInterface* browser);

  // Called exactly once to initialize features that depend on the window object
  // being created.
  void InitPostWindowConstruction(Browser* browser);

  // Called exactly once to initialize features that depend on the view
  // hierarchy in BrowserView.
  void InitPostBrowserViewConstruction(BrowserView* browser_view);

  // Initialize features that depend on the tab model object being created. May
  // be called multiple times (on TabModel ceation via Navigate). With CEF this
  // will be called after BrowserView construction.
  void InitPostTabModelConstruction(BrowserWindowInterface* browser);

  // Called when a WebContents is created as part of TabModel ceation via
  // Navigate.
  void OnWebContentsCreated(BrowserWindowInterface* browser,
                            content::WebContents* target_contents);

  // Called exactly once to tear down state that depends on the window object.
  void TearDownPreBrowserWindowDestruction();

  BrowserActions* browser_actions() { return nullptr; }

  chrome::BrowserCommandController* browser_command_controller() const {
    return nullptr;
  }

  extensions::Mv2DisabledDialogController*
  mv2_disabled_dialog_controller_for_testing() {
    return nullptr;
  }

  ChromeLabsCoordinator* chrome_labs_coordinator() {
    return nullptr;
  }

  ImmersiveModeController* immersive_mode_controller() {
    return nullptr;
  }

  HistorySidePanelCoordinator* history_side_panel_coordinator() {
    return nullptr;
  }

  BookmarksSidePanelCoordinator* bookmarks_side_panel_coordinator() {
    return nullptr;
  }

  CommentsSidePanelCoordinator* comments_side_panel_coordinator() {
    return nullptr;
  }

  ExtensionInstalledWatcher* extension_installed_watcher() {
    return nullptr;
  }

  PinnedToolbarActionsController* pinned_toolbar_actions_controller() {
    return nullptr;
  }

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC)
  pdf::infobar::PdfInfoBarController* pdf_infobar_controller() {
    return nullptr;
  }
#endif

  // TODO(crbug.com/346158959): For historical reasons, side_panel_ui is an
  // abstract base class that contains some, but not all of the public interface
  // of SidePanelCoordinator. One of the accessors side_panel_ui() or
  // side_panel_coordinator() should be removed. For consistency with the rest
  // of this class, we use lowercase_with_underscores even though the
  // implementation is not inlined.
  SidePanelUI* side_panel_ui();

  lens::LensOverlayEntryPointController* lens_overlay_entry_point_controller() {
    return nullptr;
  }

  lens::LensRegionSearchController* lens_region_search_controller() {
    return nullptr;
  }

  TabStripModel* tab_strip_model() { return tab_strip_model_; }

  // Returns a pointer to the ToastController for the browser window. This can
  // return nullptr for non-normal browser windows because toasts are not
  // supported for those cases.
  ToastController* toast_controller();

  // Returns a pointer to the ToastService for the browser window. This can
  // return nullptr for non-normal browser windows because toasts are not
  // supported for those cases.
  ToastService* toast_service() { return nullptr; }

  extensions::ExtensionSidePanelManager* extension_side_panel_manager() {
    return nullptr;
  }

  ExtensionKeybindingRegistryViews* extension_keybinding_registry() {
    return nullptr;
  }

  DownloadToolbarUIController* download_toolbar_ui_controller() {
    return nullptr;
  }

  tab_groups::MostRecentSharedTabUpdateStore*
  most_recent_shared_tab_update_store() {
    return nullptr;
  }

  tab_groups::SharedTabGroupFeedbackController*
  shared_tab_group_feedback_controller() {
    return nullptr;
  }

  TabSearchToolbarButtonController* tab_search_toolbar_button_controller() {
    return nullptr;
  }

  TabMenuModelDelegate* tab_menu_model_delegate() {
    return nullptr;
  }

  tab_groups::DeletionDialogController* tab_group_deletion_dialog_controller() {
    return nullptr;
  }

  SigninViewController* signin_view_controller() {
    return nullptr;
  }

  // Only fetch the tab_strip_service to register a pending receiver.
  TabStripServiceFeature* tab_strip_service_feature() {
    return nullptr;
  }

  LocationBarModel* location_bar_model() { return nullptr; }
  const LocationBarModel* location_bar_model() const { return nullptr; }

  // Returns the LocationBar for this browser window. Currently delegates to
  // BrowserWindow::GetLocationBar() via downcast, but should eventually become
  // an owned member of BrowserWindowFeatures.
  LocationBar* location_bar();
  const LocationBar* location_bar() const;

  ReadingListSidePanelCoordinator* reading_list_side_panel_coordinator() {
    return nullptr;
  }

  DevtoolsUIController* devtools_ui_controller() {
    return nullptr;
  }

  split_tabs::SplitTabHighlightController* split_tab_highlight_controller() {
    return nullptr;
  }

  ContentsBorderController* contents_border_controller() {
    return nullptr;
  }

  ProfileMenuCoordinator* profile_menu_coordinator() {
    return nullptr;
  }

  IncognitoClearBrowsingDataDialogCoordinator*
  incognito_clear_browsing_data_dialog_coordinator() {
    return nullptr;
  }

#if defined(USE_AURA)
  OverscrollPrefManager* overscroll_pref_manager() {
    return nullptr;
  }
#endif  // defined(USE_AURA)

  BrowserSelectFileDialogController* browser_select_file_dialog_controller() {
    return nullptr;
  }

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
  ProfileCustomizationBubbleSyncController*
  profile_customization_bubble_sync_controller() {
    return nullptr;
  }

#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)

  // Get the FindBarController for this browser window, creating it if it does
  // not yet exist.
  FindBarController* GetFindBarController();

  // Returns true if a FindBarController exists for this browser window.
  bool HasFindBarController() const;

  WebUIBrowserExclusiveAccessContext* webui_browser_exclusive_access_context() {
    return nullptr;
  }

  ExclusiveAccessManager* exclusive_access_manager() {
    return nullptr;
  }

  FullscreenControlHost* fullscreen_control_host() {
    return nullptr;
  }

  UpgradeNotificationController* upgrade_notification_controller() {
    return nullptr;
  }

  BrowserContentSettingBubbleModelDelegate*
  content_setting_bubble_model_delegate() {
    return nullptr;
  }

  BrowserLiveTabContext* live_tab_context() { return nullptr; }

  ui::AcceleratorProvider* accelerator_provider() {
    return accelerator_provider_;
  }

  FindBarOwner* find_bar_owner() { return nullptr; }

  SearchboxContextData* searchbox_context_data() {
    return nullptr;
  }

  omnibox::OmniboxPopupCloser* omnibox_popup_closer() {
    return nullptr;
  }

  static ui::UserDataFactoryWithOwner<BrowserWindowInterface>&
  GetUserDataFactoryForTesting();

 private:
  static ui::UserDataFactoryWithOwner<BrowserWindowInterface>&
  GetUserDataFactory();

  // vimbrowser: the per-window feature controllers are gone (Chrome windows
  // are never created); their accessors above return null.

  raw_ptr<TabStripModel> tab_strip_model_;

  // TODO(crbug.com/423956131): Remove this.
  raw_ptr<BrowserWindowInterface> browser_ = nullptr;

  // TODO(webium): Current both BrowserView and WebUIBrowserWindow implement
  // AcceleratorProvider. Consider eliminating this inheritance and composing
  // this functionality into its own class.
  raw_ptr<ui::AcceleratorProvider> accelerator_provider_;
};

#endif  // CHROME_BROWSER_UI_BROWSER_WINDOW_PUBLIC_BROWSER_WINDOW_FEATURES_H_
