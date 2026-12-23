// Copyright 2015 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/browser/browser_platform_delegate.h"

#include <utility>

#include "base/check.h"
#include "base/memory/ptr_util.h"
#include "cef/include/views/cef_browser_view_delegate.h"
#include "cef/libcef/browser/alloy/dialogs/alloy_web_contents_dialog_helper.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/context.h"
#include "cef/libcef/browser/frame_host_impl.h"
#include "cef/libcef/browser/javascript_dialog_runner.h"
#include "cef/libcef/browser/menu_runner.h"
#include "cef/libcef/browser/native/native_host_window.h"
#include "cef/libcef/browser/native/smooth_scroll.h"
#include "cef/libcef/browser/request_context_impl.h"
#include "cef/libcef/browser/views/browser_view_impl.h"
#include "cef/libcef/browser/views/menu_runner_views.h"
#include "cef/libcef/browser/views/view_util.h"
#include "chrome/browser/history/history_tab_helper.h"
#include "chrome/browser/ui/tab_helpers.h"
#include "components/input/native_web_keyboard_event.h"
#include "content/browser/renderer_host/render_widget_host_impl.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_view_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_accessibility.h"
#include "ui/accessibility/ax_mode.h"
#include "ui/events/keycodes/dom/dom_code.h"
#include "ui/events/keycodes/dom/dom_key.h"
#include "ui/views/widget/widget.h"

namespace {

constexpr int kVimbrowserBrowserCommandWebModifier = 1 << 27;
constexpr int kVimbrowserHintNewTabWebModifier = 1 << 29;

bool IsCtrlOnly(const CefKeyEvent& event) {
  constexpr uint32_t kModifiers = EVENTFLAG_CONTROL_DOWN |
                                  EVENTFLAG_SHIFT_DOWN | EVENTFLAG_ALT_DOWN |
                                  EVENTFLAG_COMMAND_DOWN;
  return (event.modifiers & kModifiers) == EVENTFLAG_CONTROL_DOWN;
}

// Give a command letter the same values whatever the keyboard layout reports.
void SetLetter(input::NativeWebKeyboardEvent& event,
               char key,
               ui::DomCode dom_code,
               bool shift) {
  const char lower = static_cast<char>(key + ('a' - 'A'));
  const char text = shift ? key : lower;
  event.windows_key_code = key;
  event.dom_code = static_cast<int>(dom_code);
  event.dom_key = static_cast<uint32_t>(ui::DomKey::FromCharacter(text));
  event.text[0] = text;
  event.unmodified_text[0] = lower;
}

}  // namespace

// static
std::unique_ptr<CefBrowserPlatformDelegate> CefBrowserPlatformDelegate::Create(
    const CefBrowserCreateParams& create_params) {
  const bool views_hosted = create_params.browser_view ||
                            create_params.popup_with_views_hosted_opener;
  CHECK(views_hosted || create_params.window_info);
  return base::WrapUnique(new CefBrowserPlatformDelegate(
      create_params.browser_view,
      views_hosted ? nullptr
                   : CefNativeHostWindow::Create(*create_params.window_info),
      CefContext::Get()->GetBackgroundColor(&create_params.settings)));
}

CefBrowserPlatformDelegate::CefBrowserPlatformDelegate(
    CefRefPtr<CefBrowserView> browser_view,
    std::unique_ptr<CefNativeHostWindow> native_window,
    SkColor background_color)
    : background_color_(background_color),
      native_window_(std::move(native_window)) {
  if (browser_view) {
    SetBrowserView(browser_view);
  }
}

CefBrowserPlatformDelegate::~CefBrowserPlatformDelegate() {
  DCHECK(!browser_);
}

// static
std::unique_ptr<content::WebContents>
CefBrowserPlatformDelegate::CreateWebContents(
    CefBrowserCreateParams& create_params) {
  if (!create_params.request_context) {
    create_params.request_context = CefRequestContext::GetGlobalContext();
  }

  auto* browser_context =
      CefRequestContextImpl::GetBrowserContext(create_params.request_context);
  CHECK(browser_context);

  auto web_contents = content::WebContents::Create(
      content::WebContents::CreateParams(browser_context, nullptr));
  CHECK(web_contents);
  return web_contents;
}

