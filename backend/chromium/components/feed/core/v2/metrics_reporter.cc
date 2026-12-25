// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
#include "components/feed/core/v2/metrics_reporter.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <ratio>
#include <string>
#include <string_view>

#include "base/compiler_specific.h"
#include "base/feature_list.h"
#include "base/logging.h"
#include "base/metrics/histogram_functions.h"
#include "base/metrics/user_metrics.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "components/feed/core/v2/enums.h"
#include "components/feed/core/v2/feedstore_util.h"
#include "components/feed/core/v2/prefs.h"
#include "components/feed/core/v2/public/common_enums.h"
#include "components/feed/core/v2/public/feed_api.h"
#include "components/feed/core/v2/public/stream_type.h"
#include "components/feed/core/v2/public/web_feed_subscriptions.h"
#include "components/feed/feed_feature_list.h"

// Define a VVLOG macro for verbose logging. We want logging on release builds
// so that instrumentation tests can enable logs here. For official builds, use
// DVLOG instead to avoid any logging overhead.
#ifndef OFFICIAL_BUILD
#define VVLOG VLOG(2)
#else
#define VVLOG DVLOG(2)
#endif

namespace feed {
namespace {
StreamKind kStreamKinds[] = {StreamKind::kForYou, StreamKind::kFollowing,
                             StreamKind::kSingleWebFeed};
// TODO(crbug.com/40869325) Add kSingleWebFeed streams to metrics reporting
// below
using feed::FeedEngagementType;
using feed::FeedUserActionType;
// Maximum time to wait before declaring a load operation failed.
// For both ContentSuggestions.Feed.UserJourney.OpenFeed
// and ContentSuggestions.Feed.UserJourney.GetMore.
constexpr base::TimeDelta kLoadTimeout = base::Seconds(15);
// Maximum time to wait before declaring opening a card a failure.
// For ContentSuggestions.Feed.UserJourney.OpenCard.
constexpr base::TimeDelta kOpenTimeout = base::Seconds(20);
// For ContentSuggestions.Feed.TimeSpentInFeed, we want to get a measure
// of how much time the user is spending with the Feed. If the user stops
// interacting with the Feed, we stop counting it as time spent after this
// timeout.
constexpr base::TimeDelta kTimeSpentInFeedInteractionTimeout =
    base::Seconds(30);
// The maximum time between sequential interactions with the feed that are
// considered as a single visit.
constexpr base::TimeDelta kVisitTimeout = base::Minutes(5);
// A feed visit is "good" if the user spends at least this much time in the feed
// and scrolls at least once.
constexpr base::TimeDelta kGoodTimeInFeed = base::Minutes(1);
// A feed visit is "good" if the user spends at least this much time in an
// article.
constexpr base::TimeDelta kLongOpenTime = base::Seconds(10);
// When calculating time spent in feed for good visits, drop periods of
// viewport-stable feed viewing shorter than this.
constexpr base::TimeDelta kMinStableContentSliceVisibilityTime =
    base::Milliseconds(500);
// When calculating time spent in feed for good visits, cap long periods of
// viewport-stable feed viewing to this time.
constexpr base::TimeDelta kMaxStableContentSliceVisibilityTime =
    base::Seconds(30);

std::string LoadLatencyStepName(LoadLatencyTimes::StepKind kind) {
  switch (kind) {
    case LoadLatencyTimes::kTaskExecution:
      return "TaskStart";
    case LoadLatencyTimes::kLoadFromStore:
      return "LoadFromStore";
    case LoadLatencyTimes::kUploadActions:
      return "ActionUpload";
    case LoadLatencyTimes::kQueryRequest:
      return "QueryRequest";
    case LoadLatencyTimes::kStreamViewed:
      return "StreamView";
  }
}

UserSettingsOnStart GetUserSettingsOnStart(
    bool isEnabledByEnterprisePolicy,
    bool isFeedVisible,
    bool isSignedIn,
    bool isEnabled,
    const feedstore::Metadata& metadata) {
  if (!isEnabledByEnterprisePolicy)
    return UserSettingsOnStart::kFeedNotEnabledByPolicy;
  if (!isEnabled)
    return UserSettingsOnStart::kFeedNotEnabled;
  if (!isFeedVisible) {
    if (isSignedIn)
      return UserSettingsOnStart::kFeedNotVisibleSignedIn;
    return UserSettingsOnStart::kFeedNotVisibleSignedOut;
  }
  if (!isSignedIn)
    return UserSettingsOnStart::kSignedOut;

  const base::Time now = base::Time::Now();
  bool has_recent_data = false;
  for (const feedstore::Metadata::StreamMetadata& stream_meta :
       metadata.stream_metadata()) {
    base::TimeDelta delta = now - feedstore::FromTimestampMillis(
                                      stream_meta.last_fetch_time_millis());
    if (delta >= base::TimeDelta() && delta <= kUserSettingsMaxAge)
      has_recent_data = true;
  }

  if (!has_recent_data)
    return UserSettingsOnStart::kSignedInNoRecentData;

  if (metadata.web_and_app_activity_enabled()) {
    if (metadata.discover_personalization_enabled())
      return UserSettingsOnStart::kSignedInWaaOnDpOn;
    return UserSettingsOnStart::kSignedInWaaOnDpOff;
  } else {
    if (metadata.discover_personalization_enabled())
      return UserSettingsOnStart::kSignedInWaaOffDpOn;
    return UserSettingsOnStart::kSignedInWaaOffDpOff;
  }
}

void ReportSubscriptionCountAtEngagementTime(const StreamType& stream_type,
                                             int subscription_count) {
}

bool IsGoodExplicitInteraction(FeedUserActionType action) {
  switch (action) {
    case FeedUserActionType::kAddedToReadLater:
    case FeedUserActionType::kTappedFollowButton:
    case FeedUserActionType::kShare:
    case FeedUserActionType::kTappedAddToReadingList:
    case FeedUserActionType::kTappedDownload:
    case FeedUserActionType::kTappedOpenInNewIncognitoTab:
      return true;
    default:
      return false;
  }
}

}  // namespace
MetricsReporter::LoadStreamResultSummary::LoadStreamResultSummary() = default;
MetricsReporter::LoadStreamResultSummary::LoadStreamResultSummary(
    const LoadStreamResultSummary& src) = default;
MetricsReporter::LoadStreamResultSummary::~LoadStreamResultSummary() = default;

MetricsReporter::SurfaceWaiting::SurfaceWaiting() = default;
MetricsReporter::SurfaceWaiting::SurfaceWaiting(
    const feed::StreamType& stream_type,
    base::TimeTicks wait_start)
    : stream_type(stream_type), wait_start(wait_start) {}

MetricsReporter::SurfaceWaiting::~SurfaceWaiting() = default;
MetricsReporter::SurfaceWaiting::SurfaceWaiting(const SurfaceWaiting&) =
    default;
MetricsReporter::SurfaceWaiting::SurfaceWaiting(SurfaceWaiting&&) = default;
MetricsReporter::SurfaceWaiting& MetricsReporter::SurfaceWaiting::operator=(
    const SurfaceWaiting&) = default;
MetricsReporter::SurfaceWaiting& MetricsReporter::SurfaceWaiting::operator=(
    SurfaceWaiting&&) = default;

MetricsReporter::MetricsReporter(PrefService* profile_prefs)
    : profile_prefs_(profile_prefs), good_visit_state_(persistent_data_) {
  persistent_data_ = prefs::GetPersistentMetricsData(*profile_prefs_);
  ReportPersistentDataIfDayIsDone();
}

MetricsReporter::~MetricsReporter() {
  FinalizeMetrics();
}

void MetricsReporter::Initialize(Delegate* delegate) {
  delegate_ = delegate;
}

void MetricsReporter::OnMetadataInitialized(
    bool isEnabledByEnterprisePolicy,
    bool isFeedVisible,
    bool isSignedIn,
    bool isEnabled,
    const feedstore::Metadata& metadata) {
  UserSettingsOnStart settings =
      GetUserSettingsOnStart(isEnabledByEnterprisePolicy, isFeedVisible,
                             isSignedIn, isEnabled, metadata);
  delegate_->RegisterFeedUserSettingsFieldTrial(ToString(settings));
}

void MetricsReporter::OnEnterBackground() {
  FinalizeMetrics();
}

// Engagement Tracking.

void MetricsReporter::RecordInteraction(const StreamType& stream_type) {
  RecordEngagement(stream_type, /*scroll_distance_dp=*/0, /*interacted=*/true);
}

void MetricsReporter::TrackTimeSpentInFeed(bool interacted_or_scrolled) {
  if (time_in_feed_start_) {
    ReportPersistentDataIfDayIsDone();
    persistent_data_.accumulated_time_spent_in_feed +=
        std::min(kTimeSpentInFeedInteractionTimeout,
                 base::TimeTicks::Now() - *time_in_feed_start_);
    time_in_feed_start_ = std::nullopt;
  }

  if (interacted_or_scrolled) {
    time_in_feed_start_ = base::TimeTicks::Now();
  }
}

void MetricsReporter::FinalizeVisit() {
  bool has_engagement = false;
  for (const StreamKind& stream_type : kStreamKinds) {
    StreamStats& data = ForStream(StreamType(stream_type));
    if (!data.engaged_simple_reported)
      continue;
    has_engagement = true;
    data.engaged_reported = false;
    data.engaged_simple_reported = false;
    data.scrolled_reported = false;
  }
  if (has_engagement)
    TrackTimeSpentInFeed(false);
  combined_stats_.engaged_reported = false;
  combined_stats_.engaged_simple_reported = false;
  combined_stats_.scrolled_reported = false;
}

void MetricsReporter::RecordEngagement(const StreamType& stream_type,
                                       int scroll_distance_dp,
                                       bool interacted) {
  scroll_distance_dp = std::abs(scroll_distance_dp);
  // Determine if this interaction is part of a new feed 'visit'.
  base::TimeTicks now = base::TimeTicks::Now();
  if (now - visit_start_time_ > kVisitTimeout) {
    FinalizeVisit();
  }
  // Reset the last active time for visit measurement.
  visit_start_time_ = now;

  TrackTimeSpentInFeed(true);

  StreamStats& data = ForStream(stream_type);
  // Report the user as engaged-simple if they have scrolled any amount or
  // interacted with the card, and we have not already reported it for this
  // chrome run.
  if (!data.engaged_simple_reported && (scroll_distance_dp > 0 || interacted)) {
    data.engaged_simple_reported = true;
    if (!combined_stats_.engaged_simple_reported) {
      combined_stats_.engaged_simple_reported = true;
    }
  }

  // Report the user as engaged if they have scrolled more than the threshold or
  // interacted with the card, and we have not already reported it this chrome
  // run.
  const int kMinScrollThresholdDp = 160;  // 1 inch.
  if (!data.engaged_reported &&
      (scroll_distance_dp > kMinScrollThresholdDp || interacted)) {
    data.engaged_reported = true;
    if (!combined_stats_.engaged_reported) {
      // Reports subscription count for the specific feed and for the combined
      // histogram.
      delegate_->SubscribedWebFeedCount(base::BindOnce(
          [](const StreamType& st, int sc) {
            ReportSubscriptionCountAtEngagementTime(st, sc);
          },
          stream_type));

      combined_stats_.engaged_reported = true;
    } else {
      // Reports subscription count for the specific feed only.
      delegate_->SubscribedWebFeedCount(base::BindOnce(
          &ReportSubscriptionCountAtEngagementTime, stream_type));
    }
  }
}

void MetricsReporter::StreamScrollStart() {
  // Note that |TrackTimeSpentInFeed()| is called as a result of
  // |StreamScrolled()| as well. Tracking the start of scroll events ensures we
  // don't miss out on long and slow scrolling.
  TrackTimeSpentInFeed(true);
}

void MetricsReporter::StreamScrolled(const StreamType& stream_type,
                                     int distance_dp) {
  RecordEngagement(stream_type, distance_dp, /*interacted=*/false);

  StreamStats& data = ForStream(stream_type);
  if (!data.scrolled_reported) {
    data.scrolled_reported = true;
    if (!combined_stats_.scrolled_reported) {
      combined_stats_.scrolled_reported = true;
    }
  }

  good_visit_state_.OnScroll();
}

void MetricsReporter::ContentSliceViewed(const StreamType& stream_type,
                                         int index_in_stream,
                                         int stream_slice_count) {
  switch (stream_type.GetKind()) {
    case StreamKind::kForYou:
      break;
    case StreamKind::kFollowing:
      break;
    case StreamKind::kSingleWebFeed:
      break;
    case StreamKind::kUnknown:
      DCHECK(false) << "unknown feed kind";
      break;
  }
}

void MetricsReporter::FeedViewed(SurfaceId surface_id) {
  if (load_latencies_) {
    load_latencies_->StepComplete(LoadLatencyTimes::kStreamViewed);

    // Log latencies for debugging.
    if (VLOG_IS_ON(2)) {
      for (const LoadLatencyTimes::Step& step : load_latencies_->steps()) {
        VVLOG << "LoadStepLatency." << LoadLatencyStepName(step.kind) << " = "
              << step.latency;
      }
    }

    if (!load_latencies_recorded_) {
      // Use |load_latencies_recorded_| to only report load latencies once.
      // This generally will be the worst-case, since caches are likely to be
      // cold, a network request is more likely to be required, and Chrome
      // may be working on initializing other systems.
      load_latencies_recorded_ = true;
    }
    load_latencies_ = nullptr;
  }
  ReportOpenFeedIfNeeded(surface_id, true);
  good_visit_state_.ExtendOrStartNewVisit();
}

void MetricsReporter::OpenAction(const StreamType& stream_type,
                                 int index_in_stream,
                                 OpenActionType action_type) {
  CardOpenBegin(stream_type);
  RecordInteraction(stream_type);
  good_visit_state_.ExtendOrStartNewVisit();
}

void MetricsReporter::OpenVisitComplete(base::TimeDelta visit_time) {
  good_visit_state_.OnOpenComplete(visit_time);
}

void MetricsReporter::PageLoaded() {
  ReportCardOpenEndIfNeeded(true);
}

void MetricsReporter::OtherUserAction(const StreamType& stream_type,
                                      FeedUserActionType action_type) {
  VVLOG << "Feed OtherUserAction " << stream_type << " id=" << action_type;

  if (IsGoodExplicitInteraction(action_type)) {
    good_visit_state_.OnGoodExplicitInteraction();
  }

  switch (action_type) {
    case FeedUserActionType::kTappedOnCard:
    case FeedUserActionType::kTappedOpenInNewTab:
    case FeedUserActionType::kTappedOpenInNewTabInGroup:
      DCHECK(false) << "This should be reported with OpenAction() instead";
      break;
    case FeedUserActionType::kShownCard_DEPRECATED:
      DCHECK(false) << "deprecated";
      break;
    case FeedUserActionType::kOpenedFeedSurface:
      DCHECK(false) << "This should be reported with SurfaceOpened() instead";
      break;
    case FeedUserActionType::kTappedSendFeedback:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kTappedLearnMore:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kTappedHideStory:
      // TODO(crbug.com/40708979): This action is not visible to client code, so
      // not yet used.
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kTappedNotInterestedIn:
      // TODO(crbug.com/40708979): This action is not visible to client code, so
      // not yet used.
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kTappedManageInterests:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kTappedDownload:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kTappedAddToReadingList:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kOpenedContextMenu:
      break;
    case FeedUserActionType::kTappedOpenInNewIncognitoTab:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kTappedManageActivity:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kTappedManageReactions:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kShare:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kTappedManage:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kTappedManageHidden:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kTappedManageFollowing:
      RecordInteraction(stream_type);
      break;
    case FeedUserActionType::kAddedToReadLater:
    case FeedUserActionType::kTappedFollowButton:
    case FeedUserActionType::kEphemeralChange:
    case FeedUserActionType::kEphemeralChangeRejected:
    case FeedUserActionType::kTappedTurnOn:
    case FeedUserActionType::kTappedTurnOff:
    case FeedUserActionType::kClosedContextMenu:
    case FeedUserActionType::kEphemeralChangeCommited:
    case FeedUserActionType::kOpenedDialog:
    case FeedUserActionType::kClosedDialog:
    case FeedUserActionType::kShowSnackbar:
    case FeedUserActionType::kOpenedNativeActionSheet:
    case FeedUserActionType::kOpenedNativeContextMenu:
    case FeedUserActionType::kClosedNativeContextMenu:
    case FeedUserActionType::kOpenedNativePulldownMenu:
    case FeedUserActionType::kClosedNativePulldownMenu:
    case FeedUserActionType::kTappedFollowOnManagementSurface:
    case FeedUserActionType::kTappedUnfollowOnManagementSurface:
    case FeedUserActionType::kTappedFollowOnFollowAccelerator:
    case FeedUserActionType::kTappedFollowTryAgainOnSnackbar:
    case FeedUserActionType::kTappedRefollowAfterUnfollowOnSnackbar:
    case FeedUserActionType::kTappedUnfollowTryAgainOnSnackbar:
    case FeedUserActionType::kTappedGoToFeedPostFollowActiveHelp:
    case FeedUserActionType::kTappedDismissPostFollowActiveHelp:
    case FeedUserActionType::kTappedDiscoverFeedPreview:
    case FeedUserActionType::kOpenedAutoplaySettings:
    case FeedUserActionType::kTappedUnfollowButton:
    case FeedUserActionType::kTappedGoToFeedOnSnackbar:
    case FeedUserActionType::kFollowingFeedSelectedGroupByPublisher:
    case FeedUserActionType::kFollowingFeedSelectedSortByLatest:
    case FeedUserActionType::kTappedFollowOnRecommendationFollowAccelerator:
    case FeedUserActionType::kTappedGotItFeedPostFollowActiveHelp:
    case FeedUserActionType::kTappedRefreshFollowingFeedOnSnackbar:
    case FeedUserActionType::kNonSwipeManualRefresh:
      // Nothing additional for these actions. Note that some of these are iOS
      // only.

      break;
  }
}

void MetricsReporter::OtherUserAction(FeedUserActionType action_type) {
  if (IsGoodExplicitInteraction(action_type)) {
    good_visit_state_.OnGoodExplicitInteraction();
  }
}

void MetricsReporter::ReportStableContentSliceVisibilityTimeForGoodVisits(
    base::TimeDelta delta) {
  good_visit_state_.AddTimeInFeed(delta);
}

void MetricsReporter::SurfaceOpened(
    const StreamType& stream_type,
    SurfaceId surface_id,
    SingleWebFeedEntryPoint single_web_feed_entry_point) {
  VVLOG << "Feed SurfaceOpened " << stream_type << " id=" << surface_id;
  ReportPersistentDataIfDayIsDone();
  surfaces_waiting_for_content_.emplace(
      surface_id, SurfaceWaiting{stream_type, base::TimeTicks::Now()});
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&MetricsReporter::ReportOpenFeedIfNeeded, GetWeakPtr(),
                     surface_id, false),
      kLoadTimeout);
}

