// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_HISTORY_CORE_BROWSER_HISTORY_TYPES_H_
#define COMPONENTS_HISTORY_CORE_BROWSER_HISTORY_TYPES_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/callback_forward.h"
#include "base/time/time.h"
#include "base/types/id_type.h"
#include "components/history/core/browser/history_context.h"
#include "components/history/core/browser/url_row.h"
#include "components/sessions/core/session_id.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"

namespace history {

// Container for a list of URLs.
using RedirectList = std::vector<GURL>;

using SegmentID = int64_t;  // URL segments for the most visited view.

// The enumeration of all possible sources of visits is listed below.
// The source will be propagated along with a URL or a visit item
// and eventually be stored in the history database,
// visit_source table specifically.
// Different from page transition types, they describe the origins of visits.
// (Warning): Please don't change any existing values while it is ok to add
// new values when needed.
enum VisitSource {
  SOURCE_SYNCED = 0,     // Synchronized from somewhere else.
  SOURCE_BROWSED = 1,    // User browsed.
  SOURCE_EXTENSION = 2,  // Added by an extension.
  SOURCE_FIREFOX_IMPORTED = 3,
  SOURCE_IE_IMPORTED = 4,
  SOURCE_SAFARI_IMPORTED = 5,
  SOURCE_ACTOR = 6,  // Added by the GLIC actor.
  SOURCE_OS_MIGRATION_IMPORTED = 7,
};

// Corresponds to the "id" column of the "visits" SQL table.
using VisitID = int64_t;
// `kInvalidVisitID` is 0 because SQL AUTOINCREMENT's very first row has
// "id" == 1. Therefore any 0 VisitID is a sentinel null-like value.
inline constexpr VisitID kInvalidVisitID = 0;
// Corresponds to the "id" column of the "visited_links" SQL table.
using VisitedLinkID = int64_t;
// `kInvalidVisitedLinkID` is 0 because SQL AUTOINCREMENT's very first row has
// "id" == 1. Therefore any 0 VisitedLinkID is a sentinel null-like value.
inline constexpr VisitedLinkID kInvalidVisitedLinkID = 0;

// Constant used to represent that no app_id is used for matching.
inline constexpr std::optional<std::string> kNoAppIdFilter;

// Corresponds to the `cluster_id` column of the `clusters` and
// `clusters_and_visits` SQL tables.
using ClusterId = base::IdType64<class ClusterIdTag>;

// VisitRow -------------------------------------------------------------------

// Holds all information associated with a specific visit. A visit holds time
// and referrer information for one time a URL is visited.
class VisitRow {
 public:
  VisitRow();
  VisitRow(URLID arg_url_id,
           base::Time arg_visit_time,
           VisitID arg_referring_visit,
           ui::PageTransition arg_transition,
           SegmentID arg_segment_id,
           bool arg_incremented_omnibox_typed_score,
           VisitID arg_opener_visit);
  ~VisitRow();
  VisitRow(const VisitRow&);

  // Compares two visits based on dates, for sorting.
  bool operator<(const VisitRow& other) const {
    return visit_time < other.visit_time;
  }

  // Row ID of this visit in the table. Some nuances with this ID:
  //  - Do NOT assume that a higher `visit_id` implies a more recent visit.
  //    For example: A Mobile phone that recently got back online can sync a
  //    bunch of older visits onto a Desktop machine all at once.
  //  - Do NOT assume that `visit_id` for the same synced visit matches across
  //    devices. This is just a local AUTOINCREMENTed SQL row ID that has no
  //    special meaning or uniqueness guarantee outside of this local machine.
  //  - See `originator_cache_guid` and `originator_visit_id` for more details.
  VisitID visit_id = kInvalidVisitID;

  // Row ID into the URL table of the URL that this page is.
  URLID url_id = 0;

  base::Time visit_time;

  // Indicates another visit that was the redirecting or referring page for this
  // one. 0 (kInvalidVisitId) indicates no referrer/redirect.
  // Note that this corresponds to the "from_visit" column in the visit DB.
  VisitID referring_visit = kInvalidVisitID;

  // In some cases, a visit can have a referrer that is *not* an actual visit in
  // the history DB. In those cases (and only those), this field contains the
  // referrer URL.
  // This can happen e.g. if a URL is opened from the side panel into the main
  // frame, or for visits coming from outside of Chrome, e.g. from the Android
  // Google app.
  GURL external_referrer_url;

