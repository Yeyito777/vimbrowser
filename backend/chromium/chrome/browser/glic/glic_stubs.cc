// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: Gemini in Chrome (glic) and the actor agent are not built. These
// stubs keep the code that still names them linking; nothing creates the
// glic/actor services, so they are never reached with real objects.

#include "chrome/browser/glic/browser_ui/tab_underline_view_controller.h"  // nogncheck
#include "chrome/browser/glic/browser_ui/context_sharing_border_view_controller.h"  // nogncheck
#include "chrome/browser/glic/selection/selection_overlay_controller.h"  // nogncheck
#include "chrome/browser/actor/ui/actor_ui_tab_controller.h"  // nogncheck
#include "chrome/browser/actor/actor_keyed_service.h"
#include "chrome/browser/actor/actor_keyed_service_factory.h"
#include "chrome/browser/actor/actor_navigation_throttle.h"
#include "chrome/browser/actor/actor_script_tool_receiver.h"  // nogncheck
#include "chrome/browser/actor/actor_task.h"
#include "chrome/browser/actor/aggregated_journal.h"
#include "chrome/browser/actor/aggregated_journal_file_serializer.h"
#include "chrome/browser/actor/execution_engine.h"
#include "chrome/browser/actor/safety_list_manager.h"  // nogncheck
#include "chrome/browser/actor/ui/actor_ui_tab_controller_interface.h"
#include "chrome/browser/actor/ui/actor_ui_window_controller.h"
#include "chrome/browser/actor/ui/task_list_bubble/actor_task_list_bubble_controller.h"  // nogncheck
#include "chrome/browser/background/glic/glic_background_mode_manager.h"
#include "chrome/browser/glic/actor/glic_actor_policy_checker.h"
#include "chrome/browser/glic/browser_ui/context_sharing_border_view.h"  // nogncheck
#include "chrome/browser/glic/browser_ui/glic_button_controller.h"
#include "chrome/browser/glic/browser_ui/glic_iph_controller.h"
#include "chrome/browser/glic/browser_ui/glic_tab_indicator_helper.h"
#include "chrome/browser/glic/browser_ui/glic_vector_icon_manager.h"
#include "chrome/browser/glic/browser_ui/tab_underline_view.h"  // nogncheck
#include "chrome/browser/glic/glic_navigation_throttle.h"
#include "chrome/browser/glic/glic_profile_manager.h"
#include "chrome/browser/glic/host/glic_synthetic_trial_manager.h"
#include "chrome/browser/glic/host/host.h"
#include "chrome/browser/glic/host/guest_util.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"
#include "chrome/browser/glic/public/context/glic_sharing_manager.h"
#include "chrome/browser/glic/public/glic_enabling.h"
#include "chrome/browser/glic/public/glic_keyed_service.h"
#include "chrome/browser/glic/public/glic_keyed_service_factory.h"
#include "chrome/browser/glic/selection/selection_overlay_untrusted_ui.h"

void ActorUiWindowController::OnOmniboxPopupStateChanged(bool is_open) {}
ActorUiWindowController* ActorUiWindowController::From(BrowserWindowInterface* browser_window_interface) { return nullptr; }
void ActorUiWindowController::TearDown() {}
void ActorTaskListBubbleController::ShowBubble(views::View* anchor_view) {}
base::CallbackListSubscription ActorTaskListBubbleController::RegisterBubbleShownCallback(base::RepeatingClosure callback) { return {}; }
base::CallbackListSubscription ActorTaskListBubbleController::RegisterBubbleDestroyedCallback(base::RepeatingClosure callback) { return {}; }
ActorTaskListBubbleController* ActorTaskListBubbleController::From(BrowserWindowInterface* window) { return nullptr; }


DEFINE_USER_DATA(ActorUiWindowController);
DEFINE_USER_DATA(ActorTaskListBubbleController);

