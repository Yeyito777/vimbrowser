// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "storage/browser/file_system/copy_or_move_operation_delegate.h"

#include <cstdint>
#include <memory>
#include <tuple>
#include <utility>

#include "base/files/file.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "net/base/io_buffer.h"
#include "net/base/net_errors.h"
#include "storage/browser/file_system/file_observers.h"
#include "storage/browser/file_system/file_stream_reader.h"
#include "storage/browser/file_system/file_stream_writer.h"
#include "storage/browser/file_system/file_system_backend.h"
#include "storage/browser/file_system/file_system_context.h"
#include "storage/browser/file_system/file_system_operation.h"
#include "storage/browser/file_system/file_system_operation_runner.h"
#include "storage/browser/file_system/file_system_url.h"
#include "storage/common/file_system/file_system_util.h"

namespace storage {

namespace {

// The size of buffer for StreamCopyHelper.
constexpr int kReadBufferSize = 32768;

// Copies a file by reader and writer streams.
class StreamCopyHelper {
 public:
  using StatusCallback = CopyOrMoveOperationDelegate::StatusCallback;

  StreamCopyHelper(std::unique_ptr<FileStreamReader> reader,
                   std::unique_ptr<FileStreamWriter> writer)
      : reader_(std::move(reader)),
        writer_(std::move(writer)),
        io_buffer_(
            base::MakeRefCounted<net::IOBufferWithSize>(kReadBufferSize)) {}

  StreamCopyHelper(const StreamCopyHelper&) = delete;
  StreamCopyHelper& operator=(const StreamCopyHelper&) = delete;

  void Run(StatusCallback callback) {
    DCHECK(callback);
    DCHECK(!completion_callback_);

    completion_callback_ = std::move(callback);
    Read();
  }

  // Requests cancelling. After the cancelling is done, |callback| passed to
  // Run will be called.
  void Cancel() { cancel_requested_ = true; }

 private:
  // Reads the content from the |reader_|.
  void Read() {
    int result = reader_->Read(
        io_buffer_.get(), io_buffer_->size(),
        base::BindOnce(&StreamCopyHelper::DidRead, weak_factory_.GetWeakPtr()));
    if (result != net::ERR_IO_PENDING) {
      DidRead(result);
    }
  }

  void DidRead(int result) {
    if (cancel_requested_) {
      std::move(completion_callback_).Run(base::File::FILE_ERROR_ABORT);
      return;
    }

    if (result < 0) {
      std::move(completion_callback_).Run(NetErrorToFileError(result));
      return;
    }

    if (result == 0) {
      // Here is the EOF.
      std::move(completion_callback_).Run(base::File::FILE_OK);
      return;
    }

    Write(base::MakeRefCounted<net::DrainableIOBuffer>(io_buffer_, result));
  }

  // Writes the content in |buffer| to |writer_|.
  void Write(scoped_refptr<net::DrainableIOBuffer> buffer) {
    DCHECK_GT(buffer->BytesRemaining(), 0);

    int result =
        writer_->Write(buffer.get(), buffer->BytesRemaining(),
                       base::BindOnce(&StreamCopyHelper::DidWrite,
                                      weak_factory_.GetWeakPtr(), buffer));
    if (result != net::ERR_IO_PENDING) {
      DidWrite(buffer, result);
    }
  }

  void DidWrite(scoped_refptr<net::DrainableIOBuffer> buffer, int result) {
    if (cancel_requested_) {
      std::move(completion_callback_).Run(base::File::FILE_ERROR_ABORT);
      return;
    }

    if (result < 0) {
      std::move(completion_callback_).Run(NetErrorToFileError(result));
      return;
    }

    buffer->DidConsume(result);

    if (buffer->BytesRemaining() > 0) {
      Write(buffer);
      return;
    }

    Read();
  }