void MetricsReporter::SurfaceClosed(SurfaceId surface_id) {
  VVLOG << "Feed SurfaceClosed " << surface_id;
  ReportOpenFeedIfNeeded(surface_id, false);
  ReportGetMoreIfNeeded(surface_id, false);
}

void MetricsReporter::FinalizeMetrics() {
  FinalizeVisit();
  ReportCardOpenEndIfNeeded(false);
  for (auto iter = surfaces_waiting_for_content_.begin();
       iter != surfaces_waiting_for_content_.end();) {
    ReportOpenFeedIfNeeded((iter++)->first, false);
  }
  for (auto iter = surfaces_waiting_for_more_content_.begin();
       iter != surfaces_waiting_for_more_content_.end();) {
    ReportGetMoreIfNeeded((iter++)->first, false);
  }
  prefs::SetPersistentMetricsData(persistent_data_, *profile_prefs_);
}

void MetricsReporter::ReportOpenFeedIfNeeded(SurfaceId surface_id,
                                             bool success) {
  auto iter = surfaces_waiting_for_content_.find(surface_id);
  if (iter == surfaces_waiting_for_content_.end())
    return;
  SurfaceWaiting surface_waiting = std::move(iter->second);
  surfaces_waiting_for_content_.erase(iter);
}

void MetricsReporter::ReportGetMoreIfNeeded(SurfaceId surface_id,
                                            bool success) {
  auto iter = surfaces_waiting_for_more_content_.find(surface_id);
  if (iter == surfaces_waiting_for_more_content_.end())
    return;
  SurfaceWaiting surface_waiting = std::move(iter->second);
  surfaces_waiting_for_more_content_.erase(iter);
}

