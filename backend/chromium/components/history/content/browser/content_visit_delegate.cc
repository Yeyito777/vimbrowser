// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/history/content/browser/content_visit_delegate.h"

#include <utility>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "components/history/core/browser/history_backend.h"
#include "components/history/core/browser/history_database.h"
#include "components/history/core/browser/history_db_task.h"
#include "components/history/core/browser/history_service.h"
#include "components/visitedlink/browser/partitioned_visitedlink_writer.h"
#include "components/visitedlink/core/visited_link.h"
#include "net/base/schemeful_site.h"
#include "url/gurl.h"

namespace history {
namespace {

// IterateVisitedLinkDBTask bridges HistoryBackend::VisitedLinkEnumerator to
// VisitedLinkDelegate::VisitedLinkEnumerator.
class IterateVisitedLinkDBTask : public HistoryDBTask {
 public:
  explicit IterateVisitedLinkDBTask(
      const scoped_refptr<
          visitedlink::VisitedLinkDelegate::VisitedLinkEnumerator>& enumerator);

  IterateVisitedLinkDBTask(const IterateVisitedLinkDBTask&) = delete;
  IterateVisitedLinkDBTask& operator=(const IterateVisitedLinkDBTask&) = delete;

  ~IterateVisitedLinkDBTask() override;

 private:
  // Implementation of HistoryDBTask.
  bool RunOnDBThread(HistoryBackend* backend, HistoryDatabase* db) override;
  void DoneRunOnMainThread() override;

  scoped_refptr<visitedlink::VisitedLinkDelegate::VisitedLinkEnumerator>
      enumerator_;
};

IterateVisitedLinkDBTask::IterateVisitedLinkDBTask(
    const scoped_refptr<
        visitedlink::VisitedLinkDelegate::VisitedLinkEnumerator>& enumerator)
    : enumerator_(enumerator) {}

IterateVisitedLinkDBTask::~IterateVisitedLinkDBTask() = default;

bool IterateVisitedLinkDBTask::RunOnDBThread(HistoryBackend* backend,
                                             HistoryDatabase* db) {
  // Begin iterating through the VisitedLinkDatabase.
  bool success = false;
  if (db) {
    HistoryDatabase::VisitedLinkEnumerator iter;
    if (db->InitVisitedLinkEnumeratorForEverything(iter)) {
      VisitedLinkRow row;
      while (iter.GetNextVisitedLink(row)) {
        URLRow url_info;
        // We must obtain the link url from the ID we're given.
        if (db->GetURLRow(row.link_url_id, &url_info)) {
          net::SchemefulSite top_level_site(row.top_level_url);
          url::Origin frame_origin = url::Origin::Create(row.frame_url);
          enumerator_->OnVisitedLink(url_info.url(), top_level_site,
                                     frame_origin);
        }
      }
      success = true;
    }
  }
  enumerator_->OnVisitedLinkComplete(success);
  return true;
}

void IterateVisitedLinkDBTask::DoneRunOnMainThread() {}

}  // namespace

ContentVisitDelegate::ContentVisitDelegate(
    content::BrowserContext* browser_context)
    : history_service_(nullptr),
      partitioned_writer_(
          std::make_unique<visitedlink::PartitionedVisitedLinkWriter>(
              browser_context,
              this)) {}

ContentVisitDelegate::~ContentVisitDelegate() {
}

bool ContentVisitDelegate::Init(HistoryService* history_service) {
  DCHECK(history_service);
  history_service_ = history_service;
  return partitioned_writer_->Init();
}

void ContentVisitDelegate::AddVisitedLink(const VisitedLink& link) {
  partitioned_writer_->AddVisitedLink(link);
}

void ContentVisitDelegate::DeleteVisitedLinks(
    const std::vector<VisitedLink>& links) {
  partitioned_writer_->DeleteVisitedLinks(links);
}

void ContentVisitDelegate::DeleteAllVisitedLinks() {
  partitioned_writer_->DeleteAllVisitedLinks();
}

std::optional<uint64_t> ContentVisitDelegate::GetOrAddOriginSalt(
    const url::Origin& origin) {
  return partitioned_writer_->GetOrAddOriginSalt(origin);
}

void ContentVisitDelegate::BuildVisitedLinkTable(
    const scoped_refptr<VisitedLinkEnumerator>& enumerator) {
  DCHECK(history_service_);
  std::unique_ptr<HistoryDBTask> task(new IterateVisitedLinkDBTask(enumerator));
  history_service_->ScheduleDBTask(FROM_HERE, std::move(task), &task_tracker_);
}

}  // namespace history
