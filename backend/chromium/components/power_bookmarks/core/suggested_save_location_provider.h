// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_POWER_BOOKMARKS_CORE_SUGGESTED_SAVE_LOCATION_PROVIDER_H_
#define COMPONENTS_POWER_BOOKMARKS_CORE_SUGGESTED_SAVE_LOCATION_PROVIDER_H_

#include <string>

#include "base/time/time.h"
#include "url/gurl.h"

namespace power_bookmarks {

class SuggestedSaveLocationProvider {
 public:
  virtual ~SuggestedSaveLocationProvider() = default;

  // Gets the amount of time that a suggestion should back off for if it was
  // rejected by the user (usually this means observing a move event for the
  // saved node immediately following creation).
  virtual base::TimeDelta GetBackoffTime() = 0;

  // A notification that the suggested folder was rejected by the user. This
  // means a user moved the bookmark out of the folder it was created in if
  // it was the last bookmark to be created.
  virtual void OnSuggestionRejected() = 0;
};

}  // namespace power_bookmarks

#endif  // COMPONENTS_POWER_BOOKMARKS_CORE_SUGGESTED_SAVE_LOCATION_PROVIDER_H_
