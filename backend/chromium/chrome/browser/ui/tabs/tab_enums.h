// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_TAB_ENUMS_H_
#define CHROME_BROWSER_UI_TABS_TAB_ENUMS_H_

// The Service, UI, or Setting which muted the tab.
enum class TabMutedReason {
  kNone,                  // The tab has never been muted or unmuted.
  kExtension,             // Mute state changed via extension API.
  kAudioIndicator,        // Mute toggled via tab-strip audio icon.
  kContentSetting,        // The sound content setting was set to BLOCK.
  kContentSettingChrome,  // Mute toggled on chrome:// URL.
};

// A BitField used to specify what should happen when the tab is closed.
enum TabCloseTypes {
  CLOSE_NONE = 0,

  // Indicates the tab was closed by the user. If true,
  // WebContents::SetClosedByUserGesture(true) is invoked.
  CLOSE_USER_GESTURE = 1 << 0,

  // If true the history is recorded so that the tab can be reopened later. You
  // almost always want to set this.
  CLOSE_CREATE_HISTORICAL_TAB = 1 << 1,

};

// Constants used when adding tabs.
enum AddTabTypes {
  // Used to indicate nothing special should happen to the newly inserted tab.
  ADD_NONE = 0,

  // The tab should be active.
  ADD_ACTIVE = 1 << 0,

  // The tab should be pinned.
  ADD_PINNED = 1 << 1,

  // If not set the insertion index of the WebContents is left up to the Order
  // Controller associated, so the final insertion index may differ from the
  // specified index. Otherwise the index supplied is used.
  ADD_FORCE_INDEX = 1 << 2,

  // If set the newly inserted tab's opener is set to the active tab. If not
  // set the tab may still inherit the opener under certain situations.
  ADD_INHERIT_OPENER = 1 << 3,
};

// Enumerates the collapse state of the vertical tab strip.
// KEEP IN SYNC WITH THE VerticalTabStripCollapseState ENUM IN enums.xml.
// LINT.IfChange(VerticalTabStripCollapseState)
enum class VerticalTabStripCollapseState {
  kExpanded = 0,
  kCollapsed = 1,
  kMaxValue = kCollapsed,
};
// LINT.ThenChange(//tools/metrics/histograms/metadata/tab/enums.xml:VerticalTabStripCollapseState)

#endif  // CHROME_BROWSER_UI_TABS_TAB_ENUMS_H_
