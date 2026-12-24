// Copyright 2015 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/browser/native/native_host_window.h"

#import <Cocoa/Cocoa.h>

#include <utility>

#include "base/apple/scoped_nsautorelease_pool.h"
#include "base/check.h"
#include "base/memory/ptr_util.h"
#include "cef/include/internal/cef_types_mac.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/native/javascript_dialog_runner_mac.h"
#include "cef/libcef/browser/native/menu_runner_mac.h"
#include "components/input/native_web_keyboard_event.h"
#include "content/browser/renderer_host/render_widget_host_view_mac.h"
#include "content/public/browser/web_contents.h"
#include "ui/display/screen.h"
#include "ui/gfx/geometry/rect.h"

// Wrapper NSView for the native view. Necessary to destroy the browser when
// the view is deleted.
@interface CefBrowserHostView : NSView {
 @private
  CefBrowserHostBase* browser_;  // weak
}

@property(nonatomic, assign) CefBrowserHostBase* browser;

@end

@implementation CefBrowserHostView

@synthesize browser = browser_;

- (void)dealloc {
  if (browser_) {
    // Force the browser to be destroyed and release the reference added in
    // CreateHostWindow().
    browser_->WindowDestroyed();
  }
}

@end

// Receives notifications from the browser window. Will delete itself when done.
@interface CefNativeHostWindowDelegate : NSObject <NSWindowDelegate> {
 @private
  CefBrowserHostBase* browser_;  // weak
  NSWindow* __strong window_;
}
- (id)initWithWindow:(NSWindow*)window andBrowser:(CefBrowserHostBase*)browser;
@end

@implementation CefNativeHostWindowDelegate

- (id)initWithWindow:(NSWindow*)window andBrowser:(CefBrowserHostBase*)browser {
  if (self = [super init]) {
    window_ = window;
    browser_ = browser;
  }
  return self;
}

- (void)dealloc {
  [[NSNotificationCenter defaultCenter] removeObserver:self];
}

- (BOOL)windowShouldClose:(id)window {
  if (browser_ && !browser_->TryCloseBrowser()) {
    // Cancel the close.
    return NO;
  }

  // For an NSWindow object, the default is to be released on |close|. We
  // instead want it to remain valid until all strong references are released
  // via |cleanup:| and |BrowserDestroyed|.
  ((NSWindow*)window).releasedWhenClosed = NO;

  // Clean ourselves up after clearing the stack of anything that might have the
  // window on it.
  [self performSelectorOnMainThread:@selector(cleanup:)
                         withObject:window
                      waitUntilDone:NO];

  // Allow the close.
  return YES;
}

- (void)cleanup:(id)window {
  [window_ setDelegate:nil];
  window_ = nil;
}

@end

namespace {

constexpr int kDefaultHeight = 750;
constexpr int kDefaultWidth = 750;
constexpr NSWindowStyleMask kDefaultStyleMask =
    NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
    NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;

// Keep the frame bounds inside the display work area.
NSRect ClampNSBoundsToWorkArea(const NSRect& frame_bounds,
                               const gfx::Rect& display_bounds,
                               const gfx::Rect& work_area) {
  NSRect bounds = frame_bounds;

  // Convert from DIP coordinates (top-left origin) to macOS coordinates
  // (bottom-left origin).
  const int work_area_y =
      display_bounds.height() - work_area.height() - work_area.y();

  if (bounds.size.width > work_area.width()) {
    bounds.size.width = work_area.width();
  }
  if (bounds.size.height > work_area.height()) {
    bounds.size.height = work_area.height();
  }

  if (bounds.origin.x < work_area.x()) {
    bounds.origin.x = work_area.x();
  } else if (bounds.origin.x + bounds.size.width >=
             work_area.x() + work_area.width()) {
    bounds.origin.x = work_area.x() + work_area.width() - bounds.size.width;
  }

  if (bounds.origin.y < work_area_y) {
    bounds.origin.y = work_area_y;
  } else if (bounds.origin.y + bounds.size.height >=
             work_area_y + work_area.height()) {
    bounds.origin.y = work_area_y + work_area.height() - bounds.size.height;
  }

  return bounds;
}

// Get frame and content area rects matching the input DIP screen bounds. The
// resulting window frame will be kept inside the closest display work area. If
// |input_content_bounds| is true the input size is used for the content area
// and the input origin is used for the frame. Otherwise, both input size and
// origin are used for the frame.
void GetNSBoundsInDisplay(const gfx::Rect& dip_bounds,
                          bool input_content_bounds,
                          NSWindowStyleMask style_mask,
                          NSRect& frame_rect,
                          NSRect& content_rect) {
  // Identify the closest display.
  const auto display = display::Screen::Get()->GetDisplayMatching(dip_bounds);
  const auto& display_bounds = display.bounds();
  const auto& display_work_area = display.work_area();

  // Convert from DIP coordinates (top-left origin) to macOS coordinates
  // (bottom-left origin).
  NSRect requested_rect = NSMakeRect(dip_bounds.x(), dip_bounds.y(),
                                     dip_bounds.width(), dip_bounds.height());
  requested_rect.origin.y = display_bounds.height() -
                            requested_rect.size.height -
                            requested_rect.origin.y;

  // Calculate the equivalent frame and content bounds.
  if (input_content_bounds) {
    // Compute frame rect from content rect. Keep the requested origin.
    content_rect = requested_rect;
    frame_rect = [NSWindow frameRectForContentRect:content_rect
                                         styleMask:style_mask];
    frame_rect.origin = requested_rect.origin;
  } else {
    // Compute content rect from frame rect.
    frame_rect = requested_rect;
    content_rect = [NSWindow contentRectForFrameRect:frame_rect
                                           styleMask:style_mask];
  }

  // Keep the frame inside the display work area.
  const NSRect new_frame_rect =
      ClampNSBoundsToWorkArea(frame_rect, display_bounds, display_work_area);
  if (!NSEqualRects(frame_rect, new_frame_rect)) {
    frame_rect = new_frame_rect;
    content_rect = [NSWindow contentRectForFrameRect:frame_rect
                                           styleMask:style_mask];
  }
}

}  // namespace

