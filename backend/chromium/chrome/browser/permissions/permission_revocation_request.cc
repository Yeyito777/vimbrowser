// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/permissions/permission_revocation_request.h"

#include "base/metrics/histogram_functions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/default_clock.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/permissions/notifications_permission_revocation_config.h"
#include "chrome/browser/permissions/permission_manager_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/safety_hub/abusive_notification_permissions_manager.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/permissions/constants.h"
#include "components/permissions/permission_manager.h"
#include "components/permissions/permission_uma_util.h"
#include "components/permissions/permissions_client.h"
#include "components/prefs/pref_service.h"
#include "components/safe_browsing/buildflags.h"


namespace {
constexpr char kExcludedKey[] = "exempted";
constexpr char kPermissionName[] = "notifications";

struct OriginStatus {
  bool is_exempt_from_future_revocations = false;
  bool has_been_previously_revoked = false;
};

OriginStatus GetOriginStatusFromSettingsMap(HostContentSettingsMap* hcsm,
                                            const GURL& origin) {
  const base::Value stored_value = hcsm->GetWebsiteSetting(
      origin, GURL(), ContentSettingsType::PERMISSION_AUTOREVOCATION_DATA);

  OriginStatus status;

  if (!stored_value.is_dict())
    return status;

  const base::DictValue* dict =
      stored_value.GetDict().FindDict(kPermissionName);
  if (!dict)
    return status;

  if (dict->FindBool(kExcludedKey).has_value()) {
    status.is_exempt_from_future_revocations =
        dict->FindBool(kExcludedKey).value();
  }
  if (dict->FindBool(permissions::kRevokedKey).has_value()) {
    status.has_been_previously_revoked =
        dict->FindBool(permissions::kRevokedKey).value();
  }

  return status;
}

OriginStatus GetOriginStatus(Profile* profile, const GURL& origin) {
  return GetOriginStatusFromSettingsMap(
      permissions::PermissionsClient::Get()->GetSettingsMap(profile), origin);
}

void SetOriginStatusFromHostContentSettingsMap(HostContentSettingsMap* hcsm,
                                               const GURL& origin,
                                               const OriginStatus& status) {
  base::DictValue dict;
  base::DictValue permission_dict;
  permission_dict.Set(kExcludedKey, status.is_exempt_from_future_revocations);
  permission_dict.Set(permissions::kRevokedKey,
                      status.has_been_previously_revoked);
  dict.Set(kPermissionName, std::move(permission_dict));

  hcsm->SetWebsiteSettingDefaultScope(
      origin, GURL(), ContentSettingsType::PERMISSION_AUTOREVOCATION_DATA,
      base::Value(std::move(dict)));
}

}  // namespace

PermissionRevocationRequest::PermissionRevocationRequest(
    Profile* profile,
    const GURL& origin,
    OutcomeCallback callback)
    : profile_(profile), origin_(origin), callback_(std::move(callback)) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&PermissionRevocationRequest::CheckAndRevokeIfBlocklisted,
                     weak_factory_.GetWeakPtr()));
}

PermissionRevocationRequest::~PermissionRevocationRequest() = default;

// static
void PermissionRevocationRequest::ExemptOriginFromFutureRevocations(
    Profile* profile,
    const GURL& origin) {
  ExemptOriginFromFutureRevocations(
      permissions::PermissionsClient::Get()->GetSettingsMap(profile), origin);
}

// static
void PermissionRevocationRequest::ExemptOriginFromFutureRevocations(
    HostContentSettingsMap* hcsm,
    const GURL& origin) {
  OriginStatus status = GetOriginStatusFromSettingsMap(hcsm, origin);
  status.is_exempt_from_future_revocations = true;
  SetOriginStatusFromHostContentSettingsMap(hcsm, origin, status);
}

// static
void PermissionRevocationRequest::UndoExemptOriginFromFutureRevocations(
    HostContentSettingsMap* hcsm,
    const GURL& origin) {
  OriginStatus status = GetOriginStatusFromSettingsMap(hcsm, origin);
  status.is_exempt_from_future_revocations = false;
  SetOriginStatusFromHostContentSettingsMap(hcsm, origin, status);
}

// static
bool PermissionRevocationRequest::IsOriginExemptedFromFutureRevocations(
    Profile* profile,
    const GURL& origin) {
  OriginStatus status = GetOriginStatus(profile, origin);
  return status.is_exempt_from_future_revocations;
}

// static
bool PermissionRevocationRequest::HasPreviouslyRevokedPermission(
    Profile* profile,
    const GURL& origin) {
  OriginStatus status = GetOriginStatus(profile, origin);
  return status.has_been_previously_revoked;
}

void PermissionRevocationRequest::CheckAndRevokeIfBlocklisted() {
  DCHECK(profile_);
  DCHECK(callback_);

  NotifyCallback(Outcome::PERMISSION_NOT_REVOKED);
}


void PermissionRevocationRequest::NotifyCallback(Outcome outcome) {
  if (outcome == Outcome::PERMISSION_NOT_REVOKED &&
      crowd_deny_request_duration_.has_value()) {
    permissions::PermissionUmaUtil::RecordCrowdDenyDelayedPushNotification(
        crowd_deny_request_duration_.value());
  }

  std::move(callback_).Run(outcome);
}
