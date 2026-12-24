// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/web_package/signed_web_bundles/signed_web_bundle_signature_stack.h"

#include <algorithm>
#include <variant>

#include "base/containers/span.h"
#include "base/types/expected.h"
#include "components/web_package/signed_web_bundles/signed_web_bundle_signature_stack_entry.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"

namespace web_package {

// static
base::expected<SignedWebBundleSignatureStack, std::string>
SignedWebBundleSignatureStack::Create(
    base::span<const SignedWebBundleSignatureStackEntry> entries) {
  if (entries.empty()) {
    return base::unexpected("The signature stack needs at least one entry.");
  }

  if (std::ranges::all_of(entries, [](const auto& signature) {
        return std::holds_alternative<SignedWebBundleSignatureInfoUnknown>(
            signature.signature_info());
      })) {
    return base::unexpected(
        "There must be at least one signature of known type.");
  }

  return SignedWebBundleSignatureStack(
      std::vector(std::begin(entries), std::end(entries)));
}

SignedWebBundleSignatureStack::SignedWebBundleSignatureStack(
    std::vector<SignedWebBundleSignatureStackEntry> entries)
    : entries_(std::move(entries)) {
  DCHECK(!entries_.empty());
}

SignedWebBundleSignatureStack::SignedWebBundleSignatureStack(
    const SignedWebBundleSignatureStack& other) = default;

SignedWebBundleSignatureStack& SignedWebBundleSignatureStack::operator=(
    const SignedWebBundleSignatureStack& other) = default;

SignedWebBundleSignatureStack::~SignedWebBundleSignatureStack() = default;

std::vector<PublicKey> SignedWebBundleSignatureStack::public_keys() const {
  std::vector<PublicKey> public_keys;
  for (const auto& signature : entries()) {
    std::visit(
        absl::Overload{[&](const auto& signature_info) {
                         public_keys.push_back(signature_info.public_key());
                       },
                       [](const SignedWebBundleSignatureInfoUnknown&) {
                         // Unknown signatures cannot provide a public key.
                       }},
        signature.signature_info());
  }
  return public_keys;
}

}  // namespace web_package