void CefBrowserPlatformDelegate::WebContentsCreated(
    content::WebContents* web_contents,
    std::unique_ptr<content::WebContents> owned_contents) {
  DCHECK(!browser_);
  DCHECK(!web_contents_);
  DCHECK(!owned_contents || owned_contents.get() == web_contents);
  web_contents_ = web_contents;
  owned_web_contents_ = std::move(owned_contents);
  AttachHelpers();

  if (IsViewsHosted()) {
    browser_view_->WebContentsCreated(web_contents);
  }
}

void CefBrowserPlatformDelegate::TakeWebContents(
    std::unique_ptr<content::WebContents> web_contents) {
  CHECK(!owned_web_contents_);
  DCHECK_EQ(web_contents_, web_contents.get());
  owned_web_contents_ = std::move(web_contents);
}

void CefBrowserPlatformDelegate::WebContentsDestroyed(
    content::WebContents* web_contents) {
  DCHECK(web_contents_ && web_contents_ == web_contents);
  smooth_scroll_.reset();
  web_contents_ = nullptr;

  // The view may be destroyed before this callback arrives.
  if (browser_view_) {
    browser_view_->WebContentsDestroyed(web_contents);
  }
  if (native_window_) {
    native_window_->WebContentsDestroyed();
  }
}

void CefBrowserPlatformDelegate::RenderViewCreated(
    content::RenderViewHost* render_view_host) {
  // Indicate that the view has an external parent (namely us). This setting is
  // required for proper focus handling on Linux.
  if (native_window_ && render_view_host->GetWidget()->GetView()) {
    render_view_host->GetWidget()->GetView()->SetHasExternalParent(true);
  }
}

void CefBrowserPlatformDelegate::BrowserCreated(CefBrowserHostBase* browser) {
  // We should have an associated WebContents at this point.
  DCHECK(web_contents_);
  DCHECK(!browser_);
  DCHECK(browser);
  browser_ = browser;

  DCHECK(!web_contents_->GetDelegate());
  web_contents_->SetDelegate(browser);
  AttachHelpers();

  // Used for JavaScript dialogs and other tab-modal surfaces.
  dialog_helper_ =
      std::make_unique<AlloyWebContentsDialogHelper>(web_contents_, this);

  if (IsViewsHosted()) {
    browser_view_->BrowserCreated(browser,
                                  dialog_helper_->GetBoundsChangedCallback());
  }
}

void CefBrowserPlatformDelegate::BrowserDestroyed(CefBrowserHostBase* browser) {
  // Usually calls back into WebContentsDestroyed().
  owned_web_contents_.reset();

  DCHECK(!web_contents_);
  DCHECK(browser_ && browser_ == browser);
  browser_ = nullptr;

  // The view may be destroyed before this callback arrives.
  if (browser_view_) {
    browser_view_->BrowserDestroyed(browser);
  }
  browser_view_ = nullptr;
  if (native_window_) {
    native_window_->BrowserDestroyed(browser);
  }
}

void CefBrowserPlatformDelegate::NotifyBrowserCreated() {
  if (!IsViewsHosted()) {
    return;
  }
  DCHECK(browser_view_);
  DCHECK(browser_);
  if (browser_view_->delegate()) {
    browser_view_->delegate()->OnBrowserCreated(browser_view_.get(),
                                                browser_.get());
  }
}

void CefBrowserPlatformDelegate::NotifyBrowserDestroyed() {
  // The view may be destroyed before this callback arrives.
  if (browser_view_ && browser_view_->delegate()) {
    DCHECK(browser_);
    browser_view_->delegate()->OnBrowserDestroyed(browser_view_.get(),
                                                  browser_.get());
  }
}

bool CefBrowserPlatformDelegate::CreateHostWindow() {
  return !native_window_ || native_window_->CreateHostWindow(
                                browser_, web_contents_, background_color_,
                                dialog_helper_->GetBoundsChangedCallback());
}

