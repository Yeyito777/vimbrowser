// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/browser.h"

#include <stddef.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/metrics/user_metrics.h"
#include "chrome/browser/devtools/devtools_window.h"
#include "chrome/browser/profiles/keep_alive/scoped_profile_keep_alive.h"
#include "chrome/browser/ui/browser_tab_strip_model_delegate.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/browser_window/public/create_browser_window.h"
#include "chrome/browser/ui/dialogs/browser_dialogs.h"
#include "components/captive_portal/core/buildflags.h"
#include "components/custom_handlers/register_protocol_handler_permission_request.h"
#include "components/keep_alive_registry/scoped_keep_alive.h"
#include "components/web_modal/web_contents_modal_dialog_manager.h"
#include "content/public/browser/file_select_listener.h"



#if BUILDFLAG(ENABLE_CAPTIVE_PORTAL_DETECTION)
#include "components/captive_portal/content/captive_portal_tab_helper.h"
#endif

#if BUILDFLAG(IS_MAC)
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/display/types/display_constants.h"
#endif  // BUILDFLAG(IS_MAC)


#if BUILDFLAG(IS_OZONE)
#include "ui/ozone/public/platform_session_manager.h"
#endif

#if defined(USE_AURA)
#include "chrome/browser/ui/overscroll_pref_manager.h"
#endif  // defined(USE_AURA)

#if BUILDFLAG(ENABLE_CEF)
#define CALL_CEF_DELEGATE(name, ...)          \
  if (cef_browser_delegate_) {                \
    cef_browser_delegate_->name(__VA_ARGS__); \
  }
#define CALL_CEF_DELEGATE_RETURN(name, ...)          \
  if (cef_browser_delegate_) {                       \
    return cef_browser_delegate_->name(__VA_ARGS__); \
  }
#define CALL_CEF_DELEGATE_RESULT(name, result, ...)    \
  if (cef_browser_delegate_) {                         \
    result = cef_browser_delegate_->name(__VA_ARGS__); \
  }
#else  // !BUILDFLAG(ENABLE_CEF)
#define CALL_CEF_DELEGATE(name, ...)
#define CALL_CEF_DELEGATE_RETURN(name, ...)
#define CALL_CEF_DELEGATE_RESULT(name, result, ...)
#endif

using base::UserMetricsAction;
using content::NavigationController;
using content::NavigationEntry;
using content::OpenURLParams;
using content::Referrer;
using content::RenderWidgetHostView;
using content::SiteInstance;
using content::WebContents;
using custom_handlers::ProtocolHandler;
using extensions::Extension;
using input::NativeWebKeyboardEvent;
using ui::WebDialogDelegate;
using web_modal::WebContentsModalDialogManager;

///////////////////////////////////////////////////////////////////////////////

// vimbrowser: gutted (anonymous-namespace helpers dropped).

////////////////////////////////////////////////////////////////////////////////
// Browser, CreateParams:

BrowserWindowInterface* BrowserWindowInterface::FromSessionID(
    const SessionID& session_id) {
  return {};
}

Browser::CreateParams::CreateParams(Profile* profile, bool user_gesture)
    : CreateParams(TYPE_NORMAL, profile, user_gesture) {}

Browser::CreateParams::CreateParams(Type type,
                                    Profile* profile,
                                    bool user_gesture)
    : type(type), profile(profile), user_gesture(user_gesture) {}

Browser::CreateParams::CreateParams(const CreateParams& other) = default;

Browser::CreateParams& Browser::CreateParams::operator=(
    const CreateParams& other) = default;

Browser::CreateParams::~CreateParams() = default;

// static
Browser::CreateParams Browser::CreateParams::CreateForAppBase(
    bool is_popup,
    const std::string& app_name,
    bool trusted_source,
    const gfx::Rect& window_bounds,
    Profile* profile,
    bool user_gesture) {
  DCHECK(!app_name.empty());

  CreateParams params(is_popup ? Type::TYPE_APP_POPUP : Type::TYPE_APP, profile,
                      user_gesture);
  params.app_name = app_name;
  params.trusted_source = trusted_source;
  params.initial_bounds = window_bounds;

  return params;
}

