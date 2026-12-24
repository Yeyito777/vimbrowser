// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/html/track/automatic_track_selection.h"

#include "third_party/blink/renderer/bindings/core/v8/v8_text_track_kind.h"
#include "third_party/blink/renderer/core/html/track/text_track.h"
#include "third_party/blink/renderer/core/html/track/text_track_list.h"
#include "third_party/blink/renderer/platform/language.h"

namespace blink {

class TrackGroup {
  STACK_ALLOCATED();

 public:
  enum GroupKind { kCaptionsAndSubtitles, kDescription, kChapter, kMetadata };

  explicit TrackGroup(GroupKind kind)
      : visible_track(nullptr),
        default_track(nullptr),
        kind(kind),
        has_src_lang(false) {}

  HeapVector<Member<TextTrack>> tracks;
  TextTrack* visible_track;
  TextTrack* default_track;
  GroupKind kind;
  bool has_src_lang;
};

static bool IsVisualTrackInPreferredLanguage(const TextTrack& track) {
  if (!track.IsVisualKind() || track.language().empty()) {
    return false;
  }

  Vector<AtomicString> languages = UserPreferredLanguages();
  return IndexOfBestMatchingLanguageInList(track.language(), languages) <
         languages.size();
}

AutomaticTrackSelection::AutomaticTrackSelection(
    bool force_enable_subtitle_or_caption_track)
    : force_enable_subtitle_or_caption_track_(
          force_enable_subtitle_or_caption_track) {}

void AutomaticTrackSelection::PerformAutomaticTextTrackSelection(
    const TrackGroup& group) {
  DCHECK(group.tracks.size());

  // First, find the track in the group that should be enabled (if any).
  TextTrack* default_track = nullptr;
  TextTrack* fallback_track = nullptr;

  for (const auto& text_track : group.tracks) {
    if (IsVisualTrackInPreferredLanguage(*text_track)) {
      if (!default_track && text_track->IsDefault())
        default_track = text_track;

      if (!fallback_track)
        fallback_track = text_track;
    } else if (!group.visible_track && !default_track &&
               text_track->IsDefault()) {
      // * If the track element has a default attribute specified, and there is
      // no other text track in the media element's list of text tracks whose
      // text track mode is showing or showing by default
      //    Let the text track mode be showing by default.
      default_track = text_track;
    }
  }

  TextTrack* track_to_enable = default_track;

  if (!track_to_enable && force_enable_subtitle_or_caption_track_ &&
      group.kind == TrackGroup::kCaptionsAndSubtitles) {
    if (fallback_track)
      track_to_enable = fallback_track;
    else
      track_to_enable = group.tracks[0];
  }

  if (track_to_enable)
    track_to_enable->SetModeEnum(TextTrackMode::kShowing);
}

void AutomaticTrackSelection::EnableDefaultMetadataTextTracks(
    const TrackGroup& group) {
  DCHECK(group.tracks.size());

  // https://html.spec.whatwg.org/C/#honor-user-preferences-for-automatic-text-track-selection

  // 4. If there are any text tracks in the media element's list of text
  // tracks whose text track kind is metadata that correspond to track
  // elements with a default attribute set whose text track mode is set to
  // disabled, then set the text track mode of all such tracks to hidden
  for (auto& text_track : group.tracks) {
    if (text_track->mode() != TextTrackMode::kDisabled)
      continue;
    if (!text_track->IsDefault())
      continue;
    text_track->SetModeEnum(TextTrackMode::kHidden);
  }
}

void AutomaticTrackSelection::Perform(TextTrackList& text_tracks) {
  TrackGroup caption_and_subtitle_tracks(TrackGroup::kCaptionsAndSubtitles);
  TrackGroup description_tracks(TrackGroup::kDescription);
  TrackGroup chapter_tracks(TrackGroup::kChapter);
  TrackGroup metadata_tracks(TrackGroup::kMetadata);

  for (wtf_size_t i = 0; i < text_tracks.length(); ++i) {
    TextTrack* text_track = text_tracks.AnonymousIndexedGetter(i);
    if (!text_track)
      continue;

    TrackGroup* current_group;
    switch (text_track->kind().AsEnum()) {
      case V8TextTrackKind::Enum::kSubtitles:
      case V8TextTrackKind::Enum::kCaptions:
        current_group = &caption_and_subtitle_tracks;
        break;
      case V8TextTrackKind::Enum::kDescriptions:
        current_group = &description_tracks;
        break;
      case V8TextTrackKind::Enum::kChapters:
        current_group = &chapter_tracks;
        break;
      case V8TextTrackKind::Enum::kMetadata:
        current_group = &metadata_tracks;
        break;
      default:
        NOTREACHED();
    }

    if (!current_group->visible_track &&
        text_track->mode() == TextTrackMode::kShowing)
      current_group->visible_track = text_track;
    if (!current_group->default_track && text_track->IsDefault())
      current_group->default_track = text_track;

    // Do not add this track to the group if it has already been automatically
    // configured as we only want to perform selection once per track so that
    // adding another track after the initial configuration doesn't reconfigure
    // every track - only those that should be changed by the new addition. For
    // example all metadata tracks are disabled by default, and we don't want a
    // track that has been enabled by script to be disabled automatically when a
    // new metadata track is added later.
    if (text_track->HasBeenConfigured())
      continue;

    if (text_track->language().length())
      current_group->has_src_lang = true;
    current_group->tracks.push_back(text_track);
  }

  if (caption_and_subtitle_tracks.tracks.size())
    PerformAutomaticTextTrackSelection(caption_and_subtitle_tracks);
  if (description_tracks.tracks.size())
    PerformAutomaticTextTrackSelection(description_tracks);
  if (chapter_tracks.tracks.size())
    PerformAutomaticTextTrackSelection(chapter_tracks);
  if (metadata_tracks.tracks.size())
    EnableDefaultMetadataTextTracks(metadata_tracks);
}

}  // namespace blink