void CefBrowserPlatformDelegate::CloseHostWindow() {
  if (native_window_) {
    native_window_->CloseHostWindow();
    return;
  }
  views::Widget* widget = GetWindowWidget();
  if (widget && !widget->IsClosed()) {
    widget->Close();
  }
}

CefWindowHandle CefBrowserPlatformDelegate::GetHostWindowHandle() const {
  return native_window_ ? native_window_->GetHandle()
                        : view_util::GetWindowHandle(GetWindowWidget());
}

views::Widget* CefBrowserPlatformDelegate::GetWindowWidget() const {
  if (native_window_) {
    return native_window_->GetWidget();
  }
  return browser_view_ && browser_view_->root_view()
             ? browser_view_->root_view()->GetWidget()
             : nullptr;
}

CefRefPtr<CefBrowserView> CefBrowserPlatformDelegate::GetBrowserView() const {
  return browser_view_.get();
}

void CefBrowserPlatformDelegate::SetBrowserView(
    CefRefPtr<CefBrowserView> browser_view) {
  DCHECK(IsViewsHosted());
  DCHECK(!browser_view_);
  DCHECK(browser_view);
  browser_view_ =
      static_cast<CefBrowserViewImpl*>(browser_view.get())->GetWeakPtr();
}

void CefBrowserPlatformDelegate::WasResized() {
  content::RenderViewHost* host =
      web_contents_ ? web_contents_->GetRenderViewHost() : nullptr;
  if (host) {
    host->GetWidget()->SynchronizeVisualProperties();
  }
}

void CefBrowserPlatformDelegate::SetFocus(bool focus) {
  if (native_window_) {
    native_window_->SetFocus(focus);
  } else if (focus && browser_view_) {
    browser_view_->RequestFocusSync();
  }
}

void CefBrowserPlatformDelegate::SendCaptureLostEvent() {
  content::RenderViewHost* host =
      web_contents_ ? web_contents_->GetRenderViewHost() : nullptr;
  if (!host) {
    return;
  }
  if (auto* widget = content::RenderWidgetHostImpl::From(host->GetWidget())) {
    widget->LostCapture();
  }
}

void CefBrowserPlatformDelegate::SetAccessibilityState(
    cef_state_t accessibility_state) {
  // Do nothing if state is set to default. It'll be disabled by default and
  // controlled by the command-line flags "force-renderer-accessibility" and
  // "disable-renderer-accessibility".
  if (accessibility_state == STATE_DEFAULT || !web_contents_) {
    return;
  }

  content::SetWebContentsAccessibilityMode(
      web_contents_, accessibility_state == STATE_ENABLED ? ui::kAXModeComplete
                                                          : ui::AXMode());
}

void CefBrowserPlatformDelegate::SendMouseWheelEvent(const CefMouseEvent& event,
                                                     int delta_x,
                                                     int delta_y) {
  if (!web_contents_) {
    return;
  }
  if (!smooth_scroll_) {
    smooth_scroll_ = std::make_unique<CefSmoothScroll>(web_contents_);
  }
  smooth_scroll_->Scroll(event, delta_x, delta_y);
}

void CefBrowserPlatformDelegate::SendVimbrowserBrowserCommandKeyEvent(
    const CefKeyEvent& event) {
  if (!web_contents_) {
    return;
  }
  auto* frame = web_contents_->GetFocusedFrame();
  if (!frame) {
    frame = web_contents_->GetPrimaryMainFrame();
  }
  auto* host = frame ? frame->GetRenderWidgetHost() : nullptr;
  if (!host) {
    return;
  }

  input::NativeWebKeyboardEvent web_event = TranslateWebKeyEvent(event);
  const bool shift = event.modifiers & EVENTFLAG_SHIFT_DOWN;
  web_event.SetModifiers(web_event.GetModifiers() |
                         kVimbrowserBrowserCommandWebModifier |
                         (shift ? kVimbrowserHintNewTabWebModifier : 0));
  const bool ctrl_only = IsCtrlOnly(event);
  if (ctrl_only && (event.windows_key_code == 0x20 || event.character == 0x20 ||
                    event.unmodified_character == 0x20)) {
    web_event.windows_key_code = 0x20;
    web_event.dom_code = static_cast<int>(ui::DomCode::SPACE);
    web_event.dom_key = static_cast<uint32_t>(ui::DomKey::FromCharacter(' '));
    web_event.text[0] = ' ';
    web_event.unmodified_text[0] = ' ';
  }
  if (event.windows_key_code == 'F') {
    SetLetter(web_event, 'F', ui::DomCode::US_F, shift);
  } else if (ctrl_only && event.windows_key_code == 'H') {
    SetLetter(web_event, 'H', ui::DomCode::US_H, /*shift=*/false);
  } else if (ctrl_only && event.windows_key_code == 'L') {
    SetLetter(web_event, 'L', ui::DomCode::US_L, /*shift=*/false);
  }
  web_event.is_browser_shortcut = true;
  host->ForwardKeyboardEvent(web_event);
}

