// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_FAVICON_CORE_FAVICON_SERVICE_H_
#define COMPONENTS_FAVICON_CORE_FAVICON_SERVICE_H_

#include "base/functional/callback.h"
#include "base/task/cancelable_task_tracker.h"
#include "components/favicon/core/core_favicon_service.h"
#include "components/favicon_base/favicon_callback.h"
#include "components/favicon_base/favicon_types.h"
#include "components/favicon_base/favicon_usage_data.h"

class GURL;

namespace favicon {

class FaviconService : public CoreFaviconService {
 public:
  //////////////////////////////////////////////////////////////////////////////
  // Methods to request favicon bitmaps from the history backend for `icon_url`.
  // `icon_url` is the URL of the icon itself.
  // (e.g. <http://www.google.com/favicon.ico>)

  //////////////////////////////////////////////////////////////////////////////
  // Methods to request favicon bitmaps from the history backend for `page_url`.
  // `page_url` is the web page the favicon is associated with.
  // (e.g. <http://www.google.com>)

  // Requests the favicon for the page at `page_url` of type
  // favicon_base::IconType::kFavicon and of size gfx::kFaviconSize. The
  // returned gfx::Image is populated with representations for all of the scale
  // factors supported by the platform (e.g. MacOS). If data is unavailable for
  // some or all of the scale factors, the bitmaps with the best matching sizes
  // are resized.
  virtual base::CancelableTaskTracker::TaskId GetFaviconImageForPageURL(
      const GURL& page_url,
      favicon_base::FaviconImageCallback callback,
      base::CancelableTaskTracker* tracker) = 0;

  // Requests the favicon for the page at `page_url` with one of `icon_types`
  // and with `desired_size_in_pixel`. `icon_types` can be any combination of
  // IconTypes. If there is no favicon bitmap of size `desired_size_in_pixel`,
  // the favicon bitmap which best matches `desired_size_in_pixel` is resized.
  // If `desired_size_in_pixel` is 0, the largest favicon bitmap is returned.
  // If `fallback_to_host` is true, the host of `page_url` will be used to
  // search the favicon database if an exact match cannot be found. Generally
  // code showing an icon for a full/previously visited URL should set
  // `fallback_to_host`=false. Otherwise, if only a host is available, and any
  // icon matching the host is permissible, use `fallback_to_host`=true.
  virtual base::CancelableTaskTracker::TaskId GetRawFaviconForPageURL(
      const GURL& page_url,
      const favicon_base::IconTypeSet& icon_types,
      int desired_size_in_pixel,
      bool fallback_to_host,
      favicon_base::FaviconRawBitmapCallback callback,
      base::CancelableTaskTracker* tracker) = 0;

  // See HistoryService::AddPageNoVisitForBookmark(). Adds an entry for the
  // specified url in the history service without creating a visit.
  virtual void AddPageNoVisitForBookmark(const GURL& url,
                                         const std::u16string& title) = 0;

};

}  // namespace favicon

#endif  // COMPONENTS_FAVICON_CORE_FAVICON_SERVICE_H_
