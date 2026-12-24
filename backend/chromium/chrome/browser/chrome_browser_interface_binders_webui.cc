// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/chrome_browser_interface_binders_webui.h"

#include "base/functional/bind.h"
#include "chrome/browser/ui/webui/chrome_urls/chrome_urls_ui.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_ui_browser_interface_broker_registry.h"
#include "content/public/browser/web_ui_controller_interface_binder.h"
#include "mojo/public/cpp/bindings/binder_map.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "ui/webui/color_change_listener/color_change_handler.h"
#include "ui/webui/resources/cr_components/color_change_listener/color_change_listener.mojom.h"

// vimbrowser: only the chrome:// pages registered in chrome_web_ui_configs.cc
// exist, and chrome://chrome-urls is the only one of them that uses Mojo. The
// interfaces Chrome makes available to every WebUI stay registered.

namespace chrome::internal {

namespace {

void BindColorChangeListener(
    content::RenderFrameHost* frame_host,
    mojo::PendingReceiver<color_change_listener::mojom::PageHandler>
        pending_receiver) {
  auto* color_change_handler =
      ui::ColorChangeHandler::GetOrCreateForCurrentDocument(frame_host);
  color_change_handler->Bind(std::move(pending_receiver));
}

}  // namespace

void PopulateChromeWebUIFrameBinders(
    mojo::BinderMapWithContext<content::RenderFrameHost*>* map) {
  content::RegisterWebUIControllerInterfaceBinder<
      chrome_urls::mojom::PageHandlerFactory, chrome_urls::ChromeUrlsUI>(map);

  map->Add<color_change_listener::mojom::PageHandler>(&BindColorChangeListener);
}

void PopulateTrustedChromeWebUIFrameInterfaceBrokers(
    content::WebUIBrowserInterfaceBrokerRegistry& registry) {
  registry.AddGlobal<color_change_listener::mojom::PageHandler>(
      base::BindRepeating(&BindColorChangeListener));
}

void PopulateUntrustedChromeWebUIFrameInterfaceBrokers(
    content::WebUIBrowserInterfaceBrokerRegistry& registry) {
  registry.AddGlobal<color_change_listener::mojom::PageHandler>(
      base::BindRepeating(&BindColorChangeListener));
}

}  // namespace chrome::internal