// static
Browser::CreateParams Browser::CreateParams::CreateForApp(
    const std::string& app_name,
    bool trusted_source,
    const gfx::Rect& window_bounds,
    Profile* profile,
    bool user_gesture) {
  return CreateForAppBase(false, app_name, trusted_source, window_bounds,
                          profile, user_gesture);
}

// static
Browser::CreateParams Browser::CreateParams::CreateForAppPopup(
    const std::string& app_name,
    bool trusted_source,
    const gfx::Rect& window_bounds,
    Profile* profile,
    bool user_gesture) {
  return CreateForAppBase(true, app_name, trusted_source, window_bounds,
                          profile, user_gesture);
}

// static
Browser::CreateParams Browser::CreateParams::CreateForPictureInPicture(
    const std::string& app_name,
    bool trusted_source,
    Profile* profile,
    bool user_gesture) {
  Browser::CreateParams browser_params(Browser::TYPE_PICTURE_IN_PICTURE,
                                       profile, user_gesture);
  browser_params.app_name = app_name;
  browser_params.trusted_source = trusted_source;
  return browser_params;
}

// static
Browser::CreateParams Browser::CreateParams::CreateForDevTools(
    Profile* profile) {
  CreateParams params(TYPE_DEVTOOLS, profile, true);
  params.app_name = DevToolsWindow::kDevToolsApp;
  params.trusted_source = true;
  return params;
}

///////////////////////////////////////////////////////////////////////////////
// Browser, Constructors, Creation, Showing:

// static
BrowserWindowInterface::CreationStatus Browser::GetCreationStatusForProfile(
    Profile* profile) {
  return GetBrowserWindowCreationStatusForProfile(*profile);
}

// static
Browser* Browser::Create(const CreateParams& params) {
  return {};
}

// static
std::unique_ptr<Browser> Browser::DeprecatedCreateOwnedForTesting(
    const CreateParams& params) {
  return {};
}

// vimbrowser: gutted (Browser::Browser is never constructed).

Browser::~Browser() {
  NOTREACHED();
}

///////////////////////////////////////////////////////////////////////////////
// Getters & Setters

BrowserView& Browser::GetBrowserView() {
  NOTREACHED();
}

base::WeakPtr<Browser> Browser::AsWeakPtr() {
  return {};
}

