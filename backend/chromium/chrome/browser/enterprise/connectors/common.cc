// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/enterprise/connectors/common.h"

#include "base/metrics/histogram_functions.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/enterprise/connectors/analysis/content_analysis_downloads_delegate.h"
#include "chrome/browser/enterprise/connectors/connectors_service.h"
#include "chrome/browser/enterprise/util/affiliation.h"
#include "chrome/browser/policy/dm_token_utils.h"
#include "chrome/browser/signin/identity_manager_factory.h"
#include "components/enterprise/connectors/core/features.h"
#include "extensions/common/constants.h"


#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
#include "chrome/browser/enterprise/signin/enterprise_signin_prefs.h"
#include "components/prefs/pref_service.h"
#endif

#if BUILDFLAG(SAFE_BROWSING_AVAILABLE)
#include "chrome/browser/safe_browsing/cloud_content_scanning/cloud_binary_upload_service_factory.h"
#include "components/enterprise/connectors/core/cloud_content_scanning/binary_upload_service.h"

using safe_browsing::CloudBinaryUploadServiceFactory;
#endif  // BUILDFLAG(SAFE_BROWSING_AVAILABLE)

#if BUILDFLAG(ENTERPRISE_CONTENT_ANALYSIS)
#include "chrome/browser/enterprise/connectors/analysis/content_analysis_dialog_controller.h"
#endif  // BUILDFLAG(ENTERPRISE_CONTENT_ANALYSIS)

#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "chrome/browser/enterprise/connectors/reporting/realtime_reporting_client.h"
#include "chrome/browser/enterprise/connectors/reporting/realtime_reporting_client_factory.h"
#include "chrome/browser/extensions/api/safe_browsing_private/safe_browsing_private_event_router.h"
#include "components/enterprise/common/proto/synced/browser_events.pb.h"
#include "components/enterprise/connectors/core/reporting_utils.h"
#include "components/policy/core/common/cloud/realtime_reporting_job_configuration.h"
#endif  // BUILDFLAG(ENABLE_EXTENSIONS)

