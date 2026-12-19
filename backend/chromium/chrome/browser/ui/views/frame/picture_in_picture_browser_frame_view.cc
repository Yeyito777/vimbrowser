// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/frame/picture_in_picture_browser_frame_view.h"

#include <algorithm>
#include <memory>

#include "base/metrics/histogram_functions.h"
#include "base/notreached.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/picture_in_picture/picture_in_picture_occlusion_tracker.h"
#include "chrome/browser/picture_in_picture/picture_in_picture_window_manager.h"
#include "chrome/browser/ui/browser_content_setting_bubble_model_delegate.h"
#include "chrome/browser/ui/browser_element_identifiers.h"
#include "chrome/browser/ui/browser_finder.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/content_settings/content_setting_image_model_states.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/views/chrome_layout_provider.h"
#include "chrome/browser/ui/views/chrome_typography.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/top_container_view.h"
#include "chrome/browser/ui/views/overlay/overlay_window_image_button.h"
#include "chrome/browser/ui/views/page_info/page_info_bubble_specification.h"
#include "chrome/browser/ui/views/page_info/page_info_bubble_view.h"
#include "chrome/browser/ui/views/picture_in_picture/picture_in_picture_bounds_change_animation.h"
#include "chrome/browser/ui/views/picture_in_picture/picture_in_picture_tucker.h"
#include "chrome/grit/generated_resources.h"
#include "components/omnibox/browser/location_bar_model_impl.h"
#include "components/vector_icons/vector_icons.h"
#include "components/web_modal/web_contents_modal_dialog_host.h"
#include "components/webapps/isolated_web_apps/scheme.h"
#include "content/public/browser/document_picture_in_picture_window_controller.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/content_constants.h"
#include "extensions/buildflags/buildflags.h"
#include "media/base/media_switches.h"
#include "ui/base/hit_test.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/ui_base_features.h"
#include "ui/compositor/layer.h"
#include "ui/display/screen.h"
#include "ui/events/event_observer.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/animation_container.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/animation_builder.h"
#include "ui/views/animation/compositor_animation_runner.h"
#include "ui/views/event_monitor.h"
#include "ui/views/layout/animating_layout_manager.h"
#include "ui/views/layout/flex_layout_view.h"
#include "ui/views/metadata/view_factory.h"
#include "ui/views/style/typography.h"
#include "ui/views/style/typography_provider.h"
#include "ui/views/widget/widget_delegate.h"
#include "ui/views/window/frame_background.h"
#include "ui/views/window/window_shape.h"


#if !BUILDFLAG(IS_MAC)
// Mac does not use Aura
#include "ui/aura/window.h"
#endif

#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "extensions/common/constants.h"
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)
// vimbrowser: helpers below are only used by gutted code.
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wunused-const-variable"
#pragma clang diagnostic ignored "-Wunused-member-function"
#pragma clang diagnostic ignored "-Wunneeded-internal-declaration"
namespace {

constexpr int kWindowIconImageSize = 16;
constexpr int kBackToTabImageSize = 16;
constexpr int kContentSettingIconSize = 16;

// The height of the controls bar at the top of the window.
constexpr int kTopControlsHeight = 34;
// The vertical margin for IconLabelBubbleView to have 24px height.
constexpr int KIconViewVerticalMargin = 5;

constexpr int kResizeBorder = 10;
constexpr int kResizeAreaCornerSize = 16;

// The time duration that the top bar animation will take in total.
constexpr base::TimeDelta kAnimationDuration = base::Milliseconds(250);

// The time duration that child dialog animations will take in total.
constexpr base::TimeDelta kChildDialogAnimationDuration =
    base::Milliseconds(250);

// The animation durations for the top right buttons, which are separated into
// multiple parts because some changes need to be delayed.
constexpr std::array<base::TimeDelta, 2>
    kMoveCameraButtonToRightAnimationDurations = {kAnimationDuration * 0.4,
                                                  kAnimationDuration * 0.6};
constexpr std::array<base::TimeDelta, 3>
    kShowBackToTabButtonAnimationDurations = {kAnimationDuration * 0.4,
                                              kAnimationDuration * 0.4,
                                              kAnimationDuration * 0.2};
constexpr std::array<base::TimeDelta, 2>
    kHideBackToTabButtonAnimationDurations = {kAnimationDuration * 0.4,
                                              kAnimationDuration * 0.6};
constexpr std::array<base::TimeDelta, 3> kCloseButtonAnimationDurations = {
    kAnimationDuration * 0.2, kAnimationDuration * 0.4,
    kAnimationDuration * 0.4};

constexpr base::TimeDelta kShowHideAllButtonsAnimationDuration =
    kAnimationDuration;

class BackToTabButton : public OverlayWindowImageButton {
  METADATA_HEADER(BackToTabButton, OverlayWindowImageButton)

