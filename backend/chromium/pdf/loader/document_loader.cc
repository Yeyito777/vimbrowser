// Copyright 2010 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "pdf/loader/document_loader.h"

#include <algorithm>
#include <limits>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"

namespace chrome_pdf {

namespace {

// Bounds on the spare room added when the buffer grows.
constexpr size_t kMinGrowth = 1024 * 1024;
constexpr size_t kMaxGrowth = 256 * 1024 * 1024;

// A server can announce any length. Only allocate all of it once this fraction
// has arrived.
constexpr size_t kTrustedFraction = 4;

// Servers sometimes announce slightly more than they send. A shortfall inside
// the last block of this size is padded with zeros rather than rejected.
constexpr size_t kBlockSize = 64 * 1024;

constexpr size_t kMaxDocumentSize = std::numeric_limits<int32_t>::max();

size_t BlockCount(size_t size) {
  return size / kBlockSize + (size % kBlockSize != 0);
}

// 4xx and 301 responses do not carry the document. Redirects are resolved by
// the browser before the plugin loads.
bool IsSuccessStatus(int status) {
  return (status < 400 && status != 301) || status >= 500;
}

bool IsValidContentType(std::string_view type) {
  for (std::string_view suffix : {"/pdf", ".pdf", "/x-pdf", "/*",
                                  "/octet-stream", "/acrobat", "/unknown"}) {
    if (base::EndsWith(type, suffix, base::CompareCase::INSENSITIVE_ASCII)) {
      return true;
    }
  }
  return false;
}

bool IsHttpUrl(std::string_view url) {
  return base::StartsWith(url, "http://",
                          base::CompareCase::INSENSITIVE_ASCII) ||
         base::StartsWith(url, "https://",
                          base::CompareCase::INSENSITIVE_ASCII);
}

}  // namespace

DocumentLoader::DocumentLoader(Client* client) : client_(client) {}

DocumentLoader::~DocumentLoader() = default;

bool DocumentLoader::Init(std::unique_ptr<UrlLoader> loader,
                          const std::string& url) {
  DCHECK(!loader_);

  const UrlResponse& response = loader->response();
  if (!IsSuccessStatus(response.status_code)) {
    return false;
  }

  // PDFs from other sources than HTTP can arrive as text/plain.
  const std::string& type = response.content_type;
  if (!type.empty() && !IsValidContentType(type) &&
      (type != "text/plain" || IsHttpUrl(url))) {
    return false;
  }

  if (base::StartsWith(response.content_disposition, "attachment",
                       base::CompareCase::INSENSITIVE_ASCII)) {
    return false;
  }

  if (!response.content_encoded) {
    expected_size_ = response.content_length;
  }

  loader_ = std::move(loader);
  loader_->ReadBody(this);
  return true;
}

uint32_t DocumentLoader::GetDocumentSize() const {
  return base::checked_cast<uint32_t>(complete_ ? size_ : expected_size_);
}

base::span<const uint8_t> DocumentLoader::data() const {
  // SAFETY: `Append()` and `OnBodyEnd()` initialize the first `size_` bytes.
  return UNSAFE_BUFFERS(base::span<const uint8_t>(buffer_.get(), size_));
}

bool DocumentLoader::Reserve(size_t size) {
  if (size <= capacity_) {
    return true;
  }

  size_t capacity = size + std::clamp(size, kMinGrowth, kMaxGrowth);
  if (expected_size_ && (capacity >= expected_size_ ||
                         size >= expected_size_ / kTrustedFraction)) {
    capacity = expected_size_;
  }

  void* memory;
  if (!base::UncheckedMalloc(capacity, &memory)) {
    return false;
  }
  std::unique_ptr<uint8_t, base::UncheckedFreeDeleter> buffer(
      static_cast<uint8_t*>(memory));
  std::ranges::copy(data(), buffer.get());
  buffer_ = std::move(buffer);
  capacity_ = capacity;
  return true;
}

bool DocumentLoader::Append(base::span<const uint8_t> data) {
  if (!Reserve(size_ + data.size())) {
    return false;
  }
  // SAFETY: `Reserve()` made room for `data` after the first `size_` bytes.
  std::ranges::copy(data, UNSAFE_BUFFERS(buffer_.get() + size_));
  size_ += data.size();
  return true;
}

void DocumentLoader::OnBodyData(base::span<const uint8_t> data) {
  bytes_received_ = base::saturated_cast<uint32_t>(
      static_cast<uint64_t>(bytes_received_) + data.size());

  if (expected_size_) {
    // Ignore anything past the announced end.
    data = data.first(std::min(data.size(), expected_size_ - size_));
  } else if (data.size() > kMaxDocumentSize - size_) {
    // `this` may be destroyed.
    Finish(false);
    return;
  }
  if (!Append(data)) {
    // `this` may be destroyed.
    Finish(false);
    return;
  }

  client_->OnNewDataReceived();
  if (size_ == expected_size_) {
    // `this` may be destroyed.
    Finish(true);
  }
}

void DocumentLoader::OnBodyEnd() {
  bool complete = size_ && BlockCount(size_) >= BlockCount(expected_size_);
  if (complete && size_ < expected_size_) {
    complete = Reserve(expected_size_);
    if (complete) {
      // SAFETY: `Reserve()` made room for `expected_size_` bytes.
      UNSAFE_BUFFERS(
          std::fill(buffer_.get() + size_, buffer_.get() + expected_size_, 0));
      size_ = expected_size_;
    }
  }
  // `this` may be destroyed.
  Finish(complete);
}

void DocumentLoader::Finish(bool complete) {
  loader_.reset();
  complete_ = complete;
  if (complete) {
    client_->OnDocumentComplete();
    return;
  }
  buffer_.reset();
  size_ = 0;
  capacity_ = 0;
  client_->OnDocumentCanceled();
}

}  // namespace chrome_pdf
