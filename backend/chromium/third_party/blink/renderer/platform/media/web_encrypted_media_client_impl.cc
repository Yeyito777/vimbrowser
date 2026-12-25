// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/public/platform/media/web_encrypted_media_client_impl.h"

#include <memory>
#include <unordered_map>
#include <utility>

#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "base/strings/to_string.h"
#include "base/strings/utf_string_conversions.h"
#include "media/base/key_systems.h"
#include "media/base/media_permission.h"
#include "third_party/blink/public/platform/web_content_decryption_module_result.h"
#include "third_party/blink/public/platform/web_encrypted_media_request.h"
#include "third_party/blink/public/platform/web_media_key_system_configuration.h"
#include "third_party/blink/public/platform/web_security_origin.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/renderer/platform/media/web_content_decryption_module_access_impl.h"
#include "third_party/blink/renderer/platform/media/web_content_decryption_module_impl.h"
#include "third_party/blink/renderer/platform/wtf/functional.h"

namespace blink {

namespace {

std::string ConvertCreateCdmStatusToString(media::CreateCdmStatus status) {
  switch (status) {
    case media::CreateCdmStatus::kSuccess:
      return "Succeeded.";
    case media::CreateCdmStatus::kUnknownError:
      return "Unknown error.";
    case media::CreateCdmStatus::kCdmCreationAborted:
      return "CDM creation aborted.";
    case media::CreateCdmStatus::kCreateCdmFuncNotAvailable:
      return "CreateCdmFunc not available.";
    case media::CreateCdmStatus::kCdmHelperCreationFailed:
      return "CDM helper creation failed.";
    case media::CreateCdmStatus::kGetCdmPrefDataFailed:
      return "Failed to get the CDM preference data.";
    case media::CreateCdmStatus::kGetCdmOriginIdFailed:
      return "Failed to get the CDM origin ID.";
    case media::CreateCdmStatus::kInitCdmFailed:
      return "Failed to initialize CDM.";
    case media::CreateCdmStatus::kCdmFactoryCreationFailed:
      return "CDM Factory creation failed.";
    case media::CreateCdmStatus::kCdmNotSupported:
      return "CDM not supported.";
    case media::CreateCdmStatus::kInvalidCdmConfig:
      return "Invalid CdmConfig.";
    case media::CreateCdmStatus::kUnsupportedKeySystem:
      return "Unsupported key system.";
    case media::CreateCdmStatus::kDisconnectionError:
      return "Disconnection error.";
    case media::CreateCdmStatus::kNotAllowedOnUniqueOrigin:
      return "EME use is not allowed on unique origins.";
    default:
      return base::ToString(status);
  }
}

// A helper function to complete WebContentDecryptionModuleResult. Used
// to convert WebContentDecryptionModuleResult to a callback.
void CompleteWebContentDecryptionModuleResult(
    std::unique_ptr<WebContentDecryptionModuleResult> result,
    std::unique_ptr<WebContentDecryptionModule> cdm,
    media::CreateCdmStatus status) {
  DCHECK(result);

  if (!cdm) {
    result->CompleteWithError(
        kWebContentDecryptionModuleExceptionNotSupportedError, 0,
        WebString::FromASCII(ConvertCreateCdmStatusToString(status)));
    return;
  }

  result->CompleteWithContentDecryptionModule(std::move(cdm));
}

}  // namespace

WebEncryptedMediaClientImpl::WebEncryptedMediaClientImpl(
    media::KeySystems* key_systems,
    media::CdmFactory* cdm_factory,
    media::MediaPermission* media_permission,
    std::unique_ptr<KeySystemConfigSelector::WebLocalFrameDelegate>
        web_frame_delegate)
    : key_systems_(key_systems),
      cdm_factory_(cdm_factory),
      key_system_config_selector_(key_systems_,
                                  media_permission,
                                  std::move(web_frame_delegate)) {
  DCHECK(cdm_factory_);
}

WebEncryptedMediaClientImpl::~WebEncryptedMediaClientImpl() = default;

void WebEncryptedMediaClientImpl::RequestMediaKeySystemAccess(
    WebEncryptedMediaRequest request) {
  pending_requests_.push_back(std::move(request));
  key_systems_->UpdateIfNeeded(
      blink::BindOnce(&WebEncryptedMediaClientImpl::OnKeySystemsUpdated,
                      weak_factory_.GetWeakPtr()));
}

void WebEncryptedMediaClientImpl::CreateCdm(
    const WebSecurityOrigin& security_origin,
    const media::CdmConfig& cdm_config,
    std::unique_ptr<WebContentDecryptionModuleResult> result) {
  WebContentDecryptionModuleImpl::Create(
      cdm_factory_, key_systems_, security_origin, cdm_config,
      BindOnce(&CompleteWebContentDecryptionModuleResult, std::move(result)));
}

void WebEncryptedMediaClientImpl::OnKeySystemsUpdated() {
  auto requests = std::move(pending_requests_);
  for (const auto& request : requests)
    SelectConfig(request);
}

void WebEncryptedMediaClientImpl::SelectConfig(
    WebEncryptedMediaRequest request) {
  key_system_config_selector_.SelectConfig(
      request.KeySystem(), request.SupportedConfigurations(),
      blink::BindOnce(&WebEncryptedMediaClientImpl::OnConfigSelected,
                      weak_factory_.GetWeakPtr(), request));
}

void WebEncryptedMediaClientImpl::OnConfigSelected(
    WebEncryptedMediaRequest request,
    KeySystemConfigSelector::Status status,
    WebMediaKeySystemConfiguration* accumulated_configuration,
    media::CdmConfig* cdm_config) {
  // Update encrypted_media_supported_types_browsertest.cc if updating these
  // strings.
  // TODO(xhwang): Consider using different messages for kUnsupportedKeySystem
  // and kUnsupportedConfigs.
  const char kUnsupportedKeySystemOrConfigMessage[] =
      "Unsupported keySystem or supportedConfigurations.";
  // Handle unsupported cases first.
  switch (status) {
    case KeySystemConfigSelector::Status::kUnsupportedKeySystem:
    case KeySystemConfigSelector::Status::kUnsupportedConfigs:
      request.RequestNotSupported(kUnsupportedKeySystemOrConfigMessage);
      return;
    case KeySystemConfigSelector::Status::kSupported:
      break;  // Handled below.
  }

  DCHECK_EQ(status, KeySystemConfigSelector::Status::kSupported);

  // If the frame is closed while the permission prompt is displayed,
  // the permission prompt is dismissed and this may result in the
  // requestMediaKeySystemAccess request succeeding. However, the blink
  // objects may have been cleared, so check if this is the case and simply
  // reject the request.
  WebSecurityOrigin origin = request.GetSecurityOrigin();
  if (origin.IsNull()) {
    request.RequestNotSupported("Unable to create MediaKeySystemAccess");
    return;
  }

  // Use the returned key system which should be used for CDM creation.
  request.RequestSucceeded(WebContentDecryptionModuleAccessImpl::Create(
      origin, *accumulated_configuration, request.KeySystem(), *cdm_config,
      weak_factory_.GetWeakPtr()));
}

}  // namespace blink