 public:
  explicit BackToTabButton(PressedCallback callback)
      : OverlayWindowImageButton(std::move(callback)) {
    auto* icon = &vector_icons::kBackToTabChromeRefreshIcon;
    SetImageModel(views::Button::STATE_NORMAL,
                  ui::ImageModel::FromVectorIcon(
                      *icon, kColorPipWindowForeground, kBackToTabImageSize));

    const std::u16string back_to_tab_button_label = l10n_util::GetStringUTF16(
        IDS_PICTURE_IN_PICTURE_BACK_TO_TAB_CONTROL_TEXT);
    SetTooltipText(back_to_tab_button_label);
  }
  BackToTabButton(const BackToTabButton&) = delete;
  BackToTabButton& operator=(const BackToTabButton&) = delete;
  ~BackToTabButton() override = default;
};

BEGIN_METADATA(BackToTabButton)
END_METADATA

// Helper class for observing mouse and key events from native window.
class WindowEventObserver : public ui::EventObserver {
 public:
  explicit WindowEventObserver(
      PictureInPictureBrowserFrameView* pip_browser_frame_view)
      : pip_browser_frame_view_(pip_browser_frame_view) {
    event_monitor_ = views::EventMonitor::CreateWindowMonitor(
        this, pip_browser_frame_view_->GetWidget()->GetNativeWindow(),
        {ui::EventType::kMouseMoved, ui::EventType::kMouseExited,
         ui::EventType::kKeyPressed, ui::EventType::kKeyReleased});
  }

  WindowEventObserver(const WindowEventObserver&) = delete;
  WindowEventObserver& operator=(const WindowEventObserver&) = delete;
  ~WindowEventObserver() override = default;

  void OnEvent(const ui::Event& event) override {
    if (event.IsKeyEvent()) {
      pip_browser_frame_view_->UpdateTopBarView(true);
      return;
    }

    // TODO(crbug.com/40883490): Windows doesn't capture mouse exit event
    // sometimes when mouse leaves the window.
    // TODO(jazzhsu): We are checking if mouse is in bounds rather than strictly
    // checking mouse enter/exit event because of two reasons: 1. We are getting
    // mouse exit/enter events when mouse moves between client and non-client
    // area on Linux and Windows; 2. We will get a mouse exit event when a
    // context menu is brought up. This might cause the pip window stuck in the
    // "in" state when some other window is on top of the pip window.
    pip_browser_frame_view_->OnMouseEnteredOrExitedWindow(IsMouseInBounds());
  }

 private:
  bool IsMouseInBounds() {
    gfx::Point point = event_monitor_->GetLastMouseLocation();
    views::View::ConvertPointFromScreen(pip_browser_frame_view_, &point);

    gfx::Rect hit_region = pip_browser_frame_view_->GetHitRegion();
    return hit_region.Contains(point);
  }

  raw_ptr<PictureInPictureBrowserFrameView> pip_browser_frame_view_;
  std::unique_ptr<views::EventMonitor> event_monitor_;
};

void DefinitelyExitPictureInPicture(
    PictureInPictureBrowserFrameView& frame_view,
    PictureInPictureWindowManager::UiBehavior behavior) {}

}  // namespace

// vimbrowser: gutted (PictureInPictureBrowserFrameView::ChildDialogObserverHelper::ChildDialogObserverHelper is never constructed).

PictureInPictureBrowserFrameView::ChildDialogObserverHelper::
    ~ChildDialogObserverHelper() = default;

void PictureInPictureBrowserFrameView::ChildDialogObserverHelper::
    OnWidgetBoundsChanged(views::Widget* widget, const gfx::Rect& new_bounds) {}

void PictureInPictureBrowserFrameView::ChildDialogObserverHelper::
    OnWidgetDestroying(views::Widget* widget) {}

void PictureInPictureBrowserFrameView::ChildDialogObserverHelper::
    OnWidgetVisibilityChanged(views::Widget* widget, bool visible) {}

void PictureInPictureBrowserFrameView::ChildDialogObserverHelper::
    OnWidgetChildAdded(views::Widget* widget, views::Widget* child_dialog) {}

void PictureInPictureBrowserFrameView::ChildDialogObserverHelper::
    OnWidgetChildRemoved(views::Widget* widget, views::Widget* child_dialog) {}

void PictureInPictureBrowserFrameView::ChildDialogObserverHelper::
    AnimateDialogsWaitingForResize() {}