void MetricsReporter::CardOpenBegin(const StreamType& stream_type) {
  ReportCardOpenEndIfNeeded(false);
  pending_open_ = {stream_type, base::TimeTicks::Now()};
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&MetricsReporter::CardOpenTimeout, GetWeakPtr(),
                     pending_open_.wait_start),
      kOpenTimeout);
}

void MetricsReporter::CardOpenTimeout(base::TimeTicks start_ticks) {
  if (pending_open_ && start_ticks == pending_open_.wait_start)
    ReportCardOpenEndIfNeeded(false);
}

void MetricsReporter::ReportCardOpenEndIfNeeded(bool success) {
  if (!pending_open_)
    return;

  pending_open_ = {};
}

void MetricsReporter::OnLoadStream(
    const StreamType& stream_type,
    const LoadStreamResultSummary& result_summary,
    const ContentStats& content_stats,
    std::unique_ptr<LoadLatencyTimes> load_latencies) {
  LoadStreamStatus load_from_store_status =
      result_summary.load_from_store_status;
  LoadStreamStatus final_status = result_summary.final_status;
  bool is_initial_load = result_summary.is_initial_load;
  bool loaded_new_content_from_network =
      result_summary.loaded_new_content_from_network;
  base::TimeDelta stored_content_age = result_summary.stored_content_age;
  std::optional<feedstore::Metadata::StreamMetadata> stream_metadata =
      result_summary.stream_metadata;
  ContentOrder content_order = result_summary.content_order;
  VVLOG << "OnLoadStream load_from_store_status=" << load_from_store_status
        << " final_status=" << final_status;
  load_latencies_ = std::move(load_latencies);

  if (stream_metadata.has_value()) {
    feedstore::Metadata::StreamMetadata::ContentLifetime content_lifetime =
        stream_metadata->content_lifetime();
    base::TimeDelta content_lifetime_stale_age_delta =
        base::Milliseconds(content_lifetime.stale_age_ms());

    base::TimeDelta content_lifetime_invalid_age_delta =
        base::Milliseconds(content_lifetime.invalid_age_ms());
  }

  if (!is_initial_load)
    return;

  if (stream_type.IsWebFeed()) {
    delegate_->SubscribedWebFeedCount(base::BindOnce(
        &MetricsReporter::ReportFollowCountOnLoad, base::Unretained(this),
        /*content_shown=*/content_stats.card_count != 0));
  }
}