gfx::Point CefBrowserPlatformDelegate::GetScreenPoint(
    const gfx::Point& view,
    bool want_dip_coords) const {
  if (native_window_) {
    return native_window_->GetScreenPoint(view, want_dip_coords);
  }
  gfx::Point screen_point = view;
  if (browser_view_ && browser_view_->root_view()) {
    view_util::ConvertPointToScreen(browser_view_->root_view(), &screen_point,
                                    /*output_pixel_coords=*/!want_dip_coords);
  }
  return screen_point;
}

bool CefBrowserPlatformDelegate::HandleKeyboardEvent(
    const input::NativeWebKeyboardEvent& event) {
  if (native_window_) {
    return native_window_->HandleKeyboardEvent(event);
  }
  // The BrowserView will handle accelerators.
  return browser_view_ && browser_view_->HandleKeyboardEvent(event);
}

std::unique_ptr<CefJavaScriptDialogRunner>
CefBrowserPlatformDelegate::CreateJavaScriptDialogRunner() {
  return native_window_ ? native_window_->CreateJavaScriptDialogRunner()
                        : nullptr;
}

std::unique_ptr<CefMenuRunner> CefBrowserPlatformDelegate::CreateMenuRunner() {
  if (native_window_) {
    return native_window_->CreateMenuRunner();
  }
  return base::WrapUnique<CefMenuRunner>(
      new CefMenuRunnerViews(browser_view_.get()));
}

web_modal::WebContentsModalDialogHost*
CefBrowserPlatformDelegate::GetWebContentsModalDialogHost() const {
  return dialog_helper_.get();
}

gfx::Point CefBrowserPlatformDelegate::GetDialogPosition(
    const gfx::Size& size) const {
  const gfx::Size max_size = GetMaximumDialogSize();
  gfx::Point origin;
  if (browser_view_ && GetWindowWidget()) {
    // Offset relative to the top-level content view.
    origin = browser_view_->root_view()->GetBoundsInScreen().origin();
    view_util::ConvertPointFromScreen(GetWindowWidget()->GetRootView(), &origin,
                                      /*input_pixel_coords=*/false);
  }
  return gfx::Point(origin.x() + (max_size.width() - size.width()) / 2,
                    origin.y() + (max_size.height() - size.height()) / 2);
}

gfx::Size CefBrowserPlatformDelegate::GetMaximumDialogSize() const {
  if (browser_view_ && browser_view_->root_view()) {
    return browser_view_->root_view()->GetBoundsInScreen().size();
  }
  // The dialog should try to fit within the overlay for the web contents.
  return web_contents_ ? web_contents_->GetContainerBounds().size()
                       : gfx::Size();
}

void CefBrowserPlatformDelegate::AttachHelpers() {
  // Install the common security and navigation observers before the first
  // request. Only an actual browser tab gets a history writer. A speculative
  // WebContents may already have the common observers when it is adopted.
  TabHelpers::AttachTabHelpers(web_contents_);
  if (!web_contents_->GetBrowserContext()->IsOffTheRecord()) {
    HistoryTabHelper::CreateForWebContents(web_contents_);
  }
}
