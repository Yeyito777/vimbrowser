// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/browsing_data/navigation_entry_remover.h"

#include <functional>

#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"  // nogncheck crbug.com/40147906
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/sessions/core/session_constants.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"

namespace {

bool ShouldDeleteUrl(base::Time begin,
                     base::Time end,
                     const std::optional<std::set<GURL>>& restrict_urls,
                     const GURL& url,
                     base::Time time_stamp) {
  return begin <= time_stamp && (time_stamp < end || end.is_null()) &&
         (!restrict_urls.has_value() ||
          restrict_urls->find(url) != restrict_urls->end());
}

bool ShouldDeleteNavigationEntry(
    base::Time begin,
    base::Time end,
    const std::optional<std::set<GURL>>& restrict_urls,
    content::NavigationEntry* entry) {
  return ShouldDeleteUrl(begin, end, restrict_urls, entry->GetURL(),
                         entry->GetTimestamp());
}

bool UrlMatcherForNavigationEntry(const base::flat_set<GURL>& urls,
                                  content::NavigationEntry* entry) {
  return urls.find(entry->GetURL()) != urls.end();
}

base::flat_set<GURL> CreateUrlSet(const history::URLRows& deleted_rows) {
  return base::MakeFlatSet<GURL>(deleted_rows, {}, &history::URLRow::url);
}

void DeleteNavigationEntries(
    content::WebContents* web_contents,
    const content::NavigationController::DeletionPredicate& predicate) {
  content::NavigationController* controller = &web_contents->GetController();
  controller->DiscardNonCommittedEntries();
  // We discarded pending and transient entries but there could still be
  // no last_committed_entry, which would prevent deletion.
  if (controller->CanPruneAllButLastCommitted())
    controller->DeleteNavigationEntries(predicate);
}

void DeleteTabNavigationEntries(
    Profile* profile,
    const history::DeletionTimeRange& time_range,
    const std::optional<std::set<GURL>>& restrict_urls,
    const base::flat_set<GURL>& url_set) {
  auto predicate = time_range.IsValid()
                       ? base::BindRepeating(
                             &ShouldDeleteNavigationEntry, time_range.begin(),
                             time_range.end(), std::cref(restrict_urls))
                       : base::BindRepeating(&UrlMatcherForNavigationEntry,
                                             std::cref(url_set));

  GlobalBrowserCollection::GetInstance()->ForEach(
      [profile, &predicate](BrowserWindowInterface* browser) {
        if (browser->GetProfile() == profile) {
          TabStripModel* const tab_strip = browser->GetTabStripModel();
          for (int i = 0; i < tab_strip->count(); i++) {
            DeleteNavigationEntries(tab_strip->GetWebContentsAt(i), predicate);
          }
        }
        return true;
      });
}

// Chrome session snapshots from earlier releases may contain deleted URLs.
// They are never used to restore Vimbrowser tabs. Retire only those legacy
// files, preserving shell sessions and the profile's other storage.
void DeleteLegacySnapshots(const base::FilePath& path) {
  const auto dir = path.Append(sessions::kSessionsDirectory);
  if (base::IsLink(dir)) {
    return;
  }
  base::FileEnumerator files(dir, false, base::FileEnumerator::FILES);
  for (auto file = files.Next(); !file.empty(); file = files.Next()) {
    auto parts = base::SplitString(file.BaseName().value(),
                                   sessions::kTimestampSeparator,
                                   base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
    int64_t timestamp;
    if (parts.size() == 2u &&
        (parts[0] == sessions::kSessionFileNamePrefix ||
         parts[0] == sessions::kAppSessionFileNamePrefix ||
         parts[0] == sessions::kTabSessionFileNamePrefix) &&
        base::StringToInt64(parts[1], &timestamp)) {
      base::DeleteFile(file);
    }
  }
}

}  // namespace

namespace browsing_data {

void RemoveNavigationEntries(Profile* profile,
                             const history::DeletionInfo& deletion_info) {
  DCHECK(!profile->IsOffTheRecord());
  DCHECK(!deletion_info.is_from_expiration());

  base::flat_set<GURL> url_set;
  if (!deletion_info.time_range().IsValid())
    url_set = CreateUrlSet(deletion_info.deleted_rows());

  DeleteTabNavigationEntries(profile, deletion_info.time_range(),
                             deletion_info.restrict_urls(), url_set);
  if (deletion_info.deletion_reason() !=
      history::DeletionInfo::Reason::kDeleteAllForeignVisits) {
    profile->GetIOTaskRunner()->PostTask(
        FROM_HERE, base::BindOnce(&DeleteLegacySnapshots, profile->GetPath()));
  }
}

}  // namespace browsing_data
