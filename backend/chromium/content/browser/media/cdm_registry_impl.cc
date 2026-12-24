// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/media/cdm_registry_impl.h"

#include "base/logging.h"
#include "base/metrics/histogram_functions.h"
#include "content/public/common/content_client.h"
#include "media/base/key_systems.h"

namespace content {

namespace {

// Reports whether the CDM is available.
void ReportSoftwareSecureCdmAvailableUMA(const std::string& key_system) {
  base::UmaHistogramBoolean("Media.EME." +
                                media::GetKeySystemNameForUMA(key_system) +
                                ".LibraryCdmAvailable",
                            true);
}

}  // namespace

// static
CdmRegistry* CdmRegistry::GetInstance() {
  return CdmRegistryImpl::GetInstance();
}

// static
CdmRegistryImpl* CdmRegistryImpl::GetInstance() {
  static CdmRegistryImpl* registry = new CdmRegistryImpl();
  return registry;
}

CdmRegistryImpl::CdmRegistryImpl() {
}

CdmRegistryImpl::~CdmRegistryImpl() {
}

void CdmRegistryImpl::Init() {
  DVLOG(1) << __func__;
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  // Let embedders register CDMs.
  GetContentClient()->AddContentDecryptionModules(&cdms_, nullptr);
}

void CdmRegistryImpl::RegisterCdm(const CdmInfo& info) {
  DVLOG(1) << __func__ << ": key_system=" << info.key_system;
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  // Always register new CDMs at the end of the list, so that the behavior is
  // consistent across the browser process's lifetime. For example, we'll always
  // use the same registered CDM for a given key system. This also means that
  // some later registered CDMs (component updated) will not be used until
  // browser restart, which is fine in most cases.
  cdms_.push_back(info);

  // Reset cached `key_system_capabilities_` to avoid notifying new observers
  // with the old capabilities and then update them again with new ones.
  // This could cause notifying observers with the same capabilities multiple
  // times, which is okay.
  key_system_capabilities_.reset();

  // Notify the callbacks if there are any. Otherwise the capabilities are
  // collected in `ObserveKeySystemCapabilities()`.
  if (!key_system_capabilities_update_callbacks_.empty()) {
    key_system_capabilities_ = GetKeySystemCapabilities();
    key_system_capabilities_update_callbacks_.Notify(*key_system_capabilities_);
  }
}

const std::vector<CdmInfo>& CdmRegistryImpl::GetRegisteredCdms() const {
  DVLOG(2) << __func__;
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  return cdms_;
}

std::unique_ptr<CdmInfo> CdmRegistryImpl::GetCdmInfo(
    const std::string& key_system) const {
  DVLOG(2) << __func__ << ": key_system=" << key_system;
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  for (const auto& cdm : cdms_) {
    if (cdm.key_system == key_system) {
      return std::make_unique<CdmInfo>(cdm);
    }
  }

  return nullptr;
}

base::CallbackListSubscription CdmRegistryImpl::ObserveKeySystemCapabilities(
    KeySystemCapabilitiesUpdateCB cb) {
  DVLOG(2) << __func__;
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  auto subscription = key_system_capabilities_update_callbacks_.Add(cb);

  if (!key_system_capabilities_.has_value()) {
    key_system_capabilities_ = GetKeySystemCapabilities();
  }
  cb.Run(key_system_capabilities_.value());
  return subscription;
}

KeySystemCapabilities CdmRegistryImpl::GetKeySystemCapabilities() const {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  KeySystemCapabilities key_system_capabilities;
  for (const auto& cdm : cdms_) {
    // The first registered CDM of a key system is the one that is used.
    if (key_system_capabilities.emplace(cdm.key_system, cdm.capability)
            .second) {
      ReportSoftwareSecureCdmAvailableUMA(cdm.key_system);
    }
  }
  return key_system_capabilities;
}

}  // namespace content