  // A combination of bits from PageTransition.
  ui::PageTransition transition = ui::PAGE_TRANSITION_LINK;

  // The segment id (see visitsegment_database.*).
  // If 0, the segment id is null in the table.
  SegmentID segment_id = 0;

  // Record how much time a user has this visit starting from the user
  // opened this visit to the user closed or ended this visit.
  // This includes both active and inactive time as long as
  // the visit was present.
  base::TimeDelta visit_duration;

  // Records whether the visit incremented the omnibox typed score.
  bool incremented_omnibox_typed_score = false;

  // Indicates the visit that opened this one.
  //
  // 0 (kInvalidVisitId) indicates no opener visit. Only non-zero if this visit
  // was directly initiated by open in a new tab, window, or for same-document
  // navigations. It is possible for this to be non-zero and the visit to not
  // exist (i.e., if the visit expired).
  //
  // This differs from `referring_visit` since this links visits across tabs
  // whereas `referring_visit` is only populated if the Referrer is from the
  // same tab.
  VisitID opener_visit = kInvalidVisitID;

  // Specifies whether a navigation should contribute to the Most Visited tiles
  // in the New Tab Page. Note that setting this to true (most common case)
  // doesn't guarantee it's relevant for Most Visited, since other requirements
  // exist (e.g. certain page transition types).
  bool consider_for_ntp_most_visited = true;

  // These are set only for synced visits originating from a different machine.
  // `originator_cache_guid` is the originator machine's unique client ID. It's
  // called a "cache" just to match Chrome Sync's terminology.
  std::string originator_cache_guid;
  // The visit ID of this visit on the originating device, which is *not*
  // comparable to local visit IDs (as in `visit_id` / `referring_visit` /
  // `opener_visit`).
  // Note that even for synced visits, this may be 0, if the visit came from a
  // "legacy" client (which was using Sessions sync rather than History sync).
  VisitID originator_visit_id = kInvalidVisitID;
  // `originator_referring_visit` and `originator_opener_visit` are similar to
  // the non-"originator" versions, but their contents refer to originator visit
  // IDs rather than to local ones.
  // Note that `originator_referring_visit` corresponds to the
  // "originator_from_visit" column in the visit DB.
  VisitID originator_referring_visit = kInvalidVisitID;
  VisitID originator_opener_visit = kInvalidVisitID;
  // Set to true for visits known to Chrome Sync, which can be:
  //  1. Remote visits that have been synced to the local machine.
  //  2. Local visits that have been sent to Sync.
  bool is_known_to_sync = false;
  // If this visit has a transition type of `LINK` or `MANUAL_SUBFRAME`, it will
  // have a corresponding entry in the VisitedLinkDatabase. That unique row ID
  // is stored here. If there is no corresponding entry, the
  // `kInvalidVisitedLinkID` is stored by default. The VisitDatabase has a
  // many-to-one relationship with the VisitedLinkDatabase. As such, more than
  // one visit may correspond to the same VisitedLinkID.
  VisitedLinkID visited_link_id = kInvalidVisitedLinkID;
  // The package name of the app if this visit takes place in Custom Tab opened
  // by an app. This is set only on Android if the Custom Tab knows which app
  // launched it; otherwise remains null.
  std::optional<std::string> app_id;
  // The source of the visit. While all visits have a source, this can be null
  // for visit rows that do not join with the visit_source table.
  std::optional<history::VisitSource> source;
  // We allow the implicit copy constructor and operator=.
};

// We pass around vectors of visits a lot
using VisitVector = std::vector<VisitRow>;

// VisitedLinkRow --------------------------------------------------------------
// Holds all information globally associated with one visited link (one row in
// the VisitedLinkDatabase).
//
// The VisitedLinkDatabase contains the following fields:
struct VisitedLinkRow {
  // `id` - the unique int64 ID assigned to this row.
  // This is immutable except when retrieving the row from the database or when
  // determining if the visited link referenced by the VisitedLinkRow already
  // exists in the database.
  VisitedLinkID id = 0;

  // `link_url_id` - the unique URLID assigned to the row where this link url is
  // stored in the URLDatabase. ID is stored to avoid storing the URL twice.
  // Immutable except when retrieving the row from the database. If clients want
  // to change it, they must use the constructor to make a new one.
  URLID link_url_id = 0;

