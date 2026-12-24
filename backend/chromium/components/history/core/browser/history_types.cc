// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/history/core/browser/history_types.h"

#include <algorithm>
#include <limits>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"

namespace history {

// VisitRow --------------------------------------------------------------------

VisitRow::VisitRow() = default;

VisitRow::VisitRow(URLID arg_url_id,
                   base::Time arg_visit_time,
                   VisitID arg_referring_visit,
                   ui::PageTransition arg_transition,
                   SegmentID arg_segment_id,
                   bool arg_incremented_omnibox_typed_score,
                   VisitID arg_opener_visit)
    : url_id(arg_url_id),
      visit_time(arg_visit_time),
      referring_visit(arg_referring_visit),
      transition(arg_transition),
      segment_id(arg_segment_id),
      incremented_omnibox_typed_score(arg_incremented_omnibox_typed_score),
      opener_visit(arg_opener_visit) {}

VisitRow::~VisitRow() = default;

VisitRow::VisitRow(const VisitRow&) = default;

// VisitedURLInfo
// --------------------------------------------------------------------

VisitedURLInfo::VisitedURLInfo() = default;

VisitedURLInfo::VisitedURLInfo(URLRow url_row,
                               VisitRow visit_row,
                               VisitResponseCodeCategory response_code_category,
                               std::optional<int64_t> local_navigation_id)
    : url_row(std::move(url_row)),
      visit_row(std::move(visit_row)),
      response_code_category(response_code_category),
      local_navigation_id(local_navigation_id) {}

VisitedURLInfo::~VisitedURLInfo() = default;

VisitedURLInfo::VisitedURLInfo(const VisitedURLInfo& other) = default;

// Opener
// -----------------------------------------------------------------------

Opener::Opener() : Opener(0, 0, GURL()) {}

Opener::Opener(ContextID context_id, int nav_entry_id, const GURL& url)
    : context_id(context_id), nav_entry_id(nav_entry_id), url(url) {}

Opener::Opener(const Opener& other) = default;

Opener::~Opener() = default;

// HistoryAddPageArgs ---------------------------------------------------------

HistoryAddPageArgs::HistoryAddPageArgs()
    : HistoryAddPageArgs(GURL(),
                         base::Time(),
                         0,
                         0,
                         std::nullopt,
                         GURL(),
                         RedirectList(),
                         ui::PAGE_TRANSITION_LINK,
                         false,
                         SOURCE_BROWSED,
                         VisitResponseCodeCategory::kNot404,
                         false,
                         true,
                         VisitContextEphemerality::kNotEphemeral,
                         std::nullopt,
                         std::nullopt,
                         std::nullopt,
                         std::nullopt,
                         std::nullopt,
                         std::nullopt,
                         std::nullopt) {}

HistoryAddPageArgs::HistoryAddPageArgs(
    const GURL& url,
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
    VisitContextEphemerality visit_context_ephemerality,
    std::optional<std::u16string> title,
    std::optional<GURL> top_level_url,
    std::optional<GURL> frame_url,
    std::optional<Opener> opener,
    std::optional<int64_t> bookmark_id,
    std::optional<std::string> app_id,
    std::optional<VisitContextAnnotations::OnVisitFields> context_annotations,
    std::optional<int32_t> actor_task_id)
    : url(url),
      time(time),
      context_id(context_id),
      nav_entry_id(nav_entry_id),
      local_navigation_id(local_navigation_id),
      referrer(referrer),
      redirects(redirects),
      transition(transition),
      hidden(hidden),
      visit_source(source),
      response_code_category(response_code_category),
      did_replace_entry(did_replace_entry),
      consider_for_ntp_most_visited(consider_for_ntp_most_visited),
      visit_context_ephemerality(visit_context_ephemerality),
      title(title),
      top_level_url(top_level_url),
      frame_url(frame_url),
      opener(opener),
      bookmark_id(bookmark_id),
      app_id(app_id),
      context_annotations(std::move(context_annotations)),
      actor_task_id(actor_task_id) {}

HistoryAddPageArgs::HistoryAddPageArgs(const HistoryAddPageArgs& other) =
    default;

HistoryAddPageArgs::~HistoryAddPageArgs() = default;

// DeletionTimeRange ----------------------------------------------------------

DeletionTimeRange DeletionTimeRange::Invalid() {
  return DeletionTimeRange();
}

DeletionTimeRange DeletionTimeRange::AllTime() {
  return DeletionTimeRange(base::Time(), base::Time::Max());
}

bool DeletionTimeRange::IsValid() const {
  return end_.is_null() || begin_ <= end_;
}

bool DeletionTimeRange::IsAllTime() const {
  return begin_.is_null() && (end_.is_null() || end_.is_max());
}

// DeletionInfo
// ----------------------------------------------------------

// static
DeletionInfo DeletionInfo::ForAllHistory() {
  return DeletionInfo(DeletionTimeRange::AllTime(), false, {}, {},
                      std::nullopt);
}

DeletionInfo::DeletionInfo(const DeletionTimeRange& time_range,
                           bool is_from_expiration,
                           URLRows deleted_rows,
                           std::set<GURL> favicon_urls,
                           std::optional<std::set<GURL>> restrict_urls)
    : DeletionInfo(time_range,
                   is_from_expiration,
                   Reason::kOther,
                   std::move(deleted_rows),
                   /*deleted_visit_ids=*/{},
                   std::move(favicon_urls),
                   std::move(restrict_urls)) {}

DeletionInfo::DeletionInfo(const DeletionTimeRange& time_range,
                           bool is_from_expiration,
                           Reason deletion_reason,
                           URLRows deleted_rows,
                           std::set<VisitID> deleted_visit_ids,
                           std::set<GURL> favicon_urls,
                           std::optional<std::set<GURL>> restrict_urls)
    : time_range_(time_range),
      is_from_expiration_(is_from_expiration),
      deletion_reason_(deletion_reason),
      deleted_rows_(std::move(deleted_rows)),
      deleted_visit_ids_(std::move(deleted_visit_ids)),
      favicon_urls_(std::move(favicon_urls)),
      restrict_urls_(std::move(restrict_urls)) {
  // If time_range is all time or invalid, restrict_urls should be empty.
  DCHECK(!time_range_.IsAllTime() || !restrict_urls_.has_value());
  DCHECK(time_range_.IsValid() || !restrict_urls_.has_value());
  // If restrict_urls_ is defined, it should be non-empty.
  DCHECK(!restrict_urls_.has_value() || !restrict_urls_->empty());
}

DeletionInfo::~DeletionInfo() = default;

DeletionInfo::DeletionInfo(DeletionInfo&& other) noexcept = default;

DeletionInfo& DeletionInfo::operator=(DeletionInfo&& rhs) noexcept = default;

// DeletedVisit ----------------------------------------------------------------

DeletedVisit::DeletedVisit(VisitRow visit)
    : visit_row(visit), deleted_visited_link(std::nullopt) {}

DeletedVisit::DeletedVisit(VisitRow visit,
                           DeletedVisitedLink deleted_visited_link)
    : visit_row(visit), deleted_visited_link(deleted_visited_link) {}

DeletedVisit::DeletedVisit(const DeletedVisit& other) = default;
DeletedVisit& DeletedVisit::operator=(const DeletedVisit& other) = default;

DeletedVisit::~DeletedVisit() = default;

// Clusters --------------------------------------------------------------------

VisitContextAnnotations::VisitContextAnnotations() = default;

VisitContextAnnotations::VisitContextAnnotations(
    const VisitContextAnnotations& other) = default;

VisitContextAnnotations::~VisitContextAnnotations() = default;

}  // namespace history