void MetricsReporter::OnManualRefresh(const StreamType& stream_type,
                                      const feedstore::Metadata& metadata,
                                      const ContentHashSet& content_hashes) {
  if (!stream_type.IsForYou())
    return;
  const feedstore::Metadata::StreamMetadata* stream_metadata =
      FindMetadataForStream(metadata, stream_type);
  if (stream_metadata == nullptr)
    return;

  int viewed_count = 0;
  int viewed_percentage = 0;
  if (content_hashes.original_hashes().size() > 0) {
    viewed_count = stream_metadata->viewed_content_hashes_size();
    viewed_percentage =
        100 * viewed_count / content_hashes.original_hashes().size();
  }
}

void MetricsReporter::OnLoadMoreBegin(const StreamType& stream_type,
                                      SurfaceId surface_id) {
  ReportGetMoreIfNeeded(surface_id, false);
  surfaces_waiting_for_more_content_.emplace(
      surface_id, SurfaceWaiting{stream_type, base::TimeTicks::Now()});

  base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&MetricsReporter::ReportGetMoreIfNeeded, GetWeakPtr(),
                     surface_id, false),
      kLoadTimeout);
}

void MetricsReporter::SurfaceReceivedContent(SurfaceId surface_id) {
  ReportGetMoreIfNeeded(surface_id, true);
}