  // `top_level_url` - the GURL of the top-level frame where the link url was
  // visited from.
  // Immutable except when retrieving the row from the database. If clients want
  // to change it, they must use the constructor to make a new one.
  GURL top_level_url;

  // `frame_url` - the GURL of the frame where the link was visited from.
  // Immutable except when retrieving the row from the database. If clients want
  // to change it, they must use the constructor to make a new one.
  GURL frame_url;

  // `visit_count` - the number of entries in the VisitDatabase corresponding to
  // this row (must exactly match the <link_url, top_level_url, frame_url>
  // partition key).
  int visit_count = 0;

  friend bool operator==(const VisitedLinkRow&,
                         const VisitedLinkRow&) = default;
  friend auto operator<=>(const VisitedLinkRow&,
                          const VisitedLinkRow&) = default;
};

// Used to specify how to handle visits that had an HTTP response code of 404,
// when making History queries that involve visits.
enum class VisitQuery404sPolicy {
  kInclude404s = 0,
  kExclude404s,
};

// VisibleVisitCountToHostResult ----------------------------------------------

// VisibleVisitCountToHostResult encapsulates the result of a call to
// HistoryBackend::GetVisibleVisitCountToHost.
struct VisibleVisitCountToHostResult {
  // Indicates whether the call to HistoryBackend::GetVisibleVisitCountToHost
  // was successful or not. If false, then both `count` and `first_visit` are
  // undefined.
  bool success = false;
  int count = 0;
  base::Time first_visit;
};

// Opener ---------------------------------------------------------------------

// Contains the information required to determine the VisitID of an opening
// visit.
struct Opener {
  // The default constructor is equivalent to:
  //
  // Opener(nullptr, 0, GURL())
  Opener();
  Opener(ContextID context_id, int nav_entry_id, const GURL& url);
  Opener(const Opener& other);
  ~Opener();

  ContextID context_id;
  int nav_entry_id;
  GURL url;
};

// TopSites -------------------------------------------------------------------

// Map from origins to a count of matching URLs and the last visited time to any
// URL under that origin.
using OriginCountAndLastVisitMap = std::map<GURL, std::pair<int, base::Time>>;

// HistoryLastVisitResult encapsulates the result HistoryBackend calls to find
// the last visit to a host or URL.
struct HistoryLastVisitResult {
  // Indicates whether the call was successful or not. This can happen if there
  // are internal database errors or the query was called with invalid
  // arguments. `success` will be true and both `last_visit` and
  // `last_visited_url` will be null if the host was never visited before.
  // `last_visit` and `last_visited_url` will always be null if `success` is
  // false.
  bool success = false;
  base::Time last_visit;
  GURL last_visited_url;
};

// Represents the time range of a history deletion. If `IsValid()` is false,
// the time range doesn't apply to this deletion e.g. because only a list of
// urls was deleted.
class DeletionTimeRange {
 public:
  static DeletionTimeRange Invalid();

  static DeletionTimeRange AllTime();

  DeletionTimeRange(base::Time begin, base::Time end)
      : begin_(begin), end_(end) {
    DCHECK(IsValid());
  }

  base::Time begin() const {
    DCHECK(IsValid());
    return begin_;
  }

  base::Time end() const {
    DCHECK(IsValid());
    return end_;
  }

  bool IsValid() const;

  // Returns true if this time range covers history from the beginning of time.
  bool IsAllTime() const;

 private:
  // Creates an invalid time range by assigning impossible start and end times.
  DeletionTimeRange() : begin_(base::Time::Max()), end_(base::Time::Min()) {}

  // Begin of a history deletion.
  base::Time begin_;
  // End of a history deletion.
  base::Time end_;
};

// Describes the urls that have been removed due to a history deletion.
// If `IsAllHistory()` returns true, all urls haven been deleted.
// In this case, `deleted_rows()` and `favicon_urls()` are undefined.
// Otherwise `deleted_rows()` contains the urls where all visits have been
// removed from history.
// If `expired()` returns true, this deletion is due to a regularly performed
// history expiration. Otherwise it is an explicit deletion due to a user
// action.
class DeletionInfo {
 public:
  // Captures the reason for the history deletion.
  enum class Reason {
    // All foreign visits are being deleted (i.e. visits that occurred on
    // another device but were synced to this device).
    kDeleteAllForeignVisits,
    kOther,
  };

  // Returns a DeletionInfo that covers all history.
  static DeletionInfo ForAllHistory();