void PictureInPictureBrowserFrameView::ChildDialogObserverHelper::
    PostResizeForChild(const gfx::Rect& new_bounds) {}

void PictureInPictureBrowserFrameView::ChildDialogObserverHelper::
    FinishPendingResizeForChild() {}

void PictureInPictureBrowserFrameView::ChildDialogObserverHelper::
    MaybeResizeForChildDialog(views::Widget* child_dialog) {}

void PictureInPictureBrowserFrameView::ChildDialogObserverHelper::
    MaybeRevertSizeAfterChildDialogCloses() {}

// vimbrowser: gutted (PictureInPictureBrowserFrameView::PictureInPictureBrowserFrameView is never constructed).

PictureInPictureBrowserFrameView::~PictureInPictureBrowserFrameView() {
  NOTREACHED();
}

///////////////////////////////////////////////////////////////////////////////
// BrowserFrameView implementations:

bool PictureInPictureBrowserFrameView::ShouldShowWebAppFrameToolbar() const {
  return {};
}

int PictureInPictureBrowserFrameView::GetTopInset(bool restored) const {
  return {};
}

void PictureInPictureBrowserFrameView::ShowOverlayIfNeeded() {}

void PictureInPictureBrowserFrameView::OnBrowserViewInitViewsComplete() {}

gfx::Rect PictureInPictureBrowserFrameView::GetBoundsForClientView() const {
  return {};
}

gfx::Rect PictureInPictureBrowserFrameView::GetWindowBoundsForClientBounds(
    const gfx::Rect& client_bounds) const {
  return {};
}

int PictureInPictureBrowserFrameView::NonClientHitTest(
    const gfx::Point& point) {
  return {};
}

void PictureInPictureBrowserFrameView::GetWindowMask(const gfx::Size& size,
                                                     SkPath* window_mask) {}

void PictureInPictureBrowserFrameView::UpdateWindowIcon() {}

// Minimum size refers to the minimum size for the window inner bounds.
gfx::Size PictureInPictureBrowserFrameView::GetMinimumSize() const {
  return {};
}

gfx::Size PictureInPictureBrowserFrameView::GetMaximumSize() const {
  return {};
}

void PictureInPictureBrowserFrameView::OnThemeChanged() {}

void PictureInPictureBrowserFrameView::Layout(PassKey) {}

void PictureInPictureBrowserFrameView::AddedToWidget() {}

void PictureInPictureBrowserFrameView::RemovedFromWidget() {}

void PictureInPictureBrowserFrameView::SetFrameBounds(const gfx::Rect& bounds) {}

///////////////////////////////////////////////////////////////////////////////
// ChromeLocationBarModelDelegate implementations:

content::WebContents* PictureInPictureBrowserFrameView::GetActiveWebContents()
    const {
  return {};
}

bool PictureInPictureBrowserFrameView::GetURL(GURL* url) const {
  return {};
}

bool PictureInPictureBrowserFrameView::ShouldPreventElision() {
  return {};
}

bool PictureInPictureBrowserFrameView::ShouldTrimDisplayUrlAfterHostName()
    const {
  return {};
}