  std::unique_ptr<FileStreamReader> reader_;
  std::unique_ptr<FileStreamWriter> writer_;
  StatusCallback completion_callback_;
  scoped_refptr<net::IOBufferWithSize> io_buffer_;
  bool cancel_requested_ = false;
  base::WeakPtrFactory<StreamCopyHelper> weak_factory_{this};
};

}  // namespace

// Copies a file, or moves it to another file system, with a stream reader and
// writer.
class CopyOrMoveOperationDelegate::StreamCopyOrMoveImpl {
 public:
  StreamCopyOrMoveImpl(FileSystemOperationRunner* operation_runner,
                       FileSystemContext* file_system_context,
                       OperationType operation_type,
                       const FileSystemURL& src_url,
                       const FileSystemURL& dest_url,
                       CopyOrMoveOptionSet options,
                       std::unique_ptr<FileStreamReader> reader,
                       std::unique_ptr<FileStreamWriter> writer)
      : operation_runner_(operation_runner),
        file_system_context_(file_system_context),
        operation_type_(operation_type),
        src_url_(src_url),
        dest_url_(dest_url),
        options_(options),
        reader_(std::move(reader)),
        writer_(std::move(writer)) {}

  StreamCopyOrMoveImpl(const StreamCopyOrMoveImpl&) = delete;
  StreamCopyOrMoveImpl& operator=(const StreamCopyOrMoveImpl&) = delete;

  void Run(StatusCallback callback) {
    // Reader can be created even if the entry does not exist or the entry is
    // a directory. To check errors before destination file creation,
    // check metadata first.
    operation_runner_->GetMetadata(
        src_url_,
        {storage::FileSystemOperation::GetMetadataField::kIsDirectory,
         storage::FileSystemOperation::GetMetadataField::kLastModified},
        base::BindOnce(&StreamCopyOrMoveImpl::RunAfterGetMetadataForSource,
                       weak_factory_.GetWeakPtr(), std::move(callback)));
  }

  void Cancel() {
    cancel_requested_ = true;
    if (copy_helper_)
      copy_helper_->Cancel();
  }

 private:
  void NotifyOnStartUpdate(const FileSystemURL& url) {
    if (file_system_context_->GetUpdateObservers(url.type())) {
      file_system_context_->GetUpdateObservers(url.type())
          ->Notify(&FileUpdateObserver::OnStartUpdate, url);
    }
  }

  void NotifyOnModifyFile(const FileSystemURL& url) {
    if (file_system_context_->GetChangeObservers(url.type())) {
      file_system_context_->GetChangeObservers(url.type())
          ->Notify(&FileChangeObserver::OnModifyFile, url);
    }
  }

  void NotifyOnEndUpdate(const FileSystemURL& url) {
    if (file_system_context_->GetUpdateObservers(url.type())) {
      file_system_context_->GetUpdateObservers(url.type())
          ->Notify(&FileUpdateObserver::OnEndUpdate, url);
    }
  }

  void RunAfterGetMetadataForSource(StatusCallback callback,
                                    base::File::Error error,
                                    const base::File::Info& file_info) {
    if (cancel_requested_)
      error = base::File::FILE_ERROR_ABORT;

    if (error != base::File::FILE_OK) {
      std::move(callback).Run(error);
      return;
    }

    if (file_info.is_directory) {
      // If not a directory, failed with appropriate error code.
      std::move(callback).Run(base::File::FILE_ERROR_NOT_A_FILE);
      return;
    }

    // To use FileStreamWriter, we need to ensure the destination file exists.
    operation_runner_->CreateFile(
        dest_url_, true /* exclusive */,
        base::BindOnce(&StreamCopyOrMoveImpl::RunAfterCreateFileForDestination,
                       weak_factory_.GetWeakPtr(), std::move(callback),
                       file_info.last_modified));
  }

