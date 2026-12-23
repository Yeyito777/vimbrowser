// Copyright 2010 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef PDF_LOADER_DOCUMENT_LOADER_H_
#define PDF_LOADER_DOCUMENT_LOADER_H_

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <string>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/process/memory.h"
#include "pdf/loader/url_loader.h"

namespace chrome_pdf {

// Collects one response into a contiguous buffer. PDFium parses that buffer in
// place, so it must not change once the document is complete.
class DocumentLoader final : public UrlLoader::BodyClient {
 public:
  class Client {
   public:
    virtual ~Client() = default;

    // Notification called when new data is available.
    virtual void OnNewDataReceived() = 0;
    // Notification called when document is fully loaded.
    virtual void OnDocumentComplete() = 0;
    // Notification called when the response ended without a whole document.
    virtual void OnDocumentCanceled() = 0;
  };

  explicit DocumentLoader(Client* client);
  DocumentLoader(const DocumentLoader&) = delete;
  DocumentLoader& operator=(const DocumentLoader&) = delete;
  ~DocumentLoader() override;

  // Starts reading an opened response. Returns false if it is not a PDF.
  bool Init(std::unique_ptr<UrlLoader> loader, const std::string& url);

  bool IsDocumentComplete() const { return complete_; }

  // The announced size while loading, or 0 if there is none.
  uint32_t GetDocumentSize() const;
  uint32_t BytesReceived() const { return bytes_received_; }

  // The bytes received so far.
  base::span<const uint8_t> data() const;

 private:
  // UrlLoader::BodyClient:
  void OnBodyData(base::span<const uint8_t> data) override;
  void OnBodyEnd() override;

  // Makes room for `size` bytes in total. Returns false if memory runs out.
  bool Reserve(size_t size);
  bool Append(base::span<const uint8_t> data);

  void Finish(bool complete);

  const raw_ptr<Client> client_;
  std::unique_ptr<UrlLoader> loader_;

  // Allocated fallibly: a document too big for the renderer is a failed load.
  std::unique_ptr<uint8_t, base::UncheckedFreeDeleter> buffer_;
  size_t size_ = 0;
  size_t capacity_ = 0;

  // 0 if unknown. An encoded response reports the size before decoding.
  size_t expected_size_ = 0;
  uint32_t bytes_received_ = 0;
  bool complete_ = false;
};

}  // namespace chrome_pdf

#endif  // PDF_LOADER_DOCUMENT_LOADER_H_
