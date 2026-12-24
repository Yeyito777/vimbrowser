// Copyright 2020 The Chromium Embedded Framework Authors.
// Portions copyright 2014 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/browser/main_runner.h"

#include "base/base_switches.h"
#include "base/command_line.h"
#include "base/debug/debugger.h"
#include "base/memory/raw_ptr.h"
#include "base/run_loop.h"
#include "cef/libcef/browser/chrome/chrome_content_browser_client_cef.h"
#include "components/crash/core/app/crashpad_buildflags.h"
#if BUILDFLAG(VIMBROWSER_CRASHPAD)
#include "cef/libcef/browser/crashpad_runner.h"
#endif
#include "cef/libcef/browser/thread_util.h"
#include "cef/libcef/common/app_manager.h"
#include "cef/libcef/common/cef_switches.h"
#include "chrome/browser/browser_process_impl.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/common/chrome_result_codes.h"
#include "components/crash/core/app/crash_switches.h"
#include "components/keep_alive_registry/keep_alive_types.h"
#include "content/app/content_main_runner_impl.h"
#include "content/browser/scheduler/browser_task_executor.h"
#include "content/public/app/content_main.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/common/content_switches.h"


bool CefMainRunner::Initialize(CefSettings* settings,
                               CefRefPtr<CefApp> application,
                               const CefMainArgs& args,
                               void* windows_sandbox_info,
                               bool* initialized,
                               base::OnceClosure context_initialized) {
  settings_ = settings;
  application_ = application;

  exit_code_ =
      ContentMainInitialize(args, windows_sandbox_info, &settings->no_sandbox,
#if BUILDFLAG(IS_POSIX) && !BUILDFLAG(IS_ANDROID)
                            settings->disable_signal_handlers
#else
                            false
#endif
      );
  if (exit_code_ >= 0) {
    LOG(ERROR) << "ContentMainInitialize failed with exit code " << exit_code_;
    return false;
  }

  exit_code_ = ContentMainRun(initialized, std::move(context_initialized));
  if (exit_code_ != content::RESULT_CODE_NORMAL_EXIT) {
    // Some exit codes are used to exit early, but are otherwise a normal
    // result. Don't log for those codes.
    if (!IsNormalResultCode(static_cast<ResultCode>(exit_code_))) {
      LOG(ERROR) << "ContentMainRun failed with exit code " << exit_code_;
    }
    return false;
  }

  initialized_ = true;
  return true;
}

void CefMainRunner::Shutdown(base::OnceClosure shutdown_on_ui_thread,
                             base::OnceClosure finalize_shutdown) {
  // Main thread and UI thread are the same.
  StartShutdownOnUIThread(std::move(shutdown_on_ui_thread));

  // |browser_runner_| may be nullptr when shutting down after early exit.
  if (browser_runner_) {
    browser_runner_->Shutdown();
    browser_runner_.reset();
  }

  FinishShutdownOnUIThread();

  // Shut down the content runner.
  content::ContentMainShutdown(main_runner_.get());

  main_runner_.reset();

  std::move(finalize_shutdown).Run();

  main_delegate_.reset();
  keep_alive_.reset();
  settings_ = nullptr;
  application_ = nullptr;
}

void CefMainRunner::RunMessageLoop() {
  base::RunLoop run_loop;

  DCHECK(quit_callback_.is_null());
  quit_callback_ = run_loop.QuitClosure();

  // May be nullptr if content::ContentMainRun exits early.
  if (g_browser_process) {
    // The ScopedKeepAlive instance triggers shutdown logic when released on the
    // UI thread before terminating the message loop (e.g. from
    // CefQuitMessageLoop).
    keep_alive_ = std::make_unique<ScopedKeepAlive>(
        KeepAliveOrigin::APP_CONTROLLER, KeepAliveRestartOption::DISABLED);

    // The QuitClosure will be executed from BrowserProcessImpl::Unpin() via
    // KeepAliveRegistry when the last ScopedKeepAlive is released.
    // ScopedKeepAlives are also held by Browser objects.
    static_cast<BrowserProcessImpl*>(g_browser_process)
        ->SetQuitClosure(run_loop.QuitClosure());
  }

  // Blocks until QuitMessageLoop() is called.
  run_loop.Run();
}

void CefMainRunner::QuitMessageLoop() {
  if (!quit_callback_.is_null()) {
    if (HandleMainMessageLoopQuit()) {
      return;
    }
    std::move(quit_callback_).Run();
  }
}

