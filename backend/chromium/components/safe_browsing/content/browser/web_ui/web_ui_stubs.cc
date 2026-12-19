// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: the chrome://safe-browsing debug page is not built. Safe
// Browsing code still reports events to WebUIInfoSingleton; with no page there
// is never a listener, so every report is dropped here.

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/no_destructor.h"
#include "build/build_config.h"
#include "components/safe_browsing/buildflags.h"
#include "components/safe_browsing/content/browser/web_ui/safe_browsing_ui.h"
#include "components/safe_browsing/content/browser/web_ui/web_ui_content_info_singleton.h"
#include "components/safe_browsing/core/browser/web_ui/safe_browsing_ui_util.h"
#include "components/safe_browsing/core/browser/web_ui/web_ui_info_singleton.h"

namespace safe_browsing {

namespace web_ui {
#if BUILDFLAG(SAFE_BROWSING_DOWNLOAD_PROTECTION) && !BUILDFLAG(IS_ANDROID)
TailoredVerdictOverrideData::TailoredVerdictOverrideData() = default;
TailoredVerdictOverrideData::~TailoredVerdictOverrideData() = default;
#endif
#if BUILDFLAG(SAFE_BROWSING_DOWNLOAD_PROTECTION)
DeepScanDebugData::DeepScanDebugData() = default;
DeepScanDebugData::DeepScanDebugData(const DeepScanDebugData&) = default;
DeepScanDebugData::~DeepScanDebugData() = default;
#endif
}  // namespace web_ui

WebUIInfoSingleton::WebUIInfoSingleton() = default;
WebUIInfoSingleton::~WebUIInfoSingleton() = default;

bool WebUIInfoSingleton::HasListener() {
  return false;
}
void WebUIInfoSingleton::AddToDownloadUrlsChecked(const std::vector<GURL>& urls,
                                                  DownloadCheckResult result) {}
void WebUIInfoSingleton::AddToClientDownloadRequestsSent(
    std::unique_ptr<ClientDownloadRequest> report_request) {}
void WebUIInfoSingleton::AddToClientDownloadResponsesReceived(
    std::unique_ptr<ClientDownloadResponse> response) {}
void WebUIInfoSingleton::AddToClientPhishingRequestsSent(
    std::unique_ptr<ClientPhishingRequest> client_phishing_request,
    std::string token) {}
void WebUIInfoSingleton::AddToClientPhishingResponsesReceived(
    std::unique_ptr<ClientPhishingResponse> response) {}
void WebUIInfoSingleton::AddToCSBRRsSent(
    std::unique_ptr<ClientSafeBrowsingReportRequest> csbrr) {}
void WebUIInfoSingleton::AddToPGEvents(const sync_pb::UserEventSpecifics& event) {
}
void WebUIInfoSingleton::AddToSecurityEvents(
    const sync_pb::GaiaPasswordReuse& event) {}
int WebUIInfoSingleton::AddToPGPings(const LoginReputationClientRequest& request,
                                     const std::string& oauth_token) {
  return -1;
}
void WebUIInfoSingleton::AddToPGResponses(
    int token,
    const LoginReputationClientResponse& response) {}
int WebUIInfoSingleton::AddToURTLookupPings(const RTLookupRequest& request,
                                            const std::string& oauth_token) {
  return -1;
}
void WebUIInfoSingleton::AddToURTLookupResponses(
    int token,
    const RTLookupResponse& response) {}
std::optional<int> WebUIInfoSingleton::AddToHPRTLookupPings(
    V5::SearchHashesRequest* inner_request,
    std::string relay_url_spec,
    std::string ohttp_key) {
  return std::nullopt;
}
void WebUIInfoSingleton::AddToHPRTLookupResponses(
    int token,
    V5::SearchHashesResponse* response) {}
void WebUIInfoSingleton::LogMessage(const std::string& message) {}
void WebUIInfoSingleton::AddToReportingEvents(
    const ::chrome::cros::reporting::proto::UploadEventsRequest& event,
    const base::DictValue& result) {}
void WebUIInfoSingleton::AddToReportingEvents(const base::DictValue& event) {}
#if BUILDFLAG(SAFE_BROWSING_DOWNLOAD_PROTECTION)
void WebUIInfoSingleton::AddToDeepScanRequests(
    bool per_profile_request,
    const std::string& access_token,
    const std::string& upload_info,
    const std::string& upload_url,
    const enterprise_connectors::ContentAnalysisRequest& request) {}
void WebUIInfoSingleton::AddToDeepScanResponses(
    const std::string& token,
    const std::string& status,
    const enterprise_connectors::ContentAnalysisResponse& response) {}
#endif  // BUILDFLAG(SAFE_BROWSING_DOWNLOAD_PROTECTION)

WebUIContentInfoSingleton::WebUIContentInfoSingleton() = default;
WebUIContentInfoSingleton::~WebUIContentInfoSingleton() = default;

// static
WebUIContentInfoSingleton* WebUIContentInfoSingleton::GetInstance() {
  static base::NoDestructor<WebUIContentInfoSingleton> instance;
  return instance.get();
}

void WebUIContentInfoSingleton::PostLogMessage(base::Time timestamp,
                                               const std::string& message) {}

CrSBLogMessage::CrSBLogMessage() = default;
CrSBLogMessage::~CrSBLogMessage() = default;

}  // namespace safe_browsing