  DeletionInfo(const DeletionTimeRange& time_range,
               bool is_from_expiration,
               URLRows deleted_rows,
               std::set<GURL> favicon_urls,
               std::optional<std::set<GURL>> restrict_urls);
  DeletionInfo(const DeletionTimeRange& time_range,
               bool is_from_expiration,
               Reason deletion_reason,
               URLRows deleted_rows,
               std::set<VisitID> deleted_visit_ids,
               std::set<GURL> favicon_urls,
               std::optional<std::set<GURL>> restrict_urls);

  DeletionInfo(const DeletionInfo&) = delete;
  DeletionInfo& operator=(const DeletionInfo&) = delete;

  ~DeletionInfo();
  // Move-only because of potentially large containers.
  DeletionInfo(DeletionInfo&& other) noexcept;
  DeletionInfo& operator=(DeletionInfo&& rhs) noexcept;

  // If IsAllHistory() returns true, all URLs are deleted and `deleted_rows()`
  //  and `favicon_urls()` are undefined.
  bool IsAllHistory() const { return time_range_.IsAllTime(); }

  // If time_range.IsValid() is true, `restrict_urls` (or all URLs if empty)
  // between time_range.begin() and time_range.end() have been removed.
  const DeletionTimeRange& time_range() const { return time_range_; }

  // Restricts deletions within `time_range()`.
  const std::optional<std::set<GURL>>& restrict_urls() const {
    return restrict_urls_;
  }

  // Returns true, if the URL deletion is due to expiration.
  bool is_from_expiration() const { return is_from_expiration_; }

  // The reason for the history deletion.
  Reason deletion_reason() const { return deletion_reason_; }

  // Returns the list of the deleted URLs.
  // Undefined if `IsAllHistory()` returns true.
  const URLRows& deleted_rows() const { return deleted_rows_; }

  // Returns the list of deleted VisitIDs.
  // Undefined if `IsAllHistory()` returns true.
  const std::set<VisitID>& deleted_visit_ids() const {
    return deleted_visit_ids_;
  }

  // Returns the list of favicon URLs that correspond to the deleted URLs.
  // Undefined if `IsAllHistory()` returns true.
  const std::set<GURL>& favicon_urls() const { return favicon_urls_; }

  // Returns a map from origins with deleted urls to a count of remaining URLs
  // and the last visited time.
  const OriginCountAndLastVisitMap& deleted_urls_origin_map() const {
    // The map should only be accessed after it has been populated.
    DCHECK(deleted_rows_.empty() || !deleted_urls_origin_map_.empty());
    return deleted_urls_origin_map_;
  }

  // Populates deleted_urls_origin_map.
  void set_deleted_urls_origin_map(OriginCountAndLastVisitMap origin_map) {
    DCHECK(deleted_urls_origin_map_.empty());
    deleted_urls_origin_map_ = std::move(origin_map);
  }

 private:
  DeletionTimeRange time_range_;
  bool is_from_expiration_;
  Reason deletion_reason_;
  URLRows deleted_rows_;
  std::set<VisitID> deleted_visit_ids_;
  std::set<GURL> favicon_urls_;
  std::optional<std::set<GURL>> restrict_urls_;
  OriginCountAndLastVisitMap deleted_urls_origin_map_;
};

// When a VisitedLink is deleted from the VisitedLinkDatabase, we notify the
// HistoryService with the following information. In `visited_link_row`, we are
// given a URLID. Callers should obtain the GURL associated with that URLID from
// the URLDatabase and pass it along with this payload.
struct DeletedVisitedLink {
  GURL link_url;
  VisitedLinkRow visited_link_row;
};

// When a Visit is deleted from the the VisitDatabase, we notify the
// HistoryService with the following information. `deleted_visited_link` is
// optional, as not all VisitRow deletions result in a deletion from the
// VisitedLinkDatabase.
struct DeletedVisit {
  explicit DeletedVisit(VisitRow visit);
  DeletedVisit(VisitRow visit, DeletedVisitedLink deleted_visited_link);
  DeletedVisit(const DeletedVisit& other);
  DeletedVisit& operator=(const DeletedVisit& other);
  ~DeletedVisit();