// Keeps the Objective-C member out of the C++ callers of the header.
struct CefNativeHostWindow::Delegate {
  CefNativeHostWindowDelegate* __strong window_delegate = nil;
};

// static
std::unique_ptr<CefNativeHostWindow> CefNativeHostWindow::Create(
    const CefWindowInfo& info) {
  return base::WrapUnique(new CefNativeHostWindow(info));
}

CefNativeHostWindow::CefNativeHostWindow(const CefWindowInfo& info)
    : info_(info), delegate_(std::make_unique<Delegate>()) {}

CefNativeHostWindow::~CefNativeHostWindow() = default;

bool CefNativeHostWindow::CreateHostWindow(
    CefBrowserHostBase* browser,
    content::WebContents* web_contents,
    SkColor background_color,
    base::RepeatingClosure on_bounds_changed) {
  web_contents_ = web_contents;
  base::apple::ScopedNSAutoreleasePool autorelease_pool;

  NSWindow* new_window = nil;

  NSView* parent_view = CAST_CEF_WINDOW_HANDLE_TO_NSVIEW(info_.parent_view);
  NSRect browser_view_rect = NSMakeRect(
      info_.bounds.x, info_.bounds.y, info_.bounds.width, info_.bounds.height);

  if (parent_view == nil) {
    // TODO(port): If no x,y position is specified the window will always appear
    // in the upper-left corner. Maybe there's a better default place to put it?
    const gfx::Rect dip_bounds(
        info_.bounds.x, info_.bounds.y,
        info_.bounds.width <= 0 ? kDefaultWidth : info_.bounds.width,
        info_.bounds.height <= 0 ? kDefaultHeight : info_.bounds.height);

    // Calculate the equivalent frame and content area bounds.
    NSRect frame_rect, content_rect;
    GetNSBoundsInDisplay(dip_bounds, /*input_content_bounds=*/true,
                         kDefaultStyleMask, frame_rect, content_rect);

    // Create a new window.
    new_window = [[NSWindow alloc] initWithContentRect:content_rect
                                             styleMask:kDefaultStyleMask
                                               backing:NSBackingStoreBuffered
                                                 defer:NO];

    // Create the delegate for control and browser window events.
    // Add a reference that will be released in BrowserDestroyed().
    delegate_->window_delegate =
        [[CefNativeHostWindowDelegate alloc] initWithWindow:new_window
                                                 andBrowser:browser];
    [new_window setDelegate:delegate_->window_delegate];

    parent_view = [new_window contentView];
    browser_view_rect = [parent_view bounds];

    info_.parent_view = CAST_NSVIEW_TO_CEF_WINDOW_HANDLE(parent_view);

    // Make the content view for the window have a layer. This will make all
    // sub-views have layers. This is necessary to ensure correct layer
    // ordering of all child views and their layers.
    [parent_view setWantsLayer:YES];

    // Place the window at the target point. This is required for proper
    // placement if the point is on a secondary display.
    [new_window setFrameOrigin:frame_rect.origin];
  }

  created_ = true;

  // Add a reference that will be released in BrowserDestroyed().
  browser->AddRef();

  // Create the browser view.
  CefBrowserHostView* browser_view =
      [[CefBrowserHostView alloc] initWithFrame:browser_view_rect];
  browser_view.browser = browser;
  [parent_view addSubview:browser_view];
  [browser_view setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
  [browser_view setNeedsDisplay:YES];

  // Parent the WebContents to the browser view.
  const NSRect bounds = [browser_view bounds];
  NSView* native_view = web_contents->GetNativeView().GetNativeNSView();
  [browser_view addSubview:native_view];
  [native_view setFrame:bounds];
  [native_view setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
  [native_view setNeedsDisplay:YES];

  info_.view = CAST_NSVIEW_TO_CEF_WINDOW_HANDLE(browser_view);

  if (new_window != nil && !info_.hidden) {
    // Show the window.
    [new_window makeKeyAndOrderFront:nil];
  }

  return true;
}

void CefNativeHostWindow::CloseHostWindow() {
  NSView* nsview = CAST_CEF_WINDOW_HANDLE_TO_NSVIEW(info_.view);
  if (nsview != nil) {
    [[nsview window] performSelectorOnMainThread:@selector(performClose:)
                                      withObject:nil
                                   waitUntilDone:NO];
  }
}

void CefNativeHostWindow::WebContentsDestroyed() {
  web_contents_ = nullptr;
}

void CefNativeHostWindow::BrowserDestroyed(CefBrowserHostBase* browser) {
  if (std::exchange(created_, false)) {
    // Release the references added in CreateHostWindow().
    delegate_->window_delegate = nil;
    browser->Release();
  }
}

views::Widget* CefNativeHostWindow::GetWidget() const {
  // The page sits directly in an NSView.
  return nullptr;
}

void CefNativeHostWindow::SetFocus(bool focus) {
  auto* view = web_contents_ ? static_cast<content::RenderWidgetHostViewMac*>(
                                   web_contents_->GetRenderWidgetHostView())
                             : nullptr;
  if (view) {
    view->SetActive(focus);

    if (focus) {
      // Give keyboard focus to the native view.
      NSView* nsview = web_contents_->GetContentNativeView().GetNativeNSView();
      DCHECK([nsview canBecomeKeyView]);
      [[nsview window] makeFirstResponder:nsview];
    }
  }
}

void CefNativeHostWindow::SetBounds(const gfx::Rect& bounds) {
  NSView* view = CAST_CEF_WINDOW_HANDLE_TO_NSVIEW(info_.view);
  if (!view) {
    info_.bounds = {bounds.x(), bounds.y(), bounds.width(), bounds.height()};
  } else if (NSWindow* window = [view window]) {
    NSRect frame_rect, content_rect;
    GetNSBoundsInDisplay(bounds, /*input_content_bounds=*/false,
                         [window styleMask], frame_rect, content_rect);
    [window setFrame:frame_rect display:YES];
  }
}

gfx::Point CefNativeHostWindow::GetScreenPoint(const gfx::Point& view,
                                               bool want_dip_coords) const {
  // Mac always operates in DIP coordinates so |want_dip_coords| is ignored.
  NSView* nsview = CAST_CEF_WINDOW_HANDLE_TO_NSVIEW(info_.parent_view);
  if (nsview) {
    NSRect bounds = [nsview bounds];
    NSPoint view_pt = {static_cast<CGFloat>(view.x()),
                       bounds.size.height - static_cast<CGFloat>(view.y())};
    NSPoint window_pt = [nsview convertPoint:view_pt toView:nil];
    NSPoint screen_pt = [[nsview window] convertPointToScreen:window_pt];
    return gfx::Point(screen_pt.x, screen_pt.y);
  }
  return gfx::Point();
}

bool CefNativeHostWindow::HandleKeyboardEvent(
    const input::NativeWebKeyboardEvent& event) {
  // Give the top level menu equivalents a chance to handle the event.
  NSEvent* ns_event = event.os_event.Get();
  if (ns_event.type == NSEventTypeKeyDown) {
    return [[NSApp mainMenu] performKeyEquivalent:ns_event];
  }
  return false;
}

std::unique_ptr<CefJavaScriptDialogRunner>
CefNativeHostWindow::CreateJavaScriptDialogRunner() {
  return base::WrapUnique<CefJavaScriptDialogRunner>(
      new CefJavaScriptDialogRunnerMac);
}

std::unique_ptr<CefMenuRunner> CefNativeHostWindow::CreateMenuRunner() {
  return base::WrapUnique<CefMenuRunner>(new CefMenuRunnerMac);
}
