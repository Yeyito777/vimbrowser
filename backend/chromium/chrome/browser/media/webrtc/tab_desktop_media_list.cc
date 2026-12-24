// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/media/webrtc/tab_desktop_media_list.h"

namespace {

constexpr base::TimeDelta kDefaultTabDesktopMediaListUpdatePeriod =
    base::Seconds(1);

}  // namespace

TabDesktopMediaList::TabDesktopMediaList()
    : DesktopMediaListBase(kDefaultTabDesktopMediaListUpdatePeriod) {
  type_ = DesktopMediaList::Type::kWebContents;
}

TabDesktopMediaList::~TabDesktopMediaList() = default;

void TabDesktopMediaList::Refresh(bool update_thumbnails) {
  DCHECK(can_refresh());
  OnRefreshComplete();
}