  VisitRow visit_row;
  std::optional<DeletedVisitedLink> deleted_visited_link;
};

// Clusters --------------------------------------------------------------------

// Context annotations about a page visit collected during the page lifetime.
// This struct encapsulates data that's shared between UKM and the on-device
// storage for `HistoryCluster` metadata, recorded to both when the page
// lifetime ends. This is to ensure that History actually has the visit row
// already written.
struct VisitContextAnnotations {
  VisitContextAnnotations();
  VisitContextAnnotations(const VisitContextAnnotations& other);
  ~VisitContextAnnotations();

  friend bool operator==(const VisitContextAnnotations&,
                         const VisitContextAnnotations&) = default;

  // Values are persisted; do not reorder or reuse, and only add new values at
  // the end.
  enum class BrowserType {
    kUnknown = 0,
    kTabbed = 1,
    kPopup = 2,
    kCustomTab = 3,
    kAuthTab = 4,
  };

  // Fields known immediately on page load, when the visit is created:
  struct OnVisitFields {
    // The type of browser (tabbed, CCT etc) that produced this visit.
    BrowserType browser_type = BrowserType::kUnknown;

    // The IDs of the window and tab in which the visit happened.
    SessionID window_id = SessionID::InvalidValue();
    SessionID tab_id = SessionID::InvalidValue();

    // Task IDs which can be used to group related visits together. See
    // chrome/browser/complex_tasks.
    int64_t task_id = -1;
    int64_t root_task_id = -1;
    int64_t parent_task_id = -1;

    // The HTTP response code of the navigation.
    int response_code = 0;

    friend bool operator==(const OnVisitFields&,
                           const OnVisitFields&) = default;
  };

  OnVisitFields on_visit;

  // The remaining fields are "on-close": They are computed and written to the
  // DB later, when the visit is "closed" (i.e. the user navigated away or
  // closed the tab).

  // True if the user has cut or copied the omnibox URL to the clipboard for
  // this page load.
  bool omnibox_url_copied = false;

  // True if the page was in a tab group when the navigation was committed.
  bool is_existing_part_of_tab_group = false;

  // True if the page was NOT part of a tab group when the navigation
  // committed, and IS part of a tab group at the end of the page lifetime.
  bool is_placed_in_tab_group = false;

  // True if this page was a bookmark when the navigation was committed.
  bool is_existing_bookmark = false;

  // True if the page was NOT a bookmark when the navigation was committed and
  // was MADE a bookmark during the page's lifetime. In other words:
  // If `is_existing_bookmark` is true, that implies `is_new_bookmark` is false.
  bool is_new_bookmark = false;

  // True if the page has been explicitly added (by the user) to the list of
  // custom links displayed in the NTP. Links added to the NTP by History
  // TopSites don't count for this.  Always false on Android, because Android
  // does not have NTP custom links.
  bool is_ntp_custom_link = false;

  // The duration since the last visit to this URL in seconds, if the user has
  // visited the URL before. Recorded as -1 (second) if the user has not
  // visited the URL before, or if the History service is unavailable or slow to
  // respond. Any duration that exceeds 30 days will be recorded as 30 days, so
  // in practice, if this duration indicates 30 days, it can be anything from 30
  // to the maximum duration that local history is stored.
  base::TimeDelta duration_since_last_visit = base::Seconds(-1);

  // ---------------------------------------------------------------------------
  // The below metrics are all already recorded by UKM for non-memories reasons.
  // We are duplicating them below to persist on-device and send to an offline
  // model.

  // An opaque integer representing page_load_metrics::PageEndReason.
  // Do not use this directly, as it's a raw integer for serialization, and not
  // a typesafe page_load_metrics::PageEndReason.
  int page_end_reason = 0;

  // The total duration that this visit was in the foreground. Recorded as -1 if
  // not recorded.
  base::TimeDelta total_foreground_duration = base::Seconds(-1);
};

// Navigation -----------------------------------------------------------------

// The category of HTTP response code for a page visit.
enum class VisitResponseCodeCategory {
  // The HTTP response code for the page visit was something other than 404, or
  // the visit had no response code (such as for synthetic visits).
  kNot404 = 0,
  // The HTTP response code for the page visit was 404.
  k404,
};

enum class VisitContextEphemerality {
  // The page visit is not ephemeral.
  kNotEphemeral = 0,
  // The page visit occurred in an ephemeral context (i.e., a credentialless
  // iframe).
  kEphemeral,
};

// Information associated with a new visit that is added to History.
// VisitedURLInfo
// ----------------------------------------------------------------
struct VisitedURLInfo {
  VisitedURLInfo();
  VisitedURLInfo(URLRow url_row,
                 VisitRow visit_row,
                 VisitResponseCodeCategory response_code_category =
                     VisitResponseCodeCategory::kNot404,
                 std::optional<int64_t> local_navigation_id = std::nullopt);
  VisitedURLInfo(const VisitedURLInfo& other);
  ~VisitedURLInfo();

