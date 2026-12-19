// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: Lens, contextual search and contextual tasks (the AI-mode
// composebox cluster) are not built. These stubs keep the code that still
// names them linking; nothing creates their controllers or services.

#include "chrome/browser/contextual_tasks/contextual_tasks_side_panel_coordinator.h"  // nogncheck
#include "chrome/browser/contextual_tasks/entry_point_eligibility_manager.h"  // nogncheck
#include "chrome/browser/ui/lens/lens_search_controller.h"
#include "chrome/browser/ui/views/contextual_tasks/contextual_tasks_button.h"  // nogncheck
#include "chrome/browser/ui/views/contextual_tasks/contextual_tasks_close_button_controller.h"  // nogncheck
#include "chrome/browser/ui/views/contextual_tasks/contextual_tasks_ephemeral_button_controller.h"  // nogncheck
#include "chrome/browser/ui/views/contextual_tasks/contextual_tasks_page_action_controller.h"  // nogncheck
#include "components/contextual_search/contextual_search_context_controller.h"
#include "ui/base/interaction/element_identifier.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"
#include "chrome/browser/contextual_search/contextual_search_service_factory.h"
#include "chrome/browser/contextual_tasks/contextual_tasks_navigation_throttle.h"  // nogncheck
#include "chrome/browser/contextual_tasks/contextual_tasks_panel_controller.h"  // nogncheck
#include "chrome/browser/contextual_tasks/contextual_tasks_service_factory.h"  // nogncheck
#include "chrome/browser/contextual_tasks/contextual_tasks_ui.h"  // nogncheck
#include "chrome/browser/contextual_tasks/contextual_tasks_ui_service_factory.h"  // nogncheck
#include "chrome/browser/contextual_tasks/contextual_tasks_url_loader_factory_interceptor.h"  // nogncheck
#include "chrome/browser/contextual_tasks/contextual_tasks_utils.h"  // nogncheck
#include "chrome/browser/contextual_tasks/entry_point_eligibility_manager.h"  // nogncheck
#include "chrome/browser/ui/lens/lens_overlay_entry_point_controller.h"
#include "chrome/browser/ui/lens/lens_overlay_side_panel_navigation_throttle.h"
#include "chrome/browser/ui/lens/lens_overlay_untrusted_ui.h"
#include "chrome/browser/ui/lens/lens_search_controller.h"
#include "chrome/browser/ui/lens/lens_searchbox_controller.h"
#include "chrome/browser/ui/lens/lens_side_panel_untrusted_ui.h"
#include "components/contextual_search/contextual_search_service.h"
#include "components/contextual_search/contextual_search_session_handle.h"

contextual_tasks::ContextualTasksUIInterface* contextual_tasks::GetWebUiInterface(content::WebContents* web_contents) { return nullptr; }
void contextual_tasks::MaybeInterceptURLLoaderFactory(content::RenderFrameHost* frame, network::URLLoaderFactoryBuilder& factory_builder) {}
base::RefCountedMemory* ContextualTasksUI::GetFaviconResourceBytes(ui::ResourceScaleFactor scale_factor) { return nullptr; }
void LensSearchController::Initialize(variations::VariationsClient* variations_client, signin::IdentityManager* identity_manager, PrefService* pref_service, syncer::SyncService* sync_service, ThemeService* theme_service) {}
tabs::TabInterface* LensSearchController::GetTabInterface() { return nullptr; }
LensSearchController* LensSearchController::FromTabWebContents(content::WebContents* tab_web_contents) { return nullptr; }
LensSearchController* LensSearchController::FromWebUIWebContents(content::WebContents* webui_web_contents) { return nullptr; }
void LensSearchController::IssueTextSearchRequest(lens::LensOverlayInvocationSource invocation_source, std::string query_text, std::map<std::string, std::string> additional_query_parameters, AutocompleteMatchType::Type match_type, bool is_zero_prefix_suggestion, bool suppress_contextualization) {}
lens::LensSearchboxController* LensSearchController::lens_searchbox_controller() { return nullptr; }
void LensSearchController::IssueContextualSearchRequest(lens::LensOverlayInvocationSource invocation_source, const GURL& destination_url, AutocompleteMatchType::Type match_type, bool is_zero_prefix_suggestion) {}
void LensSearchController::OpenLensOverlayWithPendingRegionFromBounds(lens::LensOverlayInvocationSource invocation_source, const gfx::Rect& tab_bounds, const gfx::Rect& view_bounds, const gfx::Rect& region_bounds, const SkBitmap& region_bitmap) {}
ContextualSearchServiceFactory* ContextualSearchServiceFactory::GetInstance() { return nullptr; }
contextual_search::ContextualSearchService* ContextualSearchServiceFactory::GetForProfile(Profile* profile) { return nullptr; }

