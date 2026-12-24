// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef STORAGE_BROWSER_FILE_SYSTEM_COPY_OR_MOVE_OPERATION_DELEGATE_H_
#define STORAGE_BROWSER_FILE_SYSTEM_COPY_OR_MOVE_OPERATION_DELEGATE_H_

#include <stdint.h>

#include <map>
#include <memory>

#include "base/component_export.h"
#include "base/functional/callback_forward.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "storage/browser/file_system/recursive_operation_delegate.h"

namespace storage {

class FileStreamReader;
class FileStreamWriter;

// A delegate class for recursive copy or move operations.
class COMPONENT_EXPORT(STORAGE_BROWSER) CopyOrMoveOperationDelegate final
    : public RecursiveOperationDelegate {
 public:
  using CopyOrMoveOptionSet = FileSystemOperation::CopyOrMoveOptionSet;

  enum OperationType { OPERATION_COPY, OPERATION_MOVE };

  CopyOrMoveOperationDelegate(FileSystemContext* file_system_context,
                              const FileSystemURL& src_root,
                              const FileSystemURL& dest_root,
                              OperationType operation_type,
                              CopyOrMoveOptionSet options,
                              StatusCallback callback);

  CopyOrMoveOperationDelegate(const CopyOrMoveOperationDelegate&) = delete;
  CopyOrMoveOperationDelegate& operator=(const CopyOrMoveOperationDelegate&) =
      delete;

  ~CopyOrMoveOperationDelegate() override;

  // RecursiveOperationDelegate overrides:
  void Run() override;
  void RunRecursively() override;
  void ProcessFile(const FileSystemURL& url, StatusCallback callback) override;
  void ProcessDirectory(const FileSystemURL& url,
                        StatusCallback callback) override;
  void PostProcessDirectory(const FileSystemURL& url,
                            StatusCallback callback) override;
  base::WeakPtr<RecursiveOperationDelegate> AsWeakPtr() override;

 protected:
  void OnCancel() override;

 private:
  class StreamCopyOrMoveImpl;

  void DidCopyOrMoveFile(StatusCallback callback,
                         StreamCopyOrMoveImpl* impl,
                         base::File::Error error);
  void DidTryRemoveDestRoot(StatusCallback callback, base::File::Error error);
  void CreateDestDirectory(const FileSystemURL& dest_url,
                           StatusCallback callback);

  void FinishOperation(base::File::Error error);

  FileSystemURL CreateDestURL(const FileSystemURL& src_url) const;

#if DCHECK_IS_ON()
  bool did_run_ = false;
#endif

  const FileSystemURL src_root_;
  const FileSystemURL dest_root_;
  const bool same_file_system_;
  const OperationType operation_type_;
  const CopyOrMoveOptionSet options_;
  StatusCallback callback_;

  std::map<StreamCopyOrMoveImpl*, std::unique_ptr<StreamCopyOrMoveImpl>>
      running_copy_set_;
  base::WeakPtrFactory<CopyOrMoveOperationDelegate> weak_factory_{this};
};

}  // namespace storage

#endif  // STORAGE_BROWSER_FILE_SYSTEM_COPY_OR_MOVE_OPERATION_DELEGATE_H_
