// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_NEARBY_SHARING_NEARBY_SHARE_METRICS_H_
#define CHROME_BROWSER_NEARBY_SHARING_NEARBY_SHARE_METRICS_H_

#include <optional>

#include "base/time/time.h"
#include "chrome/browser/nearby_sharing/nearby_share_feature_status.h"
#include "chrome/browser/nearby_sharing/nearby_share_feature_usage_metrics.h"
#include "chrome/browser/nearby_sharing/share_target.h"
#include "chrome/browser/nearby_sharing/transfer_metadata.h"
#include "chrome/browser/profiles/profile.h"
#include "chromeos/ash/services/nearby/public/mojom/nearby_connections_types.mojom.h"
#include "chromeos/ash/services/nearby/public/mojom/nearby_decoder_types.mojom.h"
#include "chromeos/ash/services/nearby/public/mojom/nearby_share_target_types.mojom.h"

enum class NearbyShareError;

// LINT.ThenChange(//tools/metrics/histograms/metadata/nearby/enums.xml:NearbyShareBackgroundScanningDeviceNearbySharingNotificationFlowEvent)

// LINT.ThenChange(//tools/metrics/histograms/metadata/nearby/enums.xml:NearbyShareBackgroundScanningSetupNotificationFlowEvent)

enum class PayloadFileOperation {
  kOpen,
  kRead,
};

// LINT.ThenChange(//tools/metrics/histograms/metadata/nearby/enums.xml:NearbySharePairedKeyVerificationError)

std::string GetMediumName(nearby::connections::mojom::Medium medium);

void RecordNearbyShareEnabledMetric(NearbyShareEnabledState state);

void RecordNearbySharePayloadFileOperationMetrics(
    Profile* profile,
    const ShareTarget& share_target,
    PayloadFileOperation operation,
    const bool success);

void RecordNearbyShareTransferFinalStatusMetric(
    NearbyShareFeatureUsageMetrics* feature_usage_metrics,
    bool is_incoming,
    nearby_share::mojom::ShareTargetType type,
    TransferMetadata::Status status,
    bool is_known,
    bool for_self_share,
    bool is_screen_locked);

#endif  // CHROME_BROWSER_NEARBY_SHARING_NEARBY_SHARE_METRICS_H_