namespace actor {

namespace ui {
DEFINE_USER_DATA(ActorUiTabController);
}  // namespace ui

ExecutionEngine& ActorTask::GetExecutionEngine() const {
  NOTREACHED();
}

void ExecutionEngine::UserTakeover(mojom::ActionResultCode takeover_response_code, base::OnceCallback<void(bool)> callback) {}
ui::ActorUiStateManagerInterface* ActorKeyedService::GetActorUiStateManager() { return nullptr; }
base::CallbackListSubscription ActorKeyedService::AddTaskStateChangedCallback(TaskStateChangedCallback callback) { return {}; }
const ActorTask* ActorKeyedService::GetActingActorTaskForWebContents(content::WebContents* web_contents) { return nullptr; }
ActorKeyedService* ActorKeyedService::Get(content::BrowserContext* context) { return nullptr; }
ActorTask* ActorKeyedService::GetTask(TaskId task_id) { return nullptr; }
void AggregatedJournal::AddObserver(Observer* observer) {}
void AggregatedJournal::RemoveObserver(Observer* observer) {}
SafetyListManager* SafetyListManager::GetInstance() { return nullptr; }
void SafetyListManager::ParseSafetyLists(std::string_view json) {}
void ActorNavigationThrottle::MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry) {}
void ActorScriptToolReceiver::Create(content::RenderFrameHost* render_frame_host, mojo::PendingReceiver<blink::mojom::ScriptToolHost> receiver) {}
ActorKeyedServiceFactory* ActorKeyedServiceFactory::GetInstance() { return nullptr; }
ActorKeyedService* ActorKeyedServiceFactory::GetActorKeyedService(content::BrowserContext* browser_context) { return nullptr; }
ui::ActorUiTabControllerInterface* ui::ActorUiTabControllerInterface::From(tabs::TabInterface* tab) { return nullptr; }
void AggregatedJournalFileSerializer::Init(const base::FilePath& file_path, InitResult callback) {}
bool ActorTask::IsCompletedState(State state) { return false; }
bool ExecutionEngine::TabsCanOpenNewWebContents() const { return false; }
bool ActorKeyedService::IsActiveOnTab(const tabs::TabInterface& tab) const { return false; }
ActorTask* ActorKeyedService::GetTaskFromTab(const tabs::TabInterface& tab) const { return nullptr; }
size_t ActorKeyedService::GetActiveTasksCount() const { return {}; }
bool ActorTask::IsActingOnTab(tabs::TabHandle tab) const { return false; }
bool ActorTask::IsUnderActorControl() const { return false; }
bool ActorTask::HasTab(tabs::TabHandle tab) const { return false; }

}  // namespace actor