void MetricsReporter::ReportPersistentDataIfDayIsDone() {
  // Reset the persistent data if 24 hours have elapsed, or if it has never
  // been initialized.
  bool reset_data = false;
  if (persistent_data_.current_day_start.is_null()) {
    reset_data = true;
  } else {
    // Report metrics if 24 hours have passed since the day started.
    const base::TimeDelta since_day_start =
        (base::Time::Now() - persistent_data_.current_day_start);
    if (since_day_start > base::Days(1)
        // Allow up to 1 hour of negative delta, for expected clock changes.
        || since_day_start < -base::Hours(1)) {
      reset_data = true;
    }
  }

  if (reset_data) {
    persistent_data_ = PersistentMetricsData();
    persistent_data_.current_day_start = base::Time::Now().LocalMidnight();
    prefs::SetPersistentMetricsData(persistent_data_, *profile_prefs_);
  }
}

MetricsReporter::StreamStats& MetricsReporter::ForStream(
    const StreamType& stream_type) {
  switch (stream_type.GetKind()) {
    case StreamKind::kForYou:
      return for_you_stats_;
    case StreamKind::kFollowing:
    case StreamKind::kSingleWebFeed:
      return web_feed_stats_;
    case StreamKind::kUnknown:
      DCHECK(false) << "unknown feed kind";
      return web_feed_stats_;
  }
}

