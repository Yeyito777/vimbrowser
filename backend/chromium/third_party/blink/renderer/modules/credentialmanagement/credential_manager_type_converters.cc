// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/modules/credentialmanagement/credential_manager_type_converters.h"

#include <utility>

#include "base/time/time.h"
#include "build/build_config.h"
#include "mojo/public/cpp/bindings/type_converter.h"
#include "third_party/blink/public/common/webid/login_status_options.h"
#include "third_party/blink/public/mojom/webid/digital_identity_request.mojom-blink.h"
#include "third_party/blink/public/mojom/webid/federated_auth_request.mojom-blink-forward.h"
#include "third_party/blink/public/mojom/webid/federated_auth_request.mojom-blink.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_typedefs.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_identity_credential_disconnect_options.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_identity_credential_request_options_context.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_identity_credential_request_options_mode.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_identity_provider_account.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_identity_provider_config.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_identity_provider_field.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_identity_provider_request_options.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_identity_provider_request_options_format.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_identity_user_info.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_login_status_options.h"
#include "third_party/blink/renderer/bindings/modules/v8/v8_union_identityproviderfield_usvstring.h"
#include "third_party/blink/renderer/platform/bindings/enumeration_base.h"
#include "third_party/blink/renderer/platform/bindings/v8_binding.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_vector.h"
#include "third_party/blink/renderer/platform/heap/member.h"
#include "third_party/blink/renderer/platform/runtime_enabled_features.h"
namespace mojo {

using blink::mojom::blink::IdentityCredentialDisconnectOptions;
using blink::mojom::blink::IdentityCredentialDisconnectOptionsPtr;
using blink::mojom::blink::IdentityProviderConfig;
using blink::mojom::blink::IdentityProviderConfigPtr;
using blink::mojom::blink::IdentityProviderRequestOptions;
using blink::mojom::blink::IdentityProviderRequestOptionsPtr;
using blink::mojom::blink::IdentityUserInfo;
using blink::mojom::blink::IdentityUserInfoPtr;
using blink::mojom::blink::LoginStatusAccount;
using blink::mojom::blink::LoginStatusAccountPtr;
using blink::mojom::blink::LoginStatusOptions;
using blink::mojom::blink::LoginStatusOptionsPtr;
using blink::mojom::blink::RpContext;
using blink::mojom::blink::RpMode;


// static
IdentityProviderConfigPtr
TypeConverter<IdentityProviderConfigPtr, blink::IdentityProviderConfig>::
    Convert(const blink::IdentityProviderConfig& provider) {
  auto mojo_provider = IdentityProviderConfig::New();

  mojo_provider->config_url = blink::KURL(provider.configURL());
  mojo_provider->client_id = provider.getClientIdOr("");
  return mojo_provider;
}

// static
IdentityProviderRequestOptionsPtr
TypeConverter<IdentityProviderRequestOptionsPtr,
              blink::IdentityProviderRequestOptions>::
    Convert(const blink::IdentityProviderRequestOptions& options) {
  auto mojo_options = IdentityProviderRequestOptions::New();
  mojo_options->config = IdentityProviderConfig::New();
  CHECK(options.hasConfigURL());
  if (blink::RuntimeEnabledFeatures::FedCmIdPRegistrationEnabled() &&
      options.configURL() == "any") {
    mojo_options->config->from_idp_registration_api = true;
    // We only set the `type` if `configURL` is 'any'.
    if (options.hasType()) {
      mojo_options->config->type = options.type();
    }
  } else {
    mojo_options->config->config_url = blink::KURL(options.configURL());
  }
  mojo_options->config->client_id = options.getClientIdOr("");

  mojo_options->nonce = options.getNonceOr("");
  mojo_options->login_hint = options.getLoginHintOr("");
  mojo_options->domain_hint = options.getDomainHintOr("");
  if (options.hasFormat()) {
    // Only one format type is supported at the time and the bindings code
    // verifies that the correct one was specified.
    mojo_options->format = blink::mojom::blink::Format::kSdJwt;
  }

  // We do not need to check whether authz is enabled because the bindings
  // code will check that for us due to the RuntimeEnabled= flag in the IDL.
  if (options.hasFields()) {
    blink::Vector<blink::String> fields;
    for (const auto& field : options.fields()) {
      if (field->IsIdentityProviderField()) {
        fields.push_back(field->GetAsIdentityProviderField()->name());
      } else {
        CHECK(field->IsUSVString());
        fields.push_back(field->GetAsUSVString());
      }
    }
    mojo_options->fields = std::move(fields);
  }
  if (options.hasParams()) {
    v8::Isolate* isolate = options.params().GetIsolate();
    v8::MaybeLocal<v8::String> json = v8::JSON::Stringify(
        isolate->GetCurrentContext(), options.params().V8Value());
    if (json.IsEmpty()) {
      return nullptr;
    }
    mojo_options->params_json =
        blink::ToCoreString(isolate, json.ToLocalChecked());
  }

  return mojo_options;
}

// static
RpContext
TypeConverter<RpContext, blink::V8IdentityCredentialRequestOptionsContext>::
    Convert(const blink::V8IdentityCredentialRequestOptionsContext& context) {
  switch (context.AsEnum()) {
    case blink::V8IdentityCredentialRequestOptionsContext::Enum::kSignin:
      return RpContext::kSignIn;
    case blink::V8IdentityCredentialRequestOptionsContext::Enum::kSignup:
      return RpContext::kSignUp;
    case blink::V8IdentityCredentialRequestOptionsContext::Enum::kUse:
      return RpContext::kUse;
    case blink::V8IdentityCredentialRequestOptionsContext::Enum::kContinue:
      return RpContext::kContinue;
  }
}

// static
RpMode
TypeConverter<RpMode, blink::V8IdentityCredentialRequestOptionsMode>::Convert(
    const blink::V8IdentityCredentialRequestOptionsMode& mode) {
  switch (mode.AsEnum()) {
    case blink::V8IdentityCredentialRequestOptionsMode::Enum::kPassive:
      return RpMode::kPassive;
    case blink::V8IdentityCredentialRequestOptionsMode::Enum::kActive:
      return RpMode::kActive;
  }
}

IdentityUserInfoPtr
TypeConverter<IdentityUserInfoPtr, blink::IdentityUserInfo>::Convert(
    const blink::IdentityUserInfo& user_info) {
  auto mojo_user_info = IdentityUserInfo::New();

  mojo_user_info->email = user_info.email();
  mojo_user_info->given_name = user_info.givenName();
  mojo_user_info->name = user_info.name();
  mojo_user_info->picture = user_info.picture();
  return mojo_user_info;
}

// static
IdentityCredentialDisconnectOptionsPtr
TypeConverter<IdentityCredentialDisconnectOptionsPtr,
              blink::IdentityCredentialDisconnectOptions>::
    Convert(const blink::IdentityCredentialDisconnectOptions& options) {
  auto mojo_disconnect_options = IdentityCredentialDisconnectOptions::New();

  mojo_disconnect_options->config = IdentityProviderConfig::New();
  mojo_disconnect_options->config->config_url =
      blink::KURL(options.configURL());
  mojo_disconnect_options->config->client_id = options.clientId();

  mojo_disconnect_options->account_hint = options.accountHint();
  return mojo_disconnect_options;
}


LoginStatusAccountPtr
TypeConverter<LoginStatusAccountPtr, blink::IdentityProviderAccount>::Convert(
    const blink::IdentityProviderAccount& account_profile) {
  auto mojo_profile = blink::mojom::blink::LoginStatusAccount::New();

  mojo_profile->id = account_profile.id();
  mojo_profile->email = account_profile.email();
  mojo_profile->name = account_profile.name();

  if (account_profile.hasGivenName()) {
    mojo_profile->given_name = account_profile.givenName();
  }
  if (account_profile.hasPicture()) {
    mojo_profile->picture = blink::KURL(account_profile.picture());
  }

  return mojo_profile;
}

LoginStatusOptionsPtr
TypeConverter<LoginStatusOptionsPtr, blink::LoginStatusOptions>::Convert(
    const blink::LoginStatusOptions& options) {
  auto mojo_options = blink::mojom::blink::LoginStatusOptions::New();
  if (options.hasAccounts()) {
    for (const auto& blink_account : options.accounts()) {
      mojo_options->accounts.push_back(
          mojo::ConvertTo<LoginStatusAccountPtr>(*blink_account.Get()));
    }
  }

  if (options.hasExpiration()) {
    mojo_options->expiration = base::Milliseconds(options.expiration());
  }

  return mojo_options;
}

// static
blink::mojom::blink::FedCmRedirectMethod
TypeConverter<blink::mojom::blink::FedCmRedirectMethod,
              blink::V8ResolveRedirectRequestMethod>::
    Convert(const blink::V8ResolveRedirectRequestMethod& method) {
  switch (method.AsEnum()) {
    case blink::V8ResolveRedirectRequestMethod::Enum::kGET:
      return blink::mojom::blink::FedCmRedirectMethod::kGet;
    case blink::V8ResolveRedirectRequestMethod::Enum::kPOST:
      return blink::mojom::blink::FedCmRedirectMethod::kPost;
  }
}
}  // namespace mojo