  void RunAfterCreateFileForDestination(StatusCallback callback,
                                        const base::Time& last_modified,
                                        base::File::Error error) {
    if (cancel_requested_)
      error = base::File::FILE_ERROR_ABORT;
    // This conversion is to return the consistent status code with
    // FileSystemFileUtil::Copy.
    if (error == base::File::FILE_ERROR_NOT_A_FILE)
      error = base::File::FILE_ERROR_INVALID_OPERATION;

    if (error != base::File::FILE_OK &&
        error != base::File::FILE_ERROR_EXISTS) {
      std::move(callback).Run(error);
      return;
    }

    if (error == base::File::FILE_ERROR_EXISTS) {
      operation_runner_->Truncate(
          dest_url_, 0 /* length */,
          base::BindOnce(&StreamCopyOrMoveImpl::RunAfterTruncateForDestination,
                         weak_factory_.GetWeakPtr(), std::move(callback),
                         last_modified));
      return;
    }
    RunAfterTruncateForDestination(std::move(callback), last_modified,
                                   base::File::FILE_OK);
  }

  void RunAfterTruncateForDestination(StatusCallback callback,
                                      const base::Time& last_modified,
                                      base::File::Error error) {
    if (cancel_requested_)
      error = base::File::FILE_ERROR_ABORT;

    if (error != base::File::FILE_OK) {
      std::move(callback).Run(error);
      return;
    }

    NotifyOnStartUpdate(dest_url_);
    DCHECK(!copy_helper_);
    copy_helper_ = std::make_unique<StreamCopyHelper>(std::move(reader_),
                                                      std::move(writer_));
    copy_helper_->Run(base::BindOnce(&StreamCopyOrMoveImpl::RunAfterStreamCopy,
                                     weak_factory_.GetWeakPtr(),
                                     std::move(callback), last_modified));
  }

  void RunAfterStreamCopy(StatusCallback callback,
                          const base::Time& last_modified,
                          base::File::Error error) {
    // Destruct StreamCopyHelper to close the destination file.
    // This is important because some file system implementations update
    // timestamps on file close and thus it should happen before we call
    // TouchFile().
    copy_helper_.reset();

    NotifyOnModifyFile(dest_url_);
    NotifyOnEndUpdate(dest_url_);
    if (cancel_requested_)
      error = base::File::FILE_ERROR_ABORT;

    if (error != base::File::FILE_OK) {
      std::move(callback).Run(error);
      return;
    }

    if (!options_.Has(
            FileSystemOperation::CopyOrMoveOption::kPreserveLastModified)) {
      RunAfterTouchFile(std::move(callback), base::File::FILE_OK);
      return;
    }

    operation_runner_->TouchFile(
        dest_url_, base::Time::Now() /* last_access */, last_modified,
        base::BindOnce(&StreamCopyOrMoveImpl::RunAfterTouchFile,
                       weak_factory_.GetWeakPtr(), std::move(callback)));
  }

  void RunAfterTouchFile(StatusCallback callback, base::File::Error error) {
    if (cancel_requested_) {
      std::move(callback).Run(base::File::FILE_ERROR_ABORT);
      return;
    }

    // If TouchFile failed to restore the "last modified" time, just ignore the
    // error.
    if (operation_type_ == OPERATION_COPY) {
      std::move(callback).Run(base::File::FILE_OK);
      return;
    }

    DCHECK_EQ(OPERATION_MOVE, operation_type_);

    // Remove the source for finalizing move operation.
    operation_runner_->Remove(
        src_url_, false /* recursive */,
        base::BindOnce(&StreamCopyOrMoveImpl::RunAfterRemoveForMove,
                       weak_factory_.GetWeakPtr(), std::move(callback)));
  }

  void RunAfterRemoveForMove(StatusCallback callback, base::File::Error error) {
    if (cancel_requested_)
      error = base::File::FILE_ERROR_ABORT;
    if (error == base::File::FILE_ERROR_NOT_FOUND)
      error = base::File::FILE_OK;
    std::move(callback).Run(error);
  }