namespace contextual_search {

std::unique_ptr<ContextualSearchSessionHandle> ContextualSearchService::GetSession(const SessionId& session_id, std::optional<lens::LensOverlayInvocationSource> invocation_source) { return {}; }
void ContextualSearchService::RegisterProfilePrefs(PrefRegistrySimple* registry) {}
bool ContextualSearchService::IsContextSharingEnabled(const PrefService* prefs) { return false; }
void ContextualSearchSessionHandle::ClearFiles() {}
bool ContextualSearchSessionHandle::DeleteFile(const base::UnguessableToken& file_token) { return false; }
void ContextualSearchSessionHandle::NotifySessionAbandoned() {}
void ContextualSearchSessionHandle::ClearSubmittedContextTokens() {}
void ContextualSearchSessionHandle::set_submitted_context_tokens(const std::vector<base::UnguessableToken>& tokens) {}
bool ContextualSearchSessionHandle::CheckSearchContentSharingSettings(const PrefService* prefs) { return false; }
bool ContextualSearchSessionHandle::IsTabInContext(SessionID session_id) const { return false; }
ContextualSearchMetricsRecorder* ContextualSearchSessionHandle::GetMetricsRecorder() const { return nullptr; }
std::vector<base::UnguessableToken> ContextualSearchSessionHandle::GetUploadedContextTokens() const { return {}; }
std::vector<base::UnguessableToken> ContextualSearchSessionHandle::GetSubmittedContextTokens() const { return {}; }

}  // namespace contextual_search

namespace contextual_tasks {

bool EntryPointEligibilityManager::AreEntryPointsEligible() { return false; }
EntryPointEligibilityManager* EntryPointEligibilityManager::From(BrowserWindowInterface* browser_window_interface) { return nullptr; }
ContextualTasksServiceFactory* ContextualTasksServiceFactory::GetInstance() { return nullptr; }
ContextualTasksService* ContextualTasksServiceFactory::GetForProfile(Profile* profile) { return nullptr; }
ContextualTasksPanelController* ContextualTasksPanelController::From(BrowserWindowInterface* browser) { return nullptr; }
ContextualTasksUiServiceFactory* ContextualTasksUiServiceFactory::GetInstance() { return nullptr; }
ContextualTasksUiService* ContextualTasksUiServiceFactory::GetForBrowserContext(content::BrowserContext* context) { return nullptr; }
void ContextualTasksNavigationThrottle::MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry) {}

}  // namespace contextual_tasks

namespace lens {

base::CallbackListSubscription LensSearchboxController::GetLensSuggestInputsWhenReady(::LensOverlaySuggestInputsCallback callback) { return {}; }
void LensOverlayEntryPointController::Initialize(BrowserWindowInterface* browser_window_interface, CommandUpdater* command_updater, views::View* location_bar) {}
void LensOverlayEntryPointController::InvokeAction(tabs::TabInterface* active_tab, const actions::ActionInvocationContext& context) {}
void LensOverlaySidePanelNavigationThrottle::MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry, ThemeService* theme_service) {}
bool LensOverlayEntryPointController::AreVisible() const { return false; }
bool LensOverlayEntryPointController::IsUrlEduEligible(const GURL& url) const { return false; }
bool LensOverlayEntryPointController::IsEnabled() const { return false; }

}  // namespace lens

DEFINE_USER_DATA(LensSearchController);
DEFINE_USER_DATA(ContextualTasksPageActionController);
DEFINE_USER_DATA(ContextualTasksCloseButtonController);
DEFINE_USER_DATA(ContextualTasksEphemeralButtonController);
DEFINE_CLASS_ELEMENT_IDENTIFIER_VALUE(ContextualTasksButton,
                                      kContextualTasksToolbarButton);

namespace contextual_tasks {
DEFINE_USER_DATA(EntryPointEligibilityManager);
DEFINE_USER_DATA(ContextualTasksSidePanelCoordinator);
}  // namespace contextual_tasks

namespace contextual_search {
ContextualSearchContextController::CreateSearchUrlRequestInfo::
    CreateSearchUrlRequestInfo() = default;
}  // namespace contextual_search

#include "chrome/browser/ui/lens/lens_url_matcher.h"

namespace lens {
LensOverlayEntryPointController::LensOverlayEntryPointController() = default;
LensOverlayEntryPointController::~LensOverlayEntryPointController() = default;
void LensOverlayEntryPointController::OnFullscreenStateChanged() {}
void LensOverlayEntryPointController::OnTemplateURLServiceChanged() {}
void LensOverlayEntryPointController::OnTemplateURLServiceShuttingDown() {}
void LensOverlayEntryPointController::OnDidChangeFocus(views::View* before,
                                                       views::View* now) {}
void LensOverlayEntryPointController::OnViewAddedToWidget(views::View* view) {}
void LensOverlayEntryPointController::OnViewRemovedFromWidget(
    views::View* view) {}
LensUrlMatcher::~LensUrlMatcher() = default;
}  // namespace lens
