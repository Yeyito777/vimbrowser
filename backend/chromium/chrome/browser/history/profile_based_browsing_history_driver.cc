// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/history/profile_based_browsing_history_driver.h"

#include <utility>

#include "chrome/browser/history/history_utils.h"
#include "chrome/browser/history/web_history_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "components/browsing_data/core/history_notice_utils.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/history/core/common/pref_names.h"
#include "components/permissions/permissions_client.h"
#include "components/prefs/pref_service.h"

void ProfileBasedBrowsingHistoryDriver::OnRemoveVisits(
    const std::vector<history::ExpireHistoryArgs>& expire_list) {
  // Erase any app banner history retained from older profiles.
  auto* settings =
      permissions::PermissionsClient::Get()->GetSettingsMap(GetProfile());
  for (const auto& entry : expire_list) {
    for (const GURL& url : entry.urls) {
      settings->SetWebsiteSettingDefaultScope(
          url, GURL(), ContentSettingsType::APP_BANNER, base::Value());
    }
  }
  settings->FlushLossyWebsiteSettings();
}

bool ProfileBasedBrowsingHistoryDriver::AllowHistoryDeletions() {
  return GetProfile()->GetPrefs()->GetBoolean(
      prefs::kAllowDeletingBrowserHistory);
}

bool ProfileBasedBrowsingHistoryDriver::ShouldHideWebHistoryUrl(
    const GURL& url) {
  return !CanAddURLToHistory(url);
}

history::WebHistoryService*
ProfileBasedBrowsingHistoryDriver::GetWebHistoryService() {
  return WebHistoryServiceFactory::GetForProfile(GetProfile());
}

void ProfileBasedBrowsingHistoryDriver::
    ShouldShowNoticeAboutOtherFormsOfBrowsingHistory(
        const syncer::SyncService* sync_service,
        history::WebHistoryService* history_service,
        base::OnceCallback<void(bool)> callback) {
  return browsing_data::ShouldShowNoticeAboutOtherFormsOfBrowsingHistory(
      sync_service, history_service, std::move(callback));
}
