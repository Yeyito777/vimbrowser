// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/media/webrtc/webrtc_log_util.h"


#include "base/functional/bind.h"
#include "base/task/thread_pool.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "components/webrtc_logging/browser/log_cleanup.h"
#include "components/webrtc_logging/browser/text_log_list.h"
#include "content/public/browser/browser_thread.h"

// static
void WebRtcLogUtil::DeleteOldWebRtcLogFilesForLoadedProfiles() {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);

  // The saved profile list can contain stale paths and dormant identities.
  for (auto* profile : g_browser_process->profile_manager()->GetLoadedProfiles()) {
    base::ThreadPool::PostTask(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
        base::BindOnce(&webrtc_logging::DeleteOldWebRtcLogFiles,
                       webrtc_logging::TextLogList::
                           GetWebRtcLogDirectoriesForBrowserContextPath(
                               profile->GetPath())));
  }
}
