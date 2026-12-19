// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_CHROME_BROWSER_MAIN_H_
#define CHROME_BROWSER_CHROME_BROWSER_MAIN_H_

#include <memory>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "build/build_config.h"
#include "chrome/browser/buildflags.h"
#include "chrome/common/buildflags.h"
#include "content/public/browser/browser_main_parts.h"
#include "content/public/common/result_codes.h"

class BrowserProcessImpl;
class ChromeBrowserMainExtraPartsPerformanceManager;
class ChromeBrowserMainExtraPartsViews;
class ShutdownWatcherHelper;
class VimbrowserHost;
#if BUILDFLAG(IS_MAC)
namespace display {
class ScopedNativeScreen;
}
#endif

class ChromeBrowserMainParts : public content::BrowserMainParts {
 public:
  static std::unique_ptr<content::BrowserMainParts> Create(
      std::unique_ptr<VimbrowserHost> host,
      base::OnceClosure threads_ready_closure);

  ChromeBrowserMainParts(const ChromeBrowserMainParts&) = delete;
  ChromeBrowserMainParts& operator=(const ChromeBrowserMainParts&) = delete;
  ~ChromeBrowserMainParts() override;

 protected:
  ChromeBrowserMainParts();

  // content::BrowserMainParts overrides.
  // These are called in-order by content::BrowserMainLoop.
  int PreEarlyInitialization() override;
  void ToolkitInitialized() override;
  void PreCreateMainMessageLoop() override;
  void PostCreateMainMessageLoop() override;
  int PreCreateThreads() override;
  void PostCreateThreads() override;
  int PreMainMessageLoopRun() override;
  bool ShouldInterceptMainMessageLoopRun() override;
  void OnFirstIdle() override;
  void PostMainMessageLoopRun() override;
  void PostDestroyThreads() override;

  virtual void PreProfileInit();
  void PreBrowserStart();
  virtual void PostBrowserStart();

  // Displays a warning message that we can't find any locale data files.
  virtual void ShowMissingLocaleMessageBox() = 0;

  const base::FilePath& user_data_dir() const {
    return user_data_dir_;
  }

 private:
  friend class ChromeBrowserMainPartsTestApi;

  // Record time from process startup to present time in an UMA histogram.
  void RecordBrowserStartupTime();

  // Calling during PreEarlyInitialization() to complete the remaining tasks
  // after the local state is loaded. Return value is an exit status,
  // RESULT_CODE_NORMAL_EXIT indicates success. If the return value is
  // RESULT_CODE_MISSING_DATA, then |failed_to_load_resource_bundle| indicates
  // if the ResourceBundle couldn't be loaded.
  int OnLocalStateLoaded(bool* failed_to_load_resource_bundle);

  // Methods for Main Message Loop -------------------------------------------

  int PreCreateThreadsImpl();
  int PreMainMessageLoopRunImpl();

  int result_code_ = content::RESULT_CODE_NORMAL_EXIT;

  // Create ShutdownWatcherHelper object for watching jank during shutdown.
  // Please keep |shutdown_watcher| as the first object constructed, and hence
  // it is destroyed last.
  std::unique_ptr<ShutdownWatcherHelper> shutdown_watcher_;

  std::unique_ptr<BrowserProcessImpl> browser_process_;

  // Destruction order matters. Release CEF's global context before tearing
  // down the performance graph, screen and Views delegates.
  base::OnceClosure threads_ready_closure_;
  std::unique_ptr<ChromeBrowserMainExtraPartsViews> views_;
#if BUILDFLAG(IS_MAC)
  std::unique_ptr<display::ScopedNativeScreen> screen_;
#endif
  std::unique_ptr<ChromeBrowserMainExtraPartsPerformanceManager>
      performance_manager_;
  std::unique_ptr<VimbrowserHost> host_;

  // Members needed across shutdown methods.
  bool restart_last_session_ = false;

  base::FilePath user_data_dir_;
};

#endif  // CHROME_BROWSER_CHROME_BROWSER_MAIN_H_
