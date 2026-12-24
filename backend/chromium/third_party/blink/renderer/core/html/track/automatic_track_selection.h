// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_HTML_TRACK_AUTOMATIC_TRACK_SELECTION_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_HTML_TRACK_AUTOMATIC_TRACK_SELECTION_H_

#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"

namespace blink {

class TextTrackList;
class TrackGroup;

class AutomaticTrackSelection {
  STACK_ALLOCATED();

 public:
  explicit AutomaticTrackSelection(bool force_enable_subtitle_or_caption_track);

  void Perform(TextTrackList&);

 private:
  void PerformAutomaticTextTrackSelection(const TrackGroup&);
  void EnableDefaultMetadataTextTracks(const TrackGroup&);

  const bool force_enable_subtitle_or_caption_track_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_HTML_TRACK_AUTOMATIC_TRACK_SELECTION_H_
