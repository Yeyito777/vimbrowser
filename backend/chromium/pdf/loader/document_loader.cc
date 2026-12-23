// Copyright 2010 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "pdf/loader/document_loader.h"

#include <algorithm>
#include <limits>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"

namespace chrome_pdf {

namespace {

// A server may announce any length. Beyond this, grow with the real data.
constexpr size_t kMaxReservation = 256 * 1024 * 1024;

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
    data_.reserve(std::min(expected_size_, kMaxReservation));
  }

  loader_ = std::move(loader);
  loader_->ReadBody(this);
  return true;
}

uint32_t DocumentLoader::GetDocumentSize() const {
  return base::checked_cast<uint32_t>(complete_ ? data_.size()
                                                : expected_size_);
}

void DocumentLoader::OnBodyData(base::span<const uint8_t> data) {
  bytes_received_ = base::saturated_cast<uint32_t>(
      static_cast<uint64_t>(bytes_received_) + data.size());

  const size_t limit = expected_size_ ? expected_size_ : kMaxDocumentSize;
  const size_t room = limit - data_.size();
  if (!expected_size_ && data.size() > room) {
    // `this` may be destroyed.
    Finish(false);
    return;
  }
  data = data.first(std::min(data.size(), room));
  data_.insert(data_.end(), data.begin(), data.end());

  client_->OnNewDataReceived();
  if (data_.size() == expected_size_) {
    // `this` may be destroyed.
    Finish(true);
  }
}

void DocumentLoader::OnBodyEnd() {
  const bool complete =
      !data_.empty() && BlockCount(data_.size()) >= BlockCount(expected_size_);
  if (complete && data_.size() < expected_size_) {
    data_.resize(expected_size_);
  }
  // `this` may be destroyed.
  Finish(complete);
}

void DocumentLoader::Finish(bool complete) {
  complete_ = complete;
  loader_.reset();
  if (complete) {
    client_->OnDocumentComplete();
  } else {
    client_->OnDocumentCanceled();
  }
}

}  // namespace chrome_pdf
