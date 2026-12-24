// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_DOWNLOAD_PUBLIC_COMMON_DOWNLOAD_JOB_H_
#define COMPONENTS_DOWNLOAD_PUBLIC_COMMON_DOWNLOAD_JOB_H_

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "components/download/public/common/download_export.h"
#include "components/download/public/common/download_file.h"
#include "components/download/public/common/download_interrupt_reasons.h"

namespace download {

class DownloadItem;

// DownloadJob lives on UI thread, starts and pauses the DownloadFile of a
// DownloadItem and cancels its request.
class COMPONENTS_DOWNLOAD_EXPORT DownloadJob {
 public:
  // Callback to cancel the download request.
  using CancelRequestCallback =
      base::OnceCallback<void(bool /* user_cancel */)>;

  DownloadJob(DownloadItem* download_item,
              CancelRequestCallback cancel_request_callback);

  DownloadJob(const DownloadJob&) = delete;
  DownloadJob& operator=(const DownloadJob&) = delete;

  ~DownloadJob();

  // Download operations.
  // TODO(qinmin): Remove the |callback| and |download_file_| parameter if
  // DownloadJob owns download file.
  void Start(DownloadFile* download_file_,
             DownloadFile::InitializeCallback callback);

  void Cancel(bool user_cancel);
  void Pause();
  void Resume(bool resume_request);

  bool is_paused() const { return is_paused_; }

 private:
  // Callback from file thread when we initialize the DownloadFile.
  void OnDownloadFileInitialized(DownloadFile::InitializeCallback callback,
                                 DownloadInterruptReason result,
                                 int64_t bytes_wasted);

  raw_ptr<DownloadItem> download_item_;

  // Callback to cancel the download, can be null.
  CancelRequestCallback cancel_request_callback_;

  // If the download progress is paused by the user.
  bool is_paused_;

  base::WeakPtrFactory<DownloadJob> weak_ptr_factory_{this};
};

}  // namespace download

#endif  // COMPONENTS_DOWNLOAD_PUBLIC_COMMON_DOWNLOAD_JOB_H_