  const raw_ptr<FileSystemOperationRunner> operation_runner_;
  scoped_refptr<FileSystemContext> file_system_context_;
  const OperationType operation_type_;
  const FileSystemURL src_url_;
  const FileSystemURL dest_url_;
  const CopyOrMoveOptionSet options_;
  std::unique_ptr<FileStreamReader> reader_;
  std::unique_ptr<FileStreamWriter> writer_;
  std::unique_ptr<StreamCopyHelper> copy_helper_;
  bool cancel_requested_ = false;
  base::WeakPtrFactory<StreamCopyOrMoveImpl> weak_factory_{this};
};

CopyOrMoveOperationDelegate::CopyOrMoveOperationDelegate(
    FileSystemContext* file_system_context,
    const FileSystemURL& src_root,
    const FileSystemURL& dest_root,
    OperationType operation_type,
    CopyOrMoveOptionSet options,
    StatusCallback callback)
    : RecursiveOperationDelegate(file_system_context),
      src_root_(src_root),
      dest_root_(dest_root),
      same_file_system_(src_root_.IsInSameFileSystem(dest_root_)),
      operation_type_(operation_type),
      options_(options),
      callback_(std::move(callback)) {}

CopyOrMoveOperationDelegate::~CopyOrMoveOperationDelegate() = default;

void CopyOrMoveOperationDelegate::Run() {
  // Not supported; this should never be called.
  NOTREACHED();
}

void CopyOrMoveOperationDelegate::RunRecursively() {
#if DCHECK_IS_ON()
  DCHECK(!did_run_);
  did_run_ = true;
#endif
  // Perform light-weight checks first.

  // It is an error to try to copy/move an entry into its child.
  if (same_file_system_ && src_root_.path().IsParent(dest_root_.path())) {
    std::move(callback_).Run(base::File::FILE_ERROR_INVALID_OPERATION);
    return;
  }

  if (same_file_system_ && src_root_.path() == dest_root_.path()) {
    // In JS API this should return error, but we return success because Pepper
    // wants to return success and we have a code path that returns error in
    // Blink for JS (http://crbug.com/329517).
    std::move(callback_).Run(base::File::FILE_OK);
    return;
  }

  // Start to process the source directory recursively.
  // TODO(kinuko): This could be too expensive for same_file_system_==true
  // and operation==MOVE case, probably we can just rename the root directory.
  // http://crbug.com/172187
  StartRecursiveOperation(
      src_root_, base::BindOnce(&CopyOrMoveOperationDelegate::FinishOperation,
                                weak_factory_.GetWeakPtr()));
}

void CopyOrMoveOperationDelegate::FinishOperation(base::File::Error error) {
  // We post the callback as a task to ensure that other posted tasks are
  // completed before finishing the operation.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(std::move(callback_), error));
}

void CopyOrMoveOperationDelegate::ProcessFile(const FileSystemURL& src_url,
                                              StatusCallback callback) {
  const FileSystemURL dest_url = CreateDestURL(src_url);

  if (same_file_system_ && operation_type_ == OPERATION_MOVE) {
    operation_runner()->MoveFileLocal(src_url, dest_url, options_,
                                      std::move(callback));
    return;
  }

  std::unique_ptr<FileStreamReader> reader =
      file_system_context()->CreateFileStreamReader(
          src_url, 0 /* offset */, kMaximumLength, base::Time());
  std::unique_ptr<FileStreamWriter> writer =
      file_system_context()->CreateFileStreamWriter(dest_url, 0);
  if (!reader || !writer) {
    // One of the URLs is not valid in its file system.
    std::move(callback).Run(src_url.is_valid() && dest_url.is_valid()
                                ? base::File::FILE_ERROR_SECURITY
                                : base::File::FILE_ERROR_INVALID_URL);
    return;
  }
  auto impl = std::make_unique<StreamCopyOrMoveImpl>(
      operation_runner(), file_system_context(), operation_type_, src_url,
      dest_url, options_, std::move(reader), std::move(writer));

  // Register the running task.
  StreamCopyOrMoveImpl* impl_ptr = impl.get();
  running_copy_set_[impl_ptr] = std::move(impl);
  impl_ptr->Run(base::BindOnce(&CopyOrMoveOperationDelegate::DidCopyOrMoveFile,
                               weak_factory_.GetWeakPtr(), std::move(callback),
                               impl_ptr));
}

void CopyOrMoveOperationDelegate::ProcessDirectory(const FileSystemURL& src_url,
                                                   StatusCallback callback) {
  if (src_url == src_root_) {
    // The src_root_ looks to be a directory.
    // Try removing the dest_root_ to see if it exists and/or it is an
    // empty directory.
    operation_runner()->RemoveDirectory(
        dest_root_,
        base::BindOnce(&CopyOrMoveOperationDelegate::DidTryRemoveDestRoot,
                       weak_factory_.GetWeakPtr(), std::move(callback)));
    return;
  }

  CreateDestDirectory(CreateDestURL(src_url), std::move(callback));
}

void CopyOrMoveOperationDelegate::PostProcessDirectory(
    const FileSystemURL& src_url,
    StatusCallback callback) {
  if (operation_type_ == OPERATION_COPY) {
    std::move(callback).Run(base::File::FILE_OK);
    return;
  }

  DCHECK_EQ(OPERATION_MOVE, operation_type_);

  // All files and subdirectories in the directory should be moved here,
  // so remove the source directory for finalizing move operation.
  operation_runner()->Remove(src_url, false /* recursive */,
                             std::move(callback));
}

base::WeakPtr<RecursiveOperationDelegate>
CopyOrMoveOperationDelegate::AsWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

void CopyOrMoveOperationDelegate::OnCancel() {
  // Request to cancel all running Copy/Move file.
  for (auto& job : running_copy_set_)
    job.first->Cancel();
}

void CopyOrMoveOperationDelegate::DidCopyOrMoveFile(StatusCallback callback,
                                                    StreamCopyOrMoveImpl* impl,
                                                    base::File::Error error) {
  running_copy_set_.erase(impl);

  std::move(callback).Run(error);
}

void CopyOrMoveOperationDelegate::DidTryRemoveDestRoot(
    StatusCallback callback,
    base::File::Error error) {
  if (error == base::File::FILE_ERROR_NOT_A_DIRECTORY) {
    std::move(callback).Run(base::File::FILE_ERROR_INVALID_OPERATION);
    return;
  }
  if (error != base::File::FILE_OK &&
      error != base::File::FILE_ERROR_NOT_FOUND) {
    std::move(callback).Run(error);
    return;
  }

  CreateDestDirectory(dest_root_, std::move(callback));
}

void CopyOrMoveOperationDelegate::CreateDestDirectory(
    const FileSystemURL& dest_url,
    StatusCallback callback) {
  // If operation_type == Move we may need to record directories and
  // restore directory timestamps in the end, though it may have
  // negative performance impact.
  // See http://crbug.com/171284 for more details.
  operation_runner()->CreateDirectory(dest_url, false /* exclusive */,
                                      false /* recursive */,
                                      std::move(callback));
}

FileSystemURL CopyOrMoveOperationDelegate::CreateDestURL(
    const FileSystemURL& src_url) const {
  DCHECK_EQ(src_root_.type(), src_url.type());
  DCHECK_EQ(src_root_.origin(), src_url.origin());

  base::FilePath relative = dest_root_.virtual_path();
  src_root_.virtual_path().AppendRelativePath(src_url.virtual_path(),
                                              &relative);
  FileSystemURL dest_url = file_system_context()->CreateCrackedFileSystemURL(
      dest_root_.storage_key(), dest_root_.mount_type(), relative);
  if (dest_root_.bucket().has_value())
    dest_url.SetBucket(dest_root_.bucket().value());
  return dest_url;
}

}  // namespace storage