// static
NO_STACK_PROTECTOR
int CefMainRunner::RunAsHelperProcess(const CefMainArgs& args,
                                      CefRefPtr<CefApp> application,
                                      void* windows_sandbox_info) {
  base::CommandLine command_line(base::CommandLine::NO_PROGRAM);
  command_line.InitFromArgv(args.argc, args.argv);

  // Wait for the debugger as early in process initialization as possible.
  if (command_line.HasSwitch(switches::kWaitForDebugger)) {
    base::debug::WaitForDebugger(60, true);
  }

  // If no process type is specified then it represents the browser process and
  // we do nothing.
  if (!command_line.HasSwitch(switches::kProcessType)) {
    return -1;
  }

  const std::string& process_type =
      command_line.GetSwitchValueASCII(switches::kProcessType);
  if (process_type.empty()) {
    // Early exit on invalid process type.
    return CEF_RESULT_CODE_BAD_PROCESS_TYPE;
  }

#if BUILDFLAG(VIMBROWSER_CRASHPAD)
  if (process_type == crash_reporter::switches::kCrashpadHandler) {
    return crashpad_runner::RunAsCrashpadHandler(command_line);
  }
#endif

  auto main_delegate = std::make_unique<ChromeMainDelegateCef>(
      /*runner=*/nullptr, /*settings=*/nullptr, application);
  BeforeMainInitialize(args);

  // Execute the secondary process.
  content::ContentMainParams main_params(main_delegate.get());
  main_params.argc = args.argc;
  main_params.argv = const_cast<const char**>(args.argv);
  return content::ContentMain(std::move(main_params));
}

int CefMainRunner::ContentMainInitialize(const CefMainArgs& args,
                                         void* windows_sandbox_info,
                                         int* no_sandbox,
                                         bool disable_signal_handlers) {
  BeforeMainInitialize(args);

  main_delegate_ =
      std::make_unique<ChromeMainDelegateCef>(this, settings_, application_);

  // Initialize the content runner.
  main_runner_ = content::ContentMainRunner::Create();
  content::ContentMainParams main_params(main_delegate_.get());

  main_params.argc = args.argc;
  main_params.argv = const_cast<const char**>(args.argv);

#if BUILDFLAG(IS_POSIX) && !BUILDFLAG(IS_ANDROID)
  main_params.disable_signal_handlers = disable_signal_handlers;
#endif

  return content::ContentMainInitialize(std::move(main_params),
                                        main_runner_.get());
}

int CefMainRunner::ContentMainRun(bool* initialized,
                                  base::OnceClosure context_initialized) {
  *initialized = true;
  const int exit_code = content::ContentMainRun(main_runner_.get());

  if (exit_code == content::RESULT_CODE_NORMAL_EXIT) {
    // content::ContentMainRun was successful and we're not exiting early.
    std::move(context_initialized).Run();
  } else {
    // content::ContentMainRun exited early. Reset initialized state.
    *initialized = false;
  }

  return exit_code;
}

// static
void CefMainRunner::BeforeMainInitialize(const CefMainArgs& args) {
  base::CommandLine::Init(args.argc, args.argv);
}

bool CefMainRunner::HandleMainMessageLoopQuit() {
  // No Chrome window closes for an Alloy tab. Start configured profile
  // cleanup once, before dropping the keep-alive that lets the UI loop quit.
  // The remover takes its own keep-alive until the asynchronous work finishes.
  if (initialized_ && keep_alive_) {
    g_browser_process->profile_manager()->ClearBrowsingDataOnExit();
  }
  keep_alive_.reset();

  // If we're initialized it means that the BrowserProcessImpl was created and
  // registered as a KeepAliveStateObserver, in which case we wait for all
  // Chrome browser windows to exit. Otherwise, continue with direct execution
  // of the QuitClosure() in QuitMessageLoop.
  return initialized_;
}

int CefMainRunner::RunMainProcess(
    content::MainFunctionParams main_function_params) {
  // Use our own browser process runner.
  browser_runner_ = content::BrowserMainRunner::Create();

  // Initialize browser process state. Results in a call to
  // PreBrowserMain() which creates the UI message loop.
  const int exit_code =
      browser_runner_->Initialize(std::move(main_function_params));
  if (exit_code >= 0) {
    return exit_code;
  }

  return 0;
}

void CefMainRunner::StartShutdownOnUIThread(
    base::OnceClosure shutdown_on_ui_thread) {
  // |initialized_| will be false if shutting down after early exit.
  if (initialized_) {
    CEF_REQUIRE_UIT();

    // Execute all pending tasks now before proceeding with shutdown. Otherwise,
    // objects bound to tasks and released at the end of shutdown via
    // BrowserTaskExecutor::Shutdown may attempt to access other objects that
    // have already been destroyed (for example, if teardown results in a call
    // to RenderProcessHostImpl::Cleanup).
    content::BrowserTaskExecutor::RunAllPendingTasksOnThreadForTesting(
        content::BrowserThread::UI);
    content::BrowserTaskExecutor::RunAllPendingTasksOnThreadForTesting(
        content::BrowserThread::IO);
  }

  std::move(shutdown_on_ui_thread).Run();
  BeforeUIThreadShutdown();
}

void CefMainRunner::FinishShutdownOnUIThread() {
  static_cast<content::ContentMainRunnerImpl*>(main_runner_.get())
      ->ShutdownOnUIThread();
}

void CefMainRunner::BeforeUIThreadShutdown() {
  // |initialized_| will be false if shutting down after early exit.
  if (initialized_) {
    static_cast<ChromeContentBrowserClientCef*>(
        CefAppManager::Get()->GetContentClient()->browser())
        ->CleanupOnUIThread();
  }
  main_delegate_->CleanupOnUIThread();
}