base::WeakPtr<const Browser> Browser::AsWeakPtr() const {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// Browser, State Storage and Retrieval for UI:

GURL Browser::GetNewTabURL() const {
  return {};
}

gfx::Image Browser::GetCurrentPageIcon() const {
  return {};
}

std::u16string Browser::GetWindowTitleForCurrentTab(
    bool include_app_name) const {
  return {};
}

std::u16string Browser::GetWindowTitleForTab(int index) const {
  return {};
}

std::u16string Browser::GetTitleForTab(int index) const {
  return {};
}

std::u16string Browser::GetWindowTitleForMaxWidth(int max_width) const {
  return {};
}

std::u16string Browser::GetWindowTitleFromWebContents(
    bool include_app_name,
    content::WebContents* contents) const {
  return {};
}

// static
std::u16string Browser::FormatTitleForDisplay(std::u16string title) {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// Browser, OnBeforeUnload handling:

Browser::WarnBeforeClosingResult Browser::MaybeWarnBeforeClosing(
    Browser::WarnBeforeClosingCallback warn_callback) {
  return {};
}

bool Browser::HandleBeforeClose() {
  return {};
}

bool Browser::TryToCloseWindow(
    bool skip_beforeunload,
    const base::RepeatingCallback<void(bool)>& on_close_confirmed) {
  return {};
}

void Browser::ResetTryToCloseWindow() {}

bool Browser::IsAttemptingToCloseBrowser() const {
  return {};
}

bool Browser::ShouldRunUnloadListenerBeforeClosing(
    content::WebContents* web_contents) {
  return {};
}

bool Browser::RunUnloadListenerBeforeClosing(
    content::WebContents* web_contents) {
  return {};
}

void Browser::SetWindowUserTitle(const std::string& user_title) {}

Browser* Browser::GetBrowserForOpeningWebUi() {
  return {};
}

std::vector<StatusBubble*> Browser::GetStatusBubblesForTesting() {
  return {};
}

Profile* Browser::GetProfile() {
  return {};
}

const Profile* Browser::GetProfile() const {
  return {};
}

bool Browser::IsDeleteScheduled() const {
  return {};
}

void Browser::OpenGURL(const GURL& gurl, WindowOpenDisposition disposition) {}

const SessionID& Browser::GetSessionID() const {
  NOTREACHED();
}

TabStripModel* Browser::GetTabStripModel() {
  return {};
}

const TabStripModel* Browser::GetTabStripModel() const {
  return {};
}

bool Browser::IsTabStripVisible() {
  return {};
}

bool Browser::ShouldHideUIForFullscreen() const {
  return {};
}

base::CallbackListSubscription Browser::RegisterBrowserDidClose(
    BrowserDidCloseCallback callback) {
  return {};
}

base::CallbackListSubscription Browser::RegisterBrowserCloseCancelled(
    BrowserCloseCancelledCallback callback) {
  return {};
}

base::WeakPtr<BrowserWindowInterface> Browser::GetWeakPtr() {
  return {};
}

base::CallbackListSubscription Browser::RegisterActiveTabDidChange(
    ActiveTabChangeCallback callback) {
  return {};
}

tabs::TabInterface* Browser::GetActiveTabInterface() {
  return {};
}

BrowserWindowFeatures& Browser::GetFeatures() {
  NOTREACHED();
}

const BrowserWindowFeatures& Browser::GetFeatures() const {
  NOTREACHED();
}

ui::UnownedUserDataHost& Browser::GetUnownedUserDataHost() {
  NOTREACHED();
}

const ui::UnownedUserDataHost& Browser::GetUnownedUserDataHost() const {
  NOTREACHED();
}

web_modal::WebContentsModalDialogHost*
Browser::GetWebContentsModalDialogHostForWindow() {
  return {};
}

web_modal::WebContentsModalDialogHost*
Browser::GetWebContentsModalDialogHostForTab(
    tabs::TabInterface* tab_interface) {
  return {};
}

bool Browser::IsActive() const {
  return {};
}

base::CallbackListSubscription Browser::RegisterDidBecomeActive(
    DidBecomeActiveCallback callback) {
  return {};
}

base::CallbackListSubscription Browser::RegisterDidBecomeInactive(
    DidBecomeInactiveCallback callback) {
  return {};
}

void Browser::SynchronouslyDestroyBrowser() {}

ExclusiveAccessManager* Browser::GetExclusiveAccessManager() {
  return {};
}

BrowserActions* Browser::GetActions() {
  return {};
}

BrowserWindowInterface::Type Browser::GetType() const {
  return {};
}

bool Browser::IsNormalBrowser() const {
  return {};
}

web_app::AppBrowserController* Browser::app_controller() {
  return {};
}

const web_app::AppBrowserController* Browser::app_controller() const {
  return {};
}

std::vector<tabs::TabInterface*> Browser::GetAllTabInterfaces() {
  return {};
}

Browser* Browser::GetBrowserForMigrationOnly() {
  return {};
}

const Browser* Browser::GetBrowserForMigrationOnly() const {
  return {};
}

bool Browser::IsTabModalPopupDeprecated() const {
  return {};
}

ui::BaseWindow* Browser::GetWindow() {
  return {};
}

const ui::BaseWindow* Browser::GetWindow() const {
  return {};
}

DesktopBrowserWindowCapabilities* Browser::capabilities() {
  return {};
}

const DesktopBrowserWindowCapabilities* Browser::capabilities() const {
  return {};
}

void Browser::DidBecomeActive() {}

void Browser::DidBecomeInactive() {}

void Browser::OnWindowClosing() {}

////////////////////////////////////////////////////////////////////////////////
// In-progress download termination handling:

Browser::DownloadCloseType Browser::OkToCloseWithInProgressDownloads(
    int* num_downloads_blocking) const {
  return {};
}

////////////////////////////////////////////////////////////////////////////////
// Browser, Tab adding/showing functions:

void Browser::WindowFullscreenStateChanged() {}

void Browser::FullscreenTopUIStateChanged() {}

void Browser::OnFindBarVisibilityChanged() {}

///////////////////////////////////////////////////////////////////////////////
// Browser, Assorted browser commands:

void Browser::ToggleFullscreenModeWithExtension(const GURL& extension_url) {}

bool Browser::SupportsWindowFeature(WindowFeature feature) const {
  return {};
}

bool Browser::CanSupportWindowFeature(WindowFeature feature) const {
  return {};
}

void Browser::OpenFile() {}

bool Browser::CanSaveContents(content::WebContents* web_contents) const {
  return {};
}

///////////////////////////////////////////////////////////////////////////////

void Browser::UpdateUIForNavigationInTab(WebContents* contents,
                                         ui::PageTransition transition,
                                         NavigateParams::WindowAction action,
                                         bool user_initiated) {}

void Browser::RegisterKeepAlive() {}
void Browser::UnregisterKeepAlive() {}

///////////////////////////////////////////////////////////////////////////////
// Browser, PageNavigator implementation:

WebContents* Browser::OpenURL(
    const OpenURLParams& params,
    base::OnceCallback<void(content::NavigationHandle&)>
        navigation_handle_callback) {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// Browser, TabStripModelObserver implementation:

void Browser::OnTabStripModelChanged(TabStripModel* tab_strip_model,
                                     const TabStripModelChange& change,
                                     const TabStripSelectionChange& selection) {}

void Browser::OnTabGroupChanged(const TabGroupChange& change) {}

void Browser::OnTabPinnedStateChanged(tabs::TabInterface* tab, int index) {}

void Browser::TabGroupedStateChanged(
    TabStripModel* tab_strip_model,
    std::optional<tab_groups::TabGroupId> old_group,
    std::optional<tab_groups::TabGroupId> new_group,
    tabs::TabInterface* tab,
    int index) {}

void Browser::UpdateTabGroupSessionDataForTab(
    tabs::TabInterface* tab,
    std::optional<tab_groups::TabGroupId> group) {}

void Browser::TabStripEmpty() {}

void Browser::OnSplitTabChanged(const SplitTabChange& change) {}

void Browser::UpdateSplitTabSessionData(
    tabs::TabInterface* tab,
    std::optional<split_tabs::SplitTabId> split_id) {}

void Browser::UpdateSplitTabSessionVisualData(
    const split_tabs::SplitTabId& split_id) {}

void Browser::SetTopControlsShownRatio(content::WebContents* web_contents,
                                       float ratio) {}

int Browser::GetTopControlsHeight() {
  return {};
}

bool Browser::DoBrowserControlsShrinkRendererSize(
    content::WebContents* contents) {
  return {};
}

int Browser::GetVirtualKeyboardHeight(content::WebContents* contents) {
  return {};
}

void Browser::SetTopControlsGestureScrollInProgress(bool in_progress) {}

bool Browser::CanOverscrollContent() {
  return {};
}

bool Browser::ShouldPreserveAbortedURLs(WebContents* source) {
  return {};
}

void Browser::SetFocusToLocationBar() {}

void Browser::PreHandleDragUpdate(const content::DropData& drop_data,
                                  const gfx::PointF& client_pt) {}

void Browser::PreHandleDragExit() {}

void Browser::HandleDragEnded() {}

content::KeyboardEventProcessingResult Browser::PreHandleKeyboardEvent(
    content::WebContents* source,
    const NativeWebKeyboardEvent& event) {
  return {};
}

bool Browser::HandleKeyboardEvent(content::WebContents* source,
                                  const NativeWebKeyboardEvent& event) {
  return {};
}

bool Browser::TabsNeedBeforeUnloadFired() const {
  return {};
}

bool Browser::CanDragEnter(content::WebContents* source,
                           const content::DropData& data,
                           blink::DragOperationsMask operations_allowed) {
  return {};
}

void Browser::CreateSmsPrompt(content::RenderFrameHost*,
                              const std::vector<url::Origin>&,
                              const std::string& one_time_code,
                              base::OnceClosure on_confirm,
                              base::OnceClosure on_cancel) {}

bool Browser::ShouldAllowRunningInsecureContent(
    content::WebContents* web_contents,
    bool allowed_per_prefs,
    const url::Origin& origin,
    const GURL& resource_url) {
  return {};
}

void Browser::OnDidBlockNavigation(
    content::WebContents* web_contents,
    const GURL& blocked_url,
    blink::mojom::NavigationBlockedReason reason) {}

content::PictureInPictureResult Browser::EnterPictureInPicture(
    content::WebContents* web_contents) {
  return {};
}

void Browser::ExitPictureInPicture() {}

bool Browser::IsBackForwardCacheSupported(content::WebContents& web_contents) {
  return {};
}

content::PreloadingEligibility Browser::IsPrerender2Supported(
    content::WebContents& web_contents,
    content::PreloadingTriggerType trigger_type) {
  return {};
}

bool Browser::ShouldShowStaleContentOnEviction(content::WebContents* source) {
  return {};
}

bool Browser::IsPointerLocked() const {
  return {};
}

void Browser::OnWindowDidShow() {}

///////////////////////////////////////////////////////////////////////////////
// Browser, content::WebContentsDelegate implementation:

WebContents* Browser::OpenURLFromTab(
    WebContents* source,
    const OpenURLParams& params,
    base::OnceCallback<void(content::NavigationHandle&)>
        navigation_handle_callback) {
  return {};
}

void Browser::NavigationStateChanged(WebContents* source,
                                     content::InvalidateTypes changed_flags) {}

void Browser::VisibleSecurityStateChanged(WebContents* source) {}

content::WebContents* Browser::AddNewContents(
    WebContents* source,
    std::unique_ptr<WebContents> new_contents,
    const GURL& target_url,
    WindowOpenDisposition disposition,
    const blink::mojom::WindowFeatures& window_features,
    bool user_gesture,
    bool* was_blocked) {
  return {};
}

void Browser::ActivateContents(WebContents* contents) {}

bool Browser::IsContentsActive(content::WebContents* contents) {
  return {};
}

void Browser::LoadingStateChanged(WebContents* source,
                                  bool should_show_loading_ui) {}

void Browser::CloseContents(WebContents* source) {}

void Browser::SetContentsBounds(WebContents* source, const gfx::Rect& bounds) {}

void Browser::UpdateTargetURL(WebContents* source, const GURL& url) {}

void Browser::ContentsMouseEvent(WebContents* source, const ui::Event& event) {}

void Browser::ContentsZoomChange(bool zoom_in) {}

bool Browser::TakeFocus(content::WebContents* source, bool reverse) {
  return {};
}

void Browser::CanDownload(const GURL& url,
                          const std::string& request_method,
                          base::OnceCallback<void(bool)> callback) {}

bool Browser::DidAddMessageToConsole(
    content::WebContents* source,
    blink::mojom::ConsoleMessageLevel log_level,
    const std::u16string& message,
    int32_t line_no,
    const std::u16string& source_id) {
  return {};
}

void Browser::BeforeUnloadFired(WebContents* web_contents,
                                bool proceed,
                                bool* proceed_to_fire_unload) {}

bool Browser::ShouldFocusLocationBarByDefault(WebContents* source) {
  return {};
}

bool Browser::ShouldFocusPageAfterCrash(WebContents* source) {
  return {};
}

void Browser::ShowRepostFormWarningDialog(WebContents* source) {}

bool Browser::IsWebContentsCreationOverridden(
    content::RenderFrameHost* opener,
    content::SiteInstance* source_site_instance,
    content::mojom::WindowContainerType window_container_type,
    const GURL& opener_url,
    const std::string& frame_name,
    const GURL& target_url) {
  return {};
}

WebContents* Browser::CreateCustomWebContents(
    content::RenderFrameHost* opener,
    content::SiteInstance* source_site_instance,
    bool is_new_browsing_instance,
    const GURL& opener_url,
    const std::string& frame_name,
    const GURL& target_url,
    WindowOpenDisposition disposition,
    const blink::mojom::WindowFeatures& window_features,
    const content::StoragePartitionConfig& partition_config,
    content::SessionStorageNamespace* session_storage_namespace) {
  return {};
}

void Browser::WebContentsCreated(WebContents* source_contents,
                                 int opener_render_process_id,
                                 int opener_render_frame_id,
                                 const std::string& frame_name,
                                 const GURL& target_url,
                                 WebContents* new_contents) {}

void Browser::RendererUnresponsive(
    WebContents* source,
    content::RenderWidgetHost* render_widget_host,
    base::RepeatingClosure hang_monitor_restarter) {}

void Browser::RendererResponsive(
    WebContents* source,
    content::RenderWidgetHost* render_widget_host) {}

content::JavaScriptDialogManager* Browser::GetJavaScriptDialogManager(
    WebContents* source) {
  return {};
}

bool Browser::GuestSaveFrame(content::WebContents* guest_web_contents) {
  return {};
}

std::unique_ptr<content::EyeDropper> Browser::OpenEyeDropper(
    content::RenderFrameHost* frame,
    content::EyeDropperListener* listener) {
  return {};
}

void Browser::InitiatePreview(content::WebContents& web_contents,
                              const GURL& url) {}

bool Browser::ShouldUseInstancedSystemMediaControls() const {
  return {};
}

void Browser::DraggableRegionsChanged(
    const std::vector<blink::mojom::DraggableRegionPtr>& regions,
    content::WebContents* contents) {}

std::vector<blink::mojom::RelatedApplicationPtr>
Browser::GetSavedRelatedApplications(WebContents* web_contents) {
  return {};
}

content::WebContents* Browser::GetResponsibleWebContents(
    content::WebContents* web_contents) {
  return {};
}

std::optional<gfx::Rect> Browser::GetWindowBoundsInScreen() {
  return {};
}

void Browser::RunFileChooser(
    content::RenderFrameHost* render_frame_host,
    scoped_refptr<content::FileSelectListener> listener,
    const blink::mojom::FileChooserParams& params) {}

void Browser::EnumerateDirectory(
    WebContents* web_contents,
    scoped_refptr<content::FileSelectListener> listener,
    const base::FilePath& path) {}

bool Browser::GetCanResize() {
  return {};
}

bool Browser::CanUseWindowingControls(
    content::RenderFrameHost* requesting_frame) {
  return {};
}

void Browser::MinimizeFromWebAPI() {}

void Browser::MaximizeFromWebAPI() {}

void Browser::RestoreFromWebAPI() {}

void Browser::SetResizableFromWebAPI(bool resizable) {}

ui::mojom::WindowShowState Browser::GetWindowShowState() const {
  return {};
}

bool Browser::CanEnterFullscreenModeForTab(
    content::RenderFrameHost* requesting_frame) {
  return {};
}

void Browser::EnterFullscreenModeForTab(
    content::RenderFrameHost* requesting_frame,
    const blink::mojom::FullscreenOptions& options) {}

void Browser::ExitFullscreenModeForTab(WebContents* web_contents) {}

bool Browser::IsFullscreenForTabOrPending(const WebContents* web_contents) {
  return {};
}

content::FullscreenState Browser::GetFullscreenState(
    const WebContents* web_contents) const {
  return {};
}

blink::mojom::DisplayMode Browser::GetDisplayMode(
    const WebContents* web_contents) {
  return {};
}

blink::ProtocolHandlerSecurityLevel Browser::GetProtocolHandlerSecurityLevel(
    content::RenderFrameHost* requesting_frame) {
  return {};
}

void Browser::RegisterProtocolHandler(
    content::RenderFrameHost* requesting_frame,
    const std::string& protocol,
    const GURL& url,
    bool user_gesture) {}

void Browser::UnregisterProtocolHandler(
    content::RenderFrameHost* requesting_frame,
    const std::string& protocol,
    const GURL& url,
    bool user_gesture) {}

void Browser::FindReply(WebContents* web_contents,
                        int request_id,
                        int number_of_matches,
                        const gfx::Rect& selection_rect,
                        int active_match_ordinal,
                        bool final_update) {}

void Browser::UpdatePreferredSize(WebContents* source,
                                  const gfx::Size& pref_size) {}

void Browser::ResizeDueToAutoResize(WebContents* source,
                                    const gfx::Size& new_size) {}

void Browser::RequestPointerLock(WebContents* web_contents,
                                 bool user_gesture,
                                 bool last_unlocked_by_target) {}

void Browser::LostPointerLock() {}

bool Browser::IsWaitingForPointerLockPrompt(WebContents* web_contents) {
  return {};
}

bool Browser::AllowKeyboardLockForInnerContents(WebContents* web_contents) {
  return {};
}

void Browser::RequestKeyboardLock(WebContents* web_contents,
                                  bool esc_key_locked) {}

void Browser::CancelKeyboardLockRequest(WebContents* web_contents) {}

void Browser::RequestMediaAccessPermission(
    content::WebContents* web_contents,
    const content::MediaStreamRequest& request,
    content::MediaResponseCallback callback) {}

void Browser::ProcessSelectAudioOutput(
    const content::SelectAudioOutputRequest& request,
    content::SelectAudioOutputCallback callback) {}

bool Browser::CheckMediaAccessPermission(
    content::RenderFrameHost* render_frame_host,
    const url::Origin& security_origin,
    blink::mojom::MediaStreamType type) {
  return {};
}

std::string Browser::GetTitleForMediaControls(WebContents* web_contents) {
  return {};
}

void Browser::GetAIPageContent(
    content::WebContents* web_contents,
    bool include_actionable_elements,
    base::OnceCallback<void(const std::string&)> callback) {}

#if BUILDFLAG(ENABLE_PAINT_PREVIEW)
void Browser::CapturePaintPreviewOfSubframe(
    content::WebContents* web_contents,
    const gfx::Rect& rect,
    const base::UnguessableToken& guid,
    content::RenderFrameHost* render_frame_host) {}
#endif

///////////////////////////////////////////////////////////////////////////////
// Browser, web_modal::WebContentsModalDialogManagerDelegate implementation:

void Browser::SetWebContentsBlocked(content::WebContents* web_contents,
                                    bool blocked) {}

web_modal::WebContentsModalDialogHost* Browser::GetWebContentsModalDialogHost(
    content::WebContents* web_contents) {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// Browser, BookmarkTabHelperObserver implementation:

void Browser::URLStarredChanged(content::WebContents* web_contents,
                                bool starred) {}

///////////////////////////////////////////////////////////////////////////////
// Browser, ZoomObserver implementation:

void Browser::OnZoomControllerDestroyed(zoom::ZoomController* zoom_controller) {}

void Browser::OnZoomChanged(
    const zoom::ZoomController::ZoomChangedEventData& data) {}

///////////////////////////////////////////////////////////////////////////////
// Browser, ThemeServiceObserver implementation:

void Browser::OnThemeChanged() {}

///////////////////////////////////////////////////////////////////////////////
// Browser, Command and state updating (private):

void Browser::OnTabInsertedAt(WebContents* contents, int index) {}

void Browser::OnTabClosing(WebContents* contents) {}

void Browser::OnTabDetached(WebContents* contents, bool was_active) {}

void Browser::OnTabDeactivated(WebContents* contents) {}

void Browser::OnActiveTabChanged(const TabStripModelChange& change,
                                 const TabStripSelectionChange& selection) {}

void Browser::OnTabMoved(int from_index, int to_index) {}

void Browser::OnTabReplacedAt(WebContents* old_contents,
                              WebContents* new_contents,
                              int index) {}

void Browser::OnDevToolsAvailabilityChanged() {}

///////////////////////////////////////////////////////////////////////////////
// Browser, UI update coalescing and handling (private):

void Browser::UpdateToolbar(bool should_restore_state) {}

void Browser::UpdateToolbarSecurityState() {}

void Browser::ScheduleUIUpdate(WebContents* source, unsigned changed_flags) {}

void Browser::ProcessPendingUIUpdates() {}

void Browser::RemoveScheduledUpdatesFor(WebContents* contents) {}

void Browser::OnFileSelectedFromDialog(const GURL& url) {}

///////////////////////////////////////////////////////////////////////////////
// Browser, Getters for UI (private):

std::vector<StatusBubble*> Browser::GetStatusBubbles() {
  return {};
}

chrome::BrowserCommandController* Browser::GetCommandController() {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// Browser, Session restore functions (private):

void Browser::SyncHistoryWithTabs(int index) {}

///////////////////////////////////////////////////////////////////////////////
// Browser, In-progress download termination handling (private):

bool Browser::CanCloseWithInProgressDownloads() {
  return {};
}

void Browser::InProgressDownloadResponse(bool cancel_downloads) {}

void Browser::FinishWarnBeforeClosing(WarnBeforeClosingResult result) {}

///////////////////////////////////////////////////////////////////////////////
// Browser, Assorted utility functions (private):

void Browser::SetAsDelegate(WebContents* web_contents, bool set_delegate) {}

void Browser::TabDetachedAtImpl(content::WebContents* contents,
                                bool was_active,
                                DetachType type) {}

void Browser::UpdateWindowForLoadingStateChanged(content::WebContents* source,
                                                 bool should_show_loading_ui) {}

bool Browser::NormalBrowserSupportsWindowFeature(WindowFeature feature,
                                                 bool check_can_support) const {
  return {};
}

bool Browser::PopupBrowserSupportsWindowFeature(WindowFeature feature,
                                                bool check_can_support) const {
  return {};
}

bool Browser::AppPopupBrowserSupportsWindowFeature(
    WindowFeature feature,
    bool check_can_support) const {
  return {};
}

bool Browser::AppBrowserSupportsWindowFeature(WindowFeature feature,
                                              bool check_can_support) const {
  return {};
}

bool Browser::PictureInPictureBrowserSupportsWindowFeature(
    WindowFeature feature,
    bool check_can_support) const {
  return {};
}

bool Browser::SupportsWindowFeatureImpl(WindowFeature feature,
                                        bool check_can_support) const {
  return {};
}

bool Browser::ShouldCreateBackgroundContents(
    content::SiteInstance* source_site_instance,
    const GURL& opener_url,
    const std::string& frame_name) {
  return {};
}

BackgroundContents* Browser::CreateBackgroundContents(
    content::SiteInstance* source_site_instance,
    content::RenderFrameHost* opener,
    const GURL& opener_url,
    bool is_new_browsing_instance,
    const std::string& frame_name,
    const GURL& target_url,
    const content::StoragePartitionConfig& partition_config,
    content::SessionStorageNamespace* session_storage_namespace) {
  return {};
}

FindBarController* Browser::CreateOrGetFindBarController() {
  return {};
}

bool Browser::HasFindBarController() {
  return {};
}

void Browser::NotifyTabUIChanged(int tab_index, TabChangeType change_type) {}

