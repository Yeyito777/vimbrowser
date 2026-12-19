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

#include "base/metrics/user_metrics.h"
#include "chrome/browser/platform_util.h"
#include "chrome/browser/ui/exclusive_access/exclusive_access_context.h"
#include "chrome/browser/ui/views/accessibility/accessibility_focus_highlight.h"
#include "chrome/browser/ui/views/bookmarks/bookmark_bar_view.h"
#include "chrome/browser/ui/views/exclusive_access_bubble_views.h"
#include "chrome/browser/ui/views/exclusive_access_bubble_views_context.h"
#include "chrome/browser/ui/views/frame/browser_frame_view.h"
#include "chrome/browser/ui/views/frame/top_container_view.h"
#include "chrome/browser/ui/views/frame/top_controls_slide_controller.h"
#include "chrome/browser/ui/views/tab_search_bubble_host.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "ui/display/screen.h"
#include "ui/views/animation/compositor_animation_runner.h"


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