bool PictureInPictureBrowserFrameView::ShouldDisplayURL() const {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// LocationIconView::Delegate implementations:

content::WebContents* PictureInPictureBrowserFrameView::GetWebContents() {
  return {};
}

bool PictureInPictureBrowserFrameView::IsEditingOrEmpty() const {
  return {};
}

SkColor PictureInPictureBrowserFrameView::GetSecurityChipColor(
    security_state::SecurityLevel security_level) const {
  return {};
}

bool PictureInPictureBrowserFrameView::ShowPageInfoDialog() {
  return {};
}

LocationBarModel* PictureInPictureBrowserFrameView::GetLocationBarModel()
    const {
  return {};
}

ui::ImageModel PictureInPictureBrowserFrameView::GetLocationIcon(
    LocationIconView::Delegate::IconFetchedCallback on_icon_fetched) {
  return {};
}

std::optional<ui::ColorId>
PictureInPictureBrowserFrameView::GetLocationIconBackgroundColorOverride()
    const {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// IconLabelBubbleView::Delegate implementations:

SkColor
PictureInPictureBrowserFrameView::GetIconLabelBubbleSurroundingForegroundColor()
    const {
  return {};
}

SkColor PictureInPictureBrowserFrameView::GetIconLabelBubbleBackgroundColor()
    const {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// ContentSettingImageView::Delegate implementations:

bool PictureInPictureBrowserFrameView::ShouldHideContentSettingImage() {
  return {};
}

content::WebContents*
PictureInPictureBrowserFrameView::GetContentSettingWebContents() {
  return {};
}

ContentSettingBubbleModelDelegate*
PictureInPictureBrowserFrameView::GetContentSettingBubbleModelDelegate() {
  return {};
}

///////////////////////////////////////////////////////////////////////////////
// views::WidgetObserver implementations:

void PictureInPictureBrowserFrameView::OnWidgetActivationChanged(
    views::Widget* widget,
    bool active) {}

void PictureInPictureBrowserFrameView::OnWidgetDestroying(
    views::Widget* widget) {}

void PictureInPictureBrowserFrameView::OnWidgetVisibilityChanged(
    views::Widget* widget,
    bool visible) {}

void PictureInPictureBrowserFrameView::OnWidgetBoundsChanged(
    views::Widget* widget,
    const gfx::Rect& new_bounds) {}

///////////////////////////////////////////////////////////////////////////////
// PictureInPictureWindow implementations:

void PictureInPictureBrowserFrameView::SetForcedTucking(bool tuck) {}

#if BUILDFLAG(IS_MAC)
void PictureInPictureBrowserFrameView::OnAnyBrowserEnteredFullscreen() {}
#endif  // BUILDFLAG(IS_MAC)

void PictureInPictureBrowserFrameView::EnforceTucking() {}

///////////////////////////////////////////////////////////////////////////////
// gfx::AnimationDelegate implementations:

void PictureInPictureBrowserFrameView::AnimationEnded(
    const gfx::Animation* animation) {}

void PictureInPictureBrowserFrameView::AnimationProgressed(
    const gfx::Animation* animation) {}

///////////////////////////////////////////////////////////////////////////////
// PictureInPictureBrowserFrameView implementations:

gfx::Rect PictureInPictureBrowserFrameView::GetHitRegion() const {
  return {};
}

gfx::Rect PictureInPictureBrowserFrameView::ConvertTopBarControlViewBounds(
    views::View* control_view,
    views::View* source_view) const {
  return {};
}

gfx::Rect PictureInPictureBrowserFrameView::GetLocationIconViewBounds() const {
  return {};
}

gfx::Rect PictureInPictureBrowserFrameView::GetContentSettingViewBounds(
    size_t index) const {
  return {};
}

gfx::Rect PictureInPictureBrowserFrameView::GetBackToTabControlsBounds() const {
  return {};
}

gfx::Rect PictureInPictureBrowserFrameView::GetCloseControlsBounds() const {
  return {};
}

LocationIconView* PictureInPictureBrowserFrameView::GetLocationIconView() {
  return {};
}

void PictureInPictureBrowserFrameView::UpdateContentSettingsIcons() {}

void PictureInPictureBrowserFrameView::UpdateTopBarView(bool render_active) {}

gfx::Insets PictureInPictureBrowserFrameView::ResizeBorderInsets() const {
  return {};
}

gfx::Insets PictureInPictureBrowserFrameView::FrameBorderInsets() const {
  return {};
}

int PictureInPictureBrowserFrameView::GetTopAreaHeight() const {
  return {};
}

gfx::Size PictureInPictureBrowserFrameView::GetNonClientViewAreaSize() const {
  return {};
}


bool PictureInPictureBrowserFrameView::HasAnyVisibleContentSettingViews()
    const {
  return {};
}

// Helper functions for testing.
std::vector<gfx::Animation*>
PictureInPictureBrowserFrameView::GetRenderActiveAnimationsForTesting() {
  return {};
}

std::vector<gfx::Animation*>
PictureInPictureBrowserFrameView::GetRenderInactiveAnimationsForTesting() {
  return {};
}

views::View* PictureInPictureBrowserFrameView::GetBackToTabButtonForTesting() {
  return {};
}

views::View* PictureInPictureBrowserFrameView::GetCloseButtonForTesting() {
  return {};
}

views::Label* PictureInPictureBrowserFrameView::GetWindowTitleForTesting() {
  return {};
}

void PictureInPictureBrowserFrameView::SetWindowTitleForTesting(  // IN-TEST
    const std::u16string& title) {}

PictureInPictureWidgetFadeAnimator*
PictureInPictureBrowserFrameView::GetFadeAnimatorForTesting() {
  return {};
}

void PictureInPictureBrowserFrameView::OnMouseEnteredOrExitedWindow(
    bool entered) {}

bool PictureInPictureBrowserFrameView::IsOverlayViewVisible() const {
  return {};
}

gfx::Size PictureInPictureBrowserFrameView::ComputeDialogPadding() const {
  return {};
}

BEGIN_METADATA(PictureInPictureBrowserFrameView)
END_METADATA