namespace enterprise_connectors {

namespace {

#if BUILDFLAG(ENTERPRISE_CONTENT_ANALYSIS)
// URL chain limit for nested iFrames.
constexpr int kMaxFrameUrls = 10;

bool ContentAnalysisActionAllowsDataUse(TriggeredRule::Action action) {
  switch (action) {
    case TriggeredRule::ACTION_UNSPECIFIED:
    case TriggeredRule::REPORT_ONLY:
      return true;
    case TriggeredRule::WARN:
    case TriggeredRule::BLOCK:
    case TriggeredRule::FORCE_SAVE_TO_CLOUD:
      return false;
  }
}

google::protobuf::RepeatedPtrField<std::string> CollectFrameUrlsImpl(
    content::WebContents* web_contents) {
  google::protobuf::RepeatedPtrField<std::string> frame_urls;

  if (!web_contents) {
    return frame_urls;
  }

  content::RenderFrameHost* current_frame = web_contents->GetFocusedFrame();

  // Traverse upwards and add URLs to the chain, stopping before the outermost
  // frame.
  while (current_frame && frame_urls.size() < kMaxFrameUrls) {
    content::RenderFrameHost* parent =
        current_frame->GetParentOrOuterDocumentOrEmbedder();
    if (!parent) {
      // Already at outermost frame.
      break;
    }

    // Skip internal extension resources, blob URLs, and about:blank pages from
    // being scanned.
    const GURL& url = current_frame->GetLastCommittedURL();
    if (!(url.SchemeIs(extensions::kExtensionScheme) ||
          url.SchemeIs(url::kAboutScheme) || url.SchemeIs(url::kBlobScheme))) {
      *frame_urls.Add() = url.spec();
    }

    current_frame = parent;
  }

  return frame_urls;
}
#endif  // BUILDFLAG(ENTERPRISE_CONTENT_ANALYSIS)

#if BUILDFLAG(SAFE_BROWSING_AVAILABLE)
bool ShouldAllowDeepScanOnLargeOrEncryptedFiles(
    ScanRequestUploadResult result,
    bool block_large_files,
    bool block_password_protected_files) {
  return (result == ScanRequestUploadResult::kFileTooLarge &&
          !block_large_files) ||
         (result == ScanRequestUploadResult::kFileEncrypted &&
          !block_password_protected_files);
}
#endif  // BUILDFLAG(SAFE_BROWSING_AVAILABLE)

}  // namespace

policy::BrowserPolicyConnector* GetBrowserPolicyConnector() {
  return g_browser_process ? g_browser_process->browser_policy_connector()
                           : nullptr;
}

#if BUILDFLAG(ENTERPRISE_CONTENT_ANALYSIS)
RequestHandlerResult CalculateRequestHandlerResult(
    const AnalysisSettings& settings,
    ScanRequestUploadResult upload_result,
    const ContentAnalysisResponse& response) {
  std::string tag;
  auto action = GetHighestPrecedenceAction(response, &tag);

  bool file_complies = ResultShouldAllowDataUse(settings, upload_result) &&
                       ContentAnalysisActionAllowsDataUse(action);

  RequestHandlerResult result;
  result.complies = file_complies;
  result.request_token = response.request_token();
  result.tag = tag;

  if (file_complies) {
    result.final_result = FinalContentAnalysisResult::SUCCESS;
    return result;
  }

  // If file is non-compliant, map it to the specific case.
  //
  // We should check if the action is `WARN` or `BLOCK` before `FILE_TOO_LARGE`
  // or `FILE_ENCRYPTED`, because the server could issue a `WARN` or `BLOCK`
  // verdict based on the metadata of large or encrypted files.
  if (ResultIsFailClosed(upload_result)) {
    DVLOG(1) << __func__ << ": result mapped to fail-closed.";
    result.final_result = FinalContentAnalysisResult::FAIL_CLOSED;
  } else if (action == TriggeredRule::WARN) {
    result.final_result = FinalContentAnalysisResult::WARNING;
  } else if (action == TriggeredRule::BLOCK) {
    result.final_result = FinalContentAnalysisResult::FAILURE;
  } else if (upload_result == ScanRequestUploadResult::kFileTooLarge) {
    result.final_result = FinalContentAnalysisResult::LARGE_FILES;
  } else if (upload_result == ScanRequestUploadResult::kFileEncrypted) {
    result.final_result = FinalContentAnalysisResult::ENCRYPTED_FILES;
  } else {
    result.final_result = FinalContentAnalysisResult::FAILURE;
  }

  for (const auto& response_result : response.results()) {
    if (!response_result.has_status() ||
        response_result.status() != ContentAnalysisResponse::Result::SUCCESS) {
      continue;
    }
    for (const auto& rule : response_result.triggered_rules()) {
      // Ensures that lower precedence actions custom messages are skipped. The
      // message shown is arbitrary for rules with the same precedence.
      if (rule.action() == action && rule.has_custom_rule_message()) {
        result.custom_rule_message = rule.custom_rule_message();
      }
    }
  }
  return result;
}
#endif  // BUILDFLAG(ENTERPRISE_CONTENT_ANALYSIS)

const char SavePackageScanningData::kKey[] =
    "enterprise_connectors.save_package_scanning_key";
SavePackageScanningData::SavePackageScanningData(
    content::SavePackageAllowedCallback callback)
    : callback(std::move(callback)) {}
SavePackageScanningData::~SavePackageScanningData() = default;

void RunSavePackageScanningCallback(download::DownloadItem* item,
                                    bool allowed) {
  DCHECK(item);

  auto* data = static_cast<SavePackageScanningData*>(
      item->GetUserData(SavePackageScanningData::kKey));
  if (data && !data->callback.is_null())
    std::move(data->callback).Run(allowed);
}

bool IncludeDeviceInfo(Profile* profile, bool per_profile) {
  // A browser managed through the device can send device info.
  if (!per_profile) {
    return true;
  }

  // An unmanaged browser shouldn't share its device info for privacy reasons.
  if (!policy::GetDMToken(profile).is_valid()) {
    return false;
  }

  // A managed device can share its info with the profile if they are
  // affiliated.
  return enterprise_util::IsProfileAffiliated(profile);
}

std::string GetProfileEmail(Profile* profile) {
  if (!profile) {
    return std::string();
  }

  std::string email =
      GetProfileEmail(IdentityManagerFactory::GetForProfile(profile));

#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)
  if (email.empty()) {
    email = profile->GetPrefs()->GetString(
        enterprise_signin::prefs::kProfileUserEmail);
  }
#endif  // BUILDFLAG(IS_WIN) || BUILDFLAG(IS_MAC) || BUILDFLAG(IS_LINUX)

  return email;
}

google::protobuf::RepeatedPtrField<std::string> CollectFrameUrls(
    content::WebContents* web_contents,
    DeepScanAccessPoint access_point) {
#if BUILDFLAG(ENTERPRISE_CONTENT_ANALYSIS)
  if (!base::FeatureList::IsEnabled(kEnterpriseIframeDlpRulesSupport)) {
    return google::protobuf::RepeatedPtrField<std::string>();
  }

  google::protobuf::RepeatedPtrField<std::string> frame_urls =
      CollectFrameUrlsImpl(web_contents);

  // For the histogram, we count the tab URL to differentiate between cases
  // where there is no tab and tabs with no iframes.
  size_t full_chain_size = web_contents ? frame_urls.size() + 1 : 0;
  base::UmaHistogramCustomCounts(
      base::JoinString(
          {"Enterprise.IframeDlpRulesSupport",
           DeepScanAccessPointToString(access_point), "UrlChainSize"},
          "."),
      full_chain_size, 1, kMaxFrameUrls, 10);

  return frame_urls;
#else
  return google::protobuf::RepeatedPtrField<std::string>();
#endif
}

#if BUILDFLAG(SAFE_BROWSING_AVAILABLE)
bool IsResumableUpload(const BinaryUploadRequest& request) {
  if (safe_browsing::IsConsumerScanRequest(request) ||
      !request.cloud_or_local_settings().is_cloud_analysis()) {
    return false;
  }
  // Use the Resumable request protocol only for image pastes and
  // non-paste requests.
  return request.content_analysis_request().analysis_connector() !=
             enterprise_connectors::AnalysisConnector::BULK_DATA_ENTRY ||
         request.image_paste();
}

bool CloudMultipartResultIsFailure(ScanRequestUploadResult result) {
  return result != ScanRequestUploadResult::kSuccess;
}

bool CloudResumableResultIsFailure(ScanRequestUploadResult result,
                                   bool block_large_files,
                                   bool block_password_protected_files) {
  return result != ScanRequestUploadResult::kSuccess &&
         !ShouldAllowDeepScanOnLargeOrEncryptedFiles(
             result, block_large_files, block_password_protected_files);
}

bool LocalResultIsFailure(ScanRequestUploadResult result) {
  return result != ScanRequestUploadResult::kSuccess &&
         result != ScanRequestUploadResult::kFileTooLarge &&
         result != ScanRequestUploadResult::kFileEncrypted;
}

bool ResultIsFailClosed(ScanRequestUploadResult result) {
  return result == ScanRequestUploadResult::kUploadFailure ||
         result == ScanRequestUploadResult::kTimeout ||
         result == ScanRequestUploadResult::kFailedToGetToken ||
         result == ScanRequestUploadResult::kTooManyRequests ||
         result == ScanRequestUploadResult::kUnknown ||
         result == ScanRequestUploadResult::kIncompleteResponse;
}

bool ResultShouldAllowDataUse(const AnalysisSettings& settings,
                              ScanRequestUploadResult upload_result) {
  bool default_action_allow_data_use =
      settings.default_action == DefaultAction::kAllow;

  // Keep this implemented as a switch instead of a simpler if statement so that
  // new values added to ScanRequestUploadResult cause a compiler error.
  switch (upload_result) {
    case ScanRequestUploadResult::kSuccess:
    // UNAUTHORIZED allows data usage since it's a result only obtained if the
    // browser is not authorized to perform deep scanning. It does not make
    // sense to block data in this situation since no actual scanning of the
    // data was performed, so it's allowed.
    case ScanRequestUploadResult::kUnauthorized:
      return true;

    case ScanRequestUploadResult::kUploadFailure:
    case ScanRequestUploadResult::kTimeout:
    case ScanRequestUploadResult::kFailedToGetToken:
    case ScanRequestUploadResult::kTooManyRequests:
    case ScanRequestUploadResult::kUnknown:
    case ScanRequestUploadResult::kIncompleteResponse:
      DVLOG(1) << __func__
               << ": handled by fail-closed settings, "
                  "default_action_allow_data_use="
               << default_action_allow_data_use;
      return default_action_allow_data_use;

    case ScanRequestUploadResult::kFileTooLarge:
      return !settings.block_large_files;

    case ScanRequestUploadResult::kFileEncrypted:
      return !settings.block_password_protected_files;
  }
}

EventResult CalculateEventResult(const AnalysisSettings& settings,
                                 bool allowed_by_scan_result,
                                 bool should_warn) {
  bool wait_for_verdict =
      settings.block_until_verdict == BlockUntilVerdict::kBlock;
  return (allowed_by_scan_result || !wait_for_verdict)
             ? EventResult::ALLOWED
             : (should_warn ? EventResult::WARNED : EventResult::BLOCKED);
}

BinaryUploadService* GetBinaryUploadServiceForConnector(
    Profile* profile,
    const enterprise_connectors::AnalysisSettings& settings) {
  DCHECK(settings.cloud_or_local_settings.is_cloud_analysis());
  return CloudBinaryUploadServiceFactory::GetForProfile(profile);
}

#endif  // BUILDFLAG(SAFE_BROWSING_AVAILABLE)

#if BUILDFLAG(ENTERPRISE_CONTENT_ANALYSIS)
bool ShouldPromptReviewForDownload(
    Profile* profile,
    const download::DownloadItem* download_item) {
  // Review dialog only appears if custom UI has been set by the admin or custom
  // rule message present in download item.
  if (!download_item) {
    return false;
  }
  download::DownloadDangerType danger_type = download_item->GetDangerType();
  if (danger_type == download::DOWNLOAD_DANGER_TYPE_SENSITIVE_CONTENT_WARNING ||
      danger_type == download::DOWNLOAD_DANGER_TYPE_SENSITIVE_CONTENT_BLOCK) {
    return ConnectorsServiceFactory::GetForBrowserContext(profile)
               ->HasExtraUiToDisplay(AnalysisConnector::FILE_DOWNLOADED,
                                     kDlpTag) ||
           GetDownloadsCustomRuleMessage(download_item, danger_type);
  } else if (danger_type == download::DOWNLOAD_DANGER_TYPE_DANGEROUS_FILE ||
             danger_type == download::DOWNLOAD_DANGER_TYPE_DANGEROUS_URL ||
             danger_type == download::DOWNLOAD_DANGER_TYPE_DANGEROUS_CONTENT) {
    return ConnectorsServiceFactory::GetForBrowserContext(profile)
        ->HasExtraUiToDisplay(AnalysisConnector::FILE_DOWNLOADED, kMalwareTag);
  }
  return false;
}

void ShowDownloadReviewDialog(const std::u16string& filename,
                              Profile* profile,
                              download::DownloadItem* download_item,
                              content::WebContents* web_contents,
                              base::OnceClosure keep_closure,
                              base::OnceClosure discard_closure) {
  auto state = FinalContentAnalysisResult::FAILURE;
  download::DownloadDangerType danger_type = download_item->GetDangerType();

  if (danger_type == download::DOWNLOAD_DANGER_TYPE_SENSITIVE_CONTENT_WARNING) {
    state = FinalContentAnalysisResult::WARNING;
  }

  const char* tag =
      (danger_type ==
                   download::DOWNLOAD_DANGER_TYPE_SENSITIVE_CONTENT_WARNING ||
               danger_type ==
                   download::DOWNLOAD_DANGER_TYPE_SENSITIVE_CONTENT_BLOCK
           ? kDlpTag
           : kMalwareTag);

  auto* connectors_service =
      ConnectorsServiceFactory::GetForBrowserContext(profile);

  std::u16string custom_message =
      connectors_service
          ->GetCustomMessage(AnalysisConnector::FILE_DOWNLOADED, tag)
          .value_or(u"");
  GURL learn_more_url =
      connectors_service
          ->GetLearnMoreUrl(AnalysisConnector::FILE_DOWNLOADED, tag)
          .value_or(GURL());

  bool bypass_justification_required =
      connectors_service->GetBypassJustificationRequired(
          AnalysisConnector::FILE_DOWNLOADED, tag);

  // This dialog opens itself, and is thereafter owned by constrained window
  // code.
  new ContentAnalysisDialogController(
      std::make_unique<ContentAnalysisDownloadsDelegate>(
          filename, custom_message, learn_more_url,
          bypass_justification_required, std::move(keep_closure),
          std::move(discard_closure), download_item,
          GetDownloadsCustomRuleMessage(download_item, danger_type)
              .value_or(ContentAnalysisResponse::Result::TriggeredRule::
                            CustomRuleMessage())),
      true,  // Downloads are always cloud-based for now.
      web_contents, DeepScanAccessPoint::DOWNLOAD,
      /* file_count */ 1, state, download_item);
}

#endif  // BUILDFLAG(ENTERPRISE_CONTENT_ANALYSIS)

}  // namespace enterprise_connectors