namespace glic {

DEFINE_USER_DATA(GlicTabIndicatorHelper);
DEFINE_USER_DATA(SelectionOverlayController);

GlicEnabling::ProfileEnablement::ProfileEnablement() = default;
GlicEnabling::ProfileEnablement::ProfileEnablement(ProfileEnablement&&) = default;
GlicEnabling::ProfileEnablement::~ProfileEnablement() = default;

bool IsGlicWebUI(const content::WebContents* web_contents) {
  return false;
}
content::WebContents* GetGlicGuestWebContents(
    content::WebContents* outer_web_contents) {
  return nullptr;
}
bool OnGuestAdded(content::WebContents* guest_contents) {
  return false;
}

const gfx::VectorIcon& GlicVectorIconManager::GetVectorIcon(int id) {
  NOTREACHED();
}
const base::flat_set<int32_t>& GlicActorPolicyChecker::GetActorEligibleTiers() {
  static base::NoDestructor<base::flat_set<int32_t>> tiers;
  return *tiers;
}
GlicSkillsManager& Host::skills_manager() {
  NOTREACHED();
}
Host::InstanceDelegate& Host::instance_delegate() {
  NOTREACHED();
}

bool GlicEnabling::IsEnabledByFlags() { return false; }
bool GlicEnabling::IsProfileEligible(const Profile* profile) { return false; }
bool GlicEnabling::IsReadyForProfile(Profile* profile) { return false; }
bool GlicEnabling::IsEnabledForProfile(Profile* profile) { return false; }
bool GlicEnabling::IsUnifiedFreEnabled(Profile* profile) { return false; }
GlicEnabling::ProfileEnablement GlicEnabling::EnablementForProfile(Profile* profile) { return {}; }
bool GlicEnabling::HasConsentedForProfile(Profile* profile) { return false; }
bool GlicEnabling::IsMultiInstanceEnabled() { return false; }
base::CallbackListSubscription GlicEnabling::RegisterAllowedChanged(EnableChangedCallback callback) { return {}; }
bool GlicEnabling::ShouldShowSettingsPage(Profile* profile) { return false; }
bool GlicEnabling::IsAutoOpenForPdfEnabled(Profile* profile) { return false; }
bool GlicEnabling::IsContextualMenuItemEnabled(Profile* profile) { return false; }
bool GlicEnabling::IsEnabledAndConsentForProfile(Profile* profile) { return false; }
bool GlicEnabling::IsShareImageEnabledForProfile(Profile* profile) { return false; }
bool GlicEnabling::IsEligibleForGlicTieredRollout(Profile* profile) { return false; }
base::CallbackListSubscription GlicEnabling::RegisterOnShowSettingsPageChanged(ShowSettingsPageChangedCallback callback) { return {}; }
bool GlicEnabling::IsTrustFirstOnboardingEnabledForProfile(Profile* profile) { return false; }
bool GlicEnabling::IsAllowed() { return false; }
bool GlicKeyedService::IsGlicWebUi(content::WebContents* web_contents) { return false; }
void GlicKeyedService::CloseAndShutdown() {}
GlicInstance* GlicKeyedService::GetInstanceForTab(tabs::TabInterface* tab) { return nullptr; }
void GlicKeyedService::ShareContextImage(tabs::TabInterface* tab, content::RenderFrameHost* frame, const ::GURL& src_url) {}
bool GlicKeyedService::IsActiveWebContents(content::WebContents* contents) { return false; }
void GlicKeyedService::InvokeWithAutoSubmit(InvokeWithAutoSubmitPasskey auto_submit_passkey, tabs::TabInterface* tab, GlicInvokeOptions options) {}
bool GlicKeyedService::IsProcessHostForGlic(content::RenderProcessHost* process_host) { return false; }
GlicInstance* GlicKeyedService::GetInstanceForActiveTab(BrowserWindowInterface* bwi) { return nullptr; }
void GlicKeyedService::UnpinTabsFromAllInstances(base::span<const tabs::TabHandle> tab_handles, GlicUnpinTrigger trigger) {}
base::CallbackListSubscription GlicKeyedService::AddActOnWebCapabilityChangedCallback(ActOnWebCapabilityChangedCallback callback) { return {}; }
GlicKeyedService* GlicKeyedService::Get(content::BrowserContext* context) { return nullptr; }
void GlicKeyedService::Close(content::RenderFrameHost* outermost_render_frame_host) {}
void GlicKeyedService::Reload(content::RenderFrameHost* render_frame_host) {}
void GlicKeyedService::Archive(content::RenderFrameHost* outermost_render_frame_host) {}
void GlicKeyedService::ToggleUI(BrowserWindowInterface* bwi, bool prevent_close, mojom::InvocationSource source) {}
void TabUnderlineView::SetOrientation(Orientation orientation) {}
std::unique_ptr<TabUnderlineView> TabUnderlineView::Factory::Create(std::unique_ptr<TabUnderlineViewController> controller, BrowserWindowInterface* browser_window_interface, tabs::TabHandle tab_handle) { return {}; }
GlicIphController::~GlicIphController() = default;
GlicGlobalEnabling::~GlicGlobalEnabling() = default;
void GlicProfileManager::Shutdown() {}
bool GlicSharingManager::PinTabs(base::span<const tabs::TabHandle> tab_handles) { return false; }
bool GlicSharingManager::UnpinTabs(base::span<const tabs::TabHandle> tab_handles) { return false; }
GlicButtonController::~GlicButtonController() = default;
void GlicNavigationThrottle::MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry) {}
base::CallbackListSubscription GlicTabIndicatorHelper::RegisterGlicSharingStateChange(GlicAlertStateChangeCallbackList::CallbackType sharing_change_callback) { return {}; }
base::CallbackListSubscription GlicTabIndicatorHelper::RegisterGlicAccessingStateChange(GlicAlertStateChangeCallbackList::CallbackType accessing_change_callback) { return {}; }
GlicTabIndicatorHelper* GlicTabIndicatorHelper::From(tabs::TabInterface* tab_interface) { return nullptr; }
GlicTabIndicatorHelper::~GlicTabIndicatorHelper() = default;
GlicKeyedServiceFactory* GlicKeyedServiceFactory::GetInstance() { return nullptr; }
GlicKeyedService* GlicKeyedServiceFactory::GetGlicKeyedService(content::BrowserContext* browser_context, bool create) { return nullptr; }
void ContextSharingBorderView::SetRoundedCorners(const gfx::RoundedCornersF& radii) {}
std::unique_ptr<ContextSharingBorderView> ContextSharingBorderView::Factory::Create(std::unique_ptr<ContextSharingBorderViewController> controller, Browser* browser, ContentsWebView* contents_web_view) { return {}; }
GlicBackgroundModeManager* GlicBackgroundModeManager::GetInstance() { return nullptr; }
void GlicBackgroundModeManager::ExitBackgroundMode() {}
void GlicBackgroundModeManager::Shutdown() {}
GlicSyntheticTrialManager::~GlicSyntheticTrialManager() = default;
void SelectionOverlayUntrustedUI::BindInterface(mojo::PendingReceiver<selection::SelectionOverlayPageHandlerFactory> receiver) {}
void Host::NotifySkillToInvokeChanged(mojom::SkillPtr skill) {}
bool GlicKeyedService::IsWindowOrFreShowing() const { return false; }
bool GlicKeyedService::IsTabPinnedToAnyInstance(const tabs::TabHandle& tab_handle) const { return false; }
bool GlicActorPolicyChecker::CanActOnWeb() const { return false; }
GlicActorPolicyChecker::CannotActReason GlicActorPolicyChecker::CannotActOnWebReason() const { return {}; }
content::WebContents* Host::webui_contents() const { return nullptr; }
bool Host::IsReady() const { return false; }

}  // namespace glic
