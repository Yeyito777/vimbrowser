// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_MODULES_CREDENTIALMANAGEMENT_CREDENTIAL_MANAGER_TYPE_CONVERTERS_H_
#define THIRD_PARTY_BLINK_RENDERER_MODULES_CREDENTIALMANAGEMENT_CREDENTIAL_MANAGER_TYPE_CONVERTERS_H_

#include <optional>

#include "mojo/public/cpp/bindings/type_converter.h"
#include "third_party/blink/public/mojom/webid/digital_identity_request.mojom-blink-forward.h"
#include "third_party/blink/public/mojom/webid/federated_auth_request.mojom-blink-forward.h"
#include "third_party/blink/public/mojom/webid/federated_auth_request.mojom-blink.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_resolve_redirect_request_method.h"
#include "third_party/blink/renderer/modules/modules_export.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"

namespace blink {
class IdentityCredentialDisconnectOptions;
class IdentityProviderAccount;
class IdentityProviderConfig;
class IdentityProviderRequestOptions;
class LoginStatusOptions;
class IdentityUserInfo;
class LoginStatusOptions;
class V8IdentityCredentialRequestOptionsContext;
class V8IdentityCredentialRequestOptionsMode;
}  // namespace blink

namespace mojo {

// blink::mojom::blink::CredentialManager --------------------------

template <>
struct TypeConverter<blink::mojom::blink::IdentityProviderConfigPtr,
                     blink::IdentityProviderConfig> {
  static blink::mojom::blink::IdentityProviderConfigPtr Convert(
      const blink::IdentityProviderConfig&);
};

template <>
struct MODULES_EXPORT
    TypeConverter<blink::mojom::blink::IdentityProviderRequestOptionsPtr,
                  blink::IdentityProviderRequestOptions> {
  static blink::mojom::blink::IdentityProviderRequestOptionsPtr Convert(
      const blink::IdentityProviderRequestOptions&);
};

template <>
struct MODULES_EXPORT
    TypeConverter<blink::mojom::blink::RpContext,
                  blink::V8IdentityCredentialRequestOptionsContext> {
  static blink::mojom::blink::RpContext Convert(
      const blink::V8IdentityCredentialRequestOptionsContext&);
};

template <>
struct MODULES_EXPORT
    TypeConverter<blink::mojom::blink::RpMode,
                  blink::V8IdentityCredentialRequestOptionsMode> {
  static blink::mojom::blink::RpMode Convert(
      const blink::V8IdentityCredentialRequestOptionsMode&);
};

template <>
struct TypeConverter<blink::mojom::blink::IdentityUserInfoPtr,
                     blink::IdentityUserInfo> {
  static blink::mojom::blink::IdentityUserInfoPtr Convert(
      const blink::IdentityUserInfo&);
};

template <>
struct TypeConverter<
    blink::mojom::blink::IdentityCredentialDisconnectOptionsPtr,
    blink::IdentityCredentialDisconnectOptions> {
  static blink::mojom::blink::IdentityCredentialDisconnectOptionsPtr Convert(
      const blink::IdentityCredentialDisconnectOptions&);
};

template <>
struct MODULES_EXPORT TypeConverter<blink::mojom::blink::LoginStatusAccountPtr,
                                    blink::IdentityProviderAccount> {
  static blink::mojom::blink::LoginStatusAccountPtr Convert(
      const blink::IdentityProviderAccount&);
};

template <>
struct MODULES_EXPORT TypeConverter<blink::mojom::blink::LoginStatusOptionsPtr,
                                    blink::LoginStatusOptions> {
  static blink::mojom::blink::LoginStatusOptionsPtr Convert(
      const blink::LoginStatusOptions&);
};

template <>
struct MODULES_EXPORT TypeConverter<blink::mojom::blink::FedCmRedirectMethod,
                                    blink::V8ResolveRedirectRequestMethod> {
  static blink::mojom::blink::FedCmRedirectMethod Convert(
      const blink::V8ResolveRedirectRequestMethod&);
};

}  // namespace mojo

#endif  // THIRD_PARTY_BLINK_RENDERER_MODULES_CREDENTIALMANAGEMENT_CREDENTIAL_MANAGER_TYPE_CONVERTERS_H_
