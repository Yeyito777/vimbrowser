// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_PUBLIC_TAB_FEATURES_H_
#define CHROME_BROWSER_UI_TABS_PUBLIC_TAB_FEATURES_H_

#include <memory>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/weak_ptr.h"
#include "chrome/common/buildflags.h"
#include "ui/base/unowned_user_data/user_data_factory.h"

class AskBeforeHttpDialogController;
class BookmarkPageActionController;
class CollaborationMessagingPageActionController;
class ContextualTasksPageActionController;
class CookieControlsPageActionController;
class FileSystemAccessPageActionController;
class FromGWSNavigationAndKeepAliveRequestObserver;
class IntentPickerViewPageActionController;
class LensOverlayController;
class LensOverlayHomeworkPageActionController;
class LensSearchController;
class Profile;
class PwaInstallPageActionController;
class JsOptimizationsPageActionController;
class RollBackModeBInfoBarController;
class SidePanelRegistry;
class TabUIHelper;
class QwacWebContentsObserver;
class BookmarkBarPreloadPipelineManager;
class NewTabPagePreloadPipelineManager;

namespace back_to_opener {
class BackToOpenerController;
}  // namespace back_to_opener

namespace content {
class WebContents;
}  // namespace content

namespace contextual_tasks {
class ContextualTasksTabVisitTracker;
}  // namespace contextual_tasks

namespace customize_chrome {
class SidePanelController;
}  // namespace customize_chrome

namespace extensions {
class ExtensionSidePanelManager;
}  // namespace extensions

namespace zoom {
class ZoomViewController;
}  // namespace zoom

namespace permissions {
class PermissionIndicatorsTabData;
}  // namespace permissions

namespace tab_groups {
class SavedTabGroupWebContentsListener;
class SavedTabGroupOnCloseHelper;
}  // namespace tab_groups

namespace page_actions {
class PageActionController;
}  // namespace page_actions

namespace tab_groups {
class CollaborationMessagingTabData;
}  // namespace tab_groups

namespace lens {
class TabContextualizationController;
}  // namespace lens

namespace multistep_filter {
class ChromeFilterNavigationObserver;
class FilterUiController;
}  // namespace multistep_filter

namespace tabs {

class ContextHighlightTabFeature;
class InactiveWindowMouseEventController;
class TabAlertController;
class TabCreationMetricsController;
class TabDialogManager;
class TabInterface;

// This class owns the core controllers for features that are scoped to a given
// tab. It can be subclassed by tests to perform dependency injection.
//
// Do not add more public accessors. Instead use the UnownedUserData design
// pattern, see ui/base/unowned_user_data/README.md.
// TODO(crbug.com/481268779): Remove existing public accessors.
class TabFeatures {
 public:
  TabFeatures();
  ~TabFeatures();

  TabFeatures(const TabFeatures&) = delete;
  TabFeatures& operator=(const TabFeatures&) = delete;

  permissions::PermissionIndicatorsTabData* permission_indicators_tab_data() {
    return nullptr;
  }

  customize_chrome::SidePanelController*
  customize_chrome_side_panel_controller() {
    return nullptr;
  }

  // This side-panel registry is tab-scoped. It is different from the browser
  // window scoped SidePanelRegistry.
  SidePanelRegistry* side_panel_registry() {
    return nullptr;
  }

  contextual_tasks::ContextualTasksTabVisitTracker*
  contextual_tasks_tab_visit_tracker() {
    return nullptr;
  }

  extensions::ExtensionSidePanelManager* extension_side_panel_manager() {
    return nullptr;
  }

  tab_groups::SavedTabGroupWebContentsListener*
  saved_tab_group_web_contents_listener() const {
    return nullptr;
  }

  tab_groups::SavedTabGroupOnCloseHelper* saved_tab_group_on_close_helper()
      const {
    return nullptr;
  }

  TabDialogManager* tab_dialog_manager() { return nullptr; }

  page_actions::PageActionController* page_action_controller() {
    return nullptr;
  }

  JsOptimizationsPageActionController*
  js_optimizations_page_action_controller() {
    return nullptr;
  }

  IntentPickerViewPageActionController*
  intent_picker_view_page_action_controller() {
    return nullptr;
  }

  FileSystemAccessPageActionController*
  file_system_access_page_action_controller() {
    return nullptr;
  }

  tab_groups::CollaborationMessagingTabData*
  collaboration_messaging_tab_data() {
    return nullptr;
  }

  zoom::ZoomViewController* zoom_view_controller() {
    return nullptr;
  }

  LensOverlayController* lens_overlay_controller();
  const LensOverlayController* lens_overlay_controller() const;

  lens::TabContextualizationController* tab_contextualization_controller() {
    return nullptr;
  }

  PwaInstallPageActionController* pwa_install_page_action_controller() {
    return nullptr;
  }

  InactiveWindowMouseEventController* inactive_window_mouse_event_controller() {
    return nullptr;
  }

  TabCreationMetricsController* tab_creation_metrics_controller() {
    return nullptr;
  }

  AskBeforeHttpDialogController* ask_before_http_dialog_controller() {
    return nullptr;
  }

  back_to_opener::BackToOpenerController* back_to_opener_controller() {
    return nullptr;
  }

  BookmarkBarPreloadPipelineManager* bookmarkbar_preload_pipeline_manager() {
    return nullptr;
  }

  NewTabPagePreloadPipelineManager* new_tab_page_preload_pipeline_manager() {
    return nullptr;
  }

  // Called exactly once to initialize features.
  void Init(TabInterface& tab, Profile* profile);

  static ui::UserDataFactoryWithOwner<TabInterface>&
  GetUserDataFactoryForTesting();

 private:
  bool initialized_ = false;

  // Returns the factory used to create owned components.
  static ui::UserDataFactoryWithOwner<TabInterface>& GetUserDataFactory();

  // TODO(https://crbug.com/347770670): Delete this code when tab-discarding no
  // longer swizzles WebContents.
  // Called when the tab's WebContents is discarded.
  void WillDiscardContents(tabs::TabInterface* tab,
                           content::WebContents* old_contents,
                           content::WebContents* new_contents);

  // Holds subscriptions for TabInterface callbacks.
  std::vector<base::CallbackListSubscription> tab_subscriptions_;

  // Must be the last member.
  base::WeakPtrFactory<TabFeatures> weak_factory_{this};
};

}  // namespace tabs

#endif  // CHROME_BROWSER_UI_TABS_PUBLIC_TAB_FEATURES_H_
