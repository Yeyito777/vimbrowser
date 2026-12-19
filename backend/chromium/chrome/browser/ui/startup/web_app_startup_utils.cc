// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/startup/web_app_startup_utils.h"

#include <optional>

#include "base/check.h"
#include "base/command_line.h"
#include "base/metrics/histogram_functions.h"
#include "base/notreached.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/startup/infobar_utils.h"
#include "chrome/browser/ui/startup/startup_browser_creator.h"
#include "chrome/browser/ui/startup/startup_browser_creator_impl.h"
#include "chrome/browser/ui/startup/startup_types.h"

namespace web_app::startup {

// vimbrowser: web apps are not built (no WebAppProvider), so --app-id is never
// handled as a web app launch.
bool MaybeHandleWebAppLaunch(const base::CommandLine& command_line,
                             const base::FilePath& cur_dir,
                             Profile* profile,
                             chrome::startup::IsFirstRun is_first_run) {
  return false;
}

void FinalizeWebAppLaunch(std::optional<OpenMode> app_open_mode,
                          const base::CommandLine& command_line,
                          chrome::startup::IsFirstRun is_first_run,
                          BrowserWindowInterface* browser,
                          apps::LaunchContainer container) {
  if (!browser) {
    return;
  }

  OpenMode mode = OpenMode::kUnknown;

  switch (container) {
    case apps::LaunchContainer::kLaunchContainerWindow:
      DCHECK(browser->GetType() == BrowserWindowInterface::TYPE_APP);
      mode = app_open_mode.value_or(OpenMode::kInWindowOther);
      break;
    case apps::LaunchContainer::kLaunchContainerTab:
      DCHECK(browser->GetType() != BrowserWindowInterface::TYPE_APP);
      mode = OpenMode::kInTab;
      break;
    case apps::LaunchContainer::kLaunchContainerPanelDeprecated:
      NOTREACHED();
    case apps::LaunchContainer::kLaunchContainerNone:
      DCHECK(browser->GetType() != BrowserWindowInterface::TYPE_APP);
      break;
  }

  // Log in a histogram the different ways web apps are opened. See
  // OpenMode enum for the values of the buckets.
  base::UmaHistogramEnumeration("WebApp.OpenMode", mode);

  AddInfoBarsIfNecessary(
      browser, browser->GetProfile(), command_line, is_first_run,
      /*is_web_app=*/true, HasPendingUncleanExit(browser->GetProfile()),
      StartupBrowserCreator::WasRestarted());

  StartupBrowserCreatorImpl::MaybeToggleFullscreen(browser);
}

}  // namespace web_app::startup
