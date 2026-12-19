// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/frame/contents_web_view.h"

#include "base/debug/dump_without_crashing.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/views/frame/web_contents_close_handler.h"
#include "chrome/browser/ui/views/status_bubble_views.h"
#include "components/search/ntp_features.h"
#include "components/web_modal/web_contents_modal_dialog_manager.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_tree_owner.h"
#include "ui/compositor/layer_type.h"
#include "ui/views/view_class_properties.h"

#if defined(USE_AURA)
#include "ui/aura/window.h"
#include "ui/wm/core/window_util.h"
#endif

DEFINE_CLASS_ELEMENT_IDENTIFIER_VALUE(ContentsWebView,
                                      kContentsWebViewElementId);

// vimbrowser: gutted (ContentsWebView::ContentsWebView is never constructed).

ContentsWebView::~ContentsWebView() {
  NOTREACHED();
}

StatusBubbleViews* ContentsWebView::GetStatusBubble() const {
  return {};
}

WebContentsCloseHandler* ContentsWebView::GetWebContentsCloseHandler() const {
  return {};
}

void ContentsWebView::SetBackgroundVisible(bool background_visible) {}

const gfx::RoundedCornersF& ContentsWebView::GetBackgroundRadii() const {
  NOTREACHED();
}

void ContentsWebView::SetBackgroundRadii(const gfx::RoundedCornersF& radii) {}

bool ContentsWebView::GetNeedsNotificationWhenVisibleBoundsChange() const {
  return {};
}

void ContentsWebView::OnVisibleBoundsChanged() {}

void ContentsWebView::OnThemeChanged() {}

void ContentsWebView::OnLetterboxingChanged() {}

void ContentsWebView::SetWebContents(content::WebContents* web_contents) {}

void ContentsWebView::UpdateBackgroundColor() {}

std::unique_ptr<ui::Layer> ContentsWebView::RecreateLayer() {
  return {};
}

void ContentsWebView::CloneWebContentsLayer() {}

void ContentsWebView::DestroyClonedLayer() {}

void ContentsWebView::RenderViewReady() {}

BEGIN_METADATA(ContentsWebView)
END_METADATA