  // The URLRow for which there was a new visit.
  URLRow url_row;
  // The VisitRow of the new visit.
  VisitRow visit_row;
  // Indicates whether or not this new visit had a 404 response.
  VisitResponseCodeCategory response_code_category;
  // Contains the unique navigation id from `content::NavigationHandle` and is
  // populated only during local visits.
  std::optional<int64_t> local_navigation_id;
};

// Marshalling structure for AddPage.
struct HistoryAddPageArgs {
  // The default constructor is equivalent to:
  //
  //   HistoryAddPageArgs(
  //       GURL(), base::Time(), nullptr, 0, std::nullopt, GURL(),
  //       RedirectList(), ui::PAGE_TRANSITION_LINK,
  //       false, SOURCE_BROWSED, VisitResponseCodeCategory::kNot404, false,
  //       true, VisitContextEphemerality::kNotEphemeral, std::nullopt,
  //       std::nullopt, std::nullopt, std::nullopt, std::nullopt, std::nullopt,
  //       std::nullopt)
  HistoryAddPageArgs();
  HistoryAddPageArgs(const GURL& url,
                     base::Time time,
                     ContextID context_id,
                     int nav_entry_id,
                     std::optional<int64_t> local_navigation_id,
                     const GURL& referrer,
                     const RedirectList& redirects,
                     ui::PageTransition transition,
                     bool hidden,
                     VisitSource source,
                     VisitResponseCodeCategory response_code_category,
                     bool did_replace_entry,
                     bool consider_for_ntp_most_visited,
                     VisitContextEphemerality visit_context_ephemerality =
                         VisitContextEphemerality::kNotEphemeral,
                     std::optional<std::u16string> title = std::nullopt,
                     std::optional<GURL> top_level_url = std::nullopt,
                     std::optional<GURL> frame_url = std::nullopt,
                     std::optional<Opener> opener = std::nullopt,
                     std::optional<int64_t> bookmark_id = std::nullopt,
                     std::optional<std::string> app_id = std::nullopt,
                     std::optional<VisitContextAnnotations::OnVisitFields>
                         context_annotations = std::nullopt,
                     std::optional<int32_t> actor_task_id = std::nullopt);
  HistoryAddPageArgs(const HistoryAddPageArgs& other);
  ~HistoryAddPageArgs();

  GURL url;
  base::Time time;
  ContextID context_id;
  int nav_entry_id;
  std::optional<int64_t> local_navigation_id;
  GURL referrer;
  RedirectList redirects;
  ui::PageTransition transition;
  // Whether the visit should be hidden from UI features. Should generally be
  // `true` for visits in subframes and ad frames, and for visits that resulted
  // in an error response (HTTP 4XX/5XX).
  bool hidden;
  VisitSource visit_source;
  VisitResponseCodeCategory response_code_category;
  bool did_replace_entry;
  // Specifies whether a page visit should contribute to the Most Visited tiles
  // in the New Tab Page. Note that setting this to true (most common case)
  // doesn't guarantee it's relevant for Most Visited, since other requirements
  // exist (e.g. certain page transition types).
  bool consider_for_ntp_most_visited;
  VisitContextEphemerality visit_context_ephemerality;
  std::optional<std::u16string> title;
  // `top_level_url` is a GURL representing the top-level frame that this
  // navigation originated from.
  std::optional<GURL> top_level_url;
  // `frame_url` is a GURL representing the frame that this navigation
  // originated from. This is distinct from referrer because it persists
  // regardless of referrer policy.
  std::optional<GURL> frame_url;
  std::optional<Opener> opener;
  std::optional<int64_t> bookmark_id;
  std::optional<std::string> app_id;
  std::optional<VisitContextAnnotations::OnVisitFields> context_annotations;
  // `actor_task_id` represents the id of the acting actor task, if it exists.
  // Id value generated at time of actor task creation.
  std::optional<int32_t> actor_task_id;
};

}  // namespace history

#endif  // COMPONENTS_HISTORY_CORE_BROWSER_HISTORY_TYPES_H_
