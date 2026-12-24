// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/webui/devtools/devtools_ui.h"

#include "base/command_line.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "build/util/chromium_git_revision.h"
#include "chrome/browser/devtools/devtools_availability_checker.h"
#include "chrome/browser/devtools/url_constants.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/webui/devtools/devtools_ui_data_source.h"
#include "chrome/common/chrome_switches.h"
#include "chrome/common/url_constants.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/url_data_source.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_ui.h"
#include "content/public/common/bindings_policy.h"

// static
GURL DevToolsUI::GetRemoteBaseURL() {
  return GURL(base::StringPrintf("%s%s/%s/", kRemoteFrontendBase,
                                 kRemoteFrontendPath, CHROMIUM_GIT_REVISION));
}

DevToolsUI::DevToolsUI(content::WebUI* web_ui)
    : WebUIController(web_ui), bindings_(web_ui->GetWebContents()) {
  web_ui->SetBindings(content::BindingsPolicySet());
  content::BrowserContext* browser_context =
      web_ui->GetWebContents()->GetBrowserContext();
  if (IsInspectionAllowed(Profile::FromBrowserContext(browser_context),
                          static_cast<content::WebContents*>(nullptr))) {
    auto factory = browser_context->GetDefaultStoragePartition()
                       ->GetURLLoaderFactoryForBrowserProcess();
    content::URLDataSource::Add(
        browser_context,
        std::make_unique<DevToolsDataSource>(std::move(factory)));
  }
}

DevToolsUI::~DevToolsUI() = default;
