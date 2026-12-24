// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Exercise CRLSet's binary serial storage with the actual net library.
#include <stdint.h>

#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/string_view_util.h"
#include "net/cert/crl_set.h"

namespace {
using net::CRLSet;

std::string Header() {
  constexpr std::string_view header =
      R"({"ContentType":"CRLSet","Sequence":7,"Version":0})";
  static_assert(header.size() < 256);
  std::string data(2, '\0');
  data[0] = static_cast<char>(header.size());
  data.append(header);
  return data;
}

void AppendList(std::string& data,
                std::string_view issuer,
                const std::vector<std::string>& entries) {
  CHECK(issuer.size() == 32);
  data.append(issuer);
  for (int shift = 0; shift < 32; shift += 8) {
    data.push_back(static_cast<char>((entries.size() >> shift) & 255));
  }
  for (const auto& entry : entries) {
    CHECK(entry.size() <= 255);
    data.push_back(static_cast<char>(entry.size()));
    data.append(entry);
  }
}

void CheckRoundTrip() {
  const std::string issuer(32, '\0');
  const std::string other(32, '\xff');
  std::vector<std::string> serials;
  for (size_t length = 0; length <= 255; ++length) {
    std::string entry(length, '\0');
    for (size_t i = 0; i < length; ++i) {
      entry[i] = static_cast<char>((i * 53 + length) & 255);
    }
    serials.push_back(entry);
  }
  serials.emplace_back(1, '\0');
  serials.emplace_back("a\0b", 3);
  serials.emplace_back("a\0b", 3);
  scoped_refptr<CRLSet> set;
  {
    std::string data = Header();
    AppendList(data, issuer, {"replaced"});
    AppendList(data, other, {});
    AppendList(data, issuer, serials);
    CHECK(CRLSet::Parse(data, &set));
    // Drop the source buffer before using the list.
  }
  CHECK(set->sequence() == 7);
  const auto& lists = set->CrlsForTesting();
  CHECK(lists.size() == 2);
  CHECK(lists.at(other).empty());
  const auto& stored = lists.at(issuer);
  CHECK(stored.size() == serials.size());
  for (size_t i = 0; i < serials.size(); ++i) {
    CHECK(base::as_byte_span(stored[i]) == base::as_byte_span(serials[i]));
    std::string number = serials[i];
    if (!number.empty() && (number.front() & 0x80)) {
      CHECK(set->CheckSerial(base::as_byte_span(number), issuer) ==
            CRLSet::UNKNOWN);
      number.insert(0, 1, '\0');
    }
    CHECK(set->CheckSerial(base::as_byte_span(number), issuer) ==
          CRLSet::REVOKED);
    CHECK(set->CheckSerial(base::as_byte_span(number), other) == CRLSet::GOOD);
  }
  for (std::string_view absent : {"a", "ab", "replaced"}) {
    CHECK(set->CheckSerial(base::as_byte_span(absent), issuer) == CRLSet::GOOD);
    CHECK(set->CheckSerial(base::as_byte_span(absent), std::string(32, 'x')) ==
          CRLSet::UNKNOWN);
  }
  const std::string padded("\0\0a\0b", 5);
  CHECK(set->CheckSerial(base::as_byte_span(padded), issuer) ==
        CRLSet::REVOKED);
}

void CheckTruncation() {
  std::string data = Header();
  const size_t start = data.size();
  AppendList(data, std::string(32, 'z'), {"", "a", std::string(255, 'b')});
  scoped_refptr<CRLSet> set;
  for (size_t n = start + 1; n < data.size(); ++n) {
    CHECK(!CRLSet::Parse(std::string_view(data).substr(0, n), &set));
  }
  CHECK(CRLSet::Parse(data, &set));
}

void CheckFixture() {
  net::SHA256HashValue issuer{};
  constexpr uint8_t number[] = {0, 0x80, 0, 7};
  auto set = CRLSet::ForTesting(false, &issuer, number, "", {});
  CHECK(set->CheckSerial(number, base::as_string_view(issuer)) ==
        CRLSet::REVOKED);
}
}  // namespace

int main() {
  CheckRoundTrip();
  CheckTruncation();
  CheckFixture();
  std::puts(
      "PASS CRL serial storage, ownership, lengths, results and fixtures");
}