void MetricsReporter::ReportFollowCountOnLoad(bool content_shown,
                                              int subscription_count) {
}

MetricsReporter::GoodVisitState::GoodVisitState(PersistentMetricsData& data)
    : data_(data) {}

void MetricsReporter::GoodVisitState::OnScroll() {
  ExtendOrStartNewVisit();
  data_->did_scroll_in_visit = true;
  if (data_->time_in_feed_for_good_visit >= kGoodTimeInFeed) {
    MaybeReportGoodVisit();
  }
}

void MetricsReporter::GoodVisitState::OnGoodExplicitInteraction() {
  ExtendOrStartNewVisit();
  MaybeReportGoodVisit();
}

void MetricsReporter::GoodVisitState::OnOpenComplete(
    base::TimeDelta open_duration) {
  if (open_duration >= kLongOpenTime) {
    MaybeReportGoodVisit();
  }
}

void MetricsReporter::GoodVisitState::ExtendOrStartNewVisit() {
  const base::Time now = base::Time::Now();

  // Reset visit state if enough time has passed since visit_end_.
  if (now - data_->visit_end >= kVisitTimeout) {
    Reset();
  }

  if (data_->visit_start == base::Time()) {
    data_->visit_start = now;
  }
  data_->visit_end = now;
}

void MetricsReporter::GoodVisitState::AddTimeInFeed(base::TimeDelta time) {
  if (time < kMinStableContentSliceVisibilityTime) {
    return;
  }

  if (time > kMaxStableContentSliceVisibilityTime) {
    time = kMaxStableContentSliceVisibilityTime;
  }

  ExtendOrStartNewVisit();

  data_->time_in_feed_for_good_visit += time;
  if (data_->did_scroll_in_visit &&
      data_->time_in_feed_for_good_visit >= kGoodTimeInFeed) {
    MaybeReportGoodVisit();
  }
}

void MetricsReporter::GoodVisitState::MaybeReportGoodVisit() {
  if (data_->did_report_good_visit) {
    return;
  }
  data_->did_report_good_visit = true;
}

void MetricsReporter::GoodVisitState::Reset() {
  data_->visit_start = base::Time();
  data_->visit_end = base::Time();
  data_->did_report_good_visit = false;
  data_->time_in_feed_for_good_visit = base::Seconds(0);
  data_->did_scroll_in_visit = false;
}

}  // namespace feed
