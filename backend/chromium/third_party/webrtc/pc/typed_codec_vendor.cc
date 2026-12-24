/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "pc/typed_codec_vendor.h"

#include "api/media_types.h"
#include "media/base/codec.h"
#include "media/base/codec_list.h"
#include "media/base/media_engine.h"

namespace webrtc {

namespace {

Codecs GetLegacyVideoCodecs(const VideoEngineInterface& video,
                            bool is_sender,
                            bool rtx_enabled) {
  return is_sender ? video.LegacySendCodecs(rtx_enabled)
                   : video.LegacyRecvCodecs(rtx_enabled);
}

Codecs GetCodecs(const MediaEngineInterface* media_engine,
                 MediaType type,
                 bool is_sender,
                 bool rtx_enabled) {
  const VoiceEngineInterface& voice = media_engine->voice();
  const VideoEngineInterface& video = media_engine->video();
  // Use current mechanisms for getting codecs from media engine.
  return (type == MediaType::AUDIO)
             ? (is_sender ? voice.LegacySendCodecs() : voice.LegacyRecvCodecs())
             : GetLegacyVideoCodecs(video, is_sender, rtx_enabled);
}

}  // namespace

TypedCodecVendor::TypedCodecVendor(const MediaEngineInterface* media_engine,
                                   MediaType type,
                                   bool is_sender,
                                   bool rtx_enabled)
    : codecs_(CodecList::CreateFromTrustedData(
          GetCodecs(media_engine, type, is_sender, rtx_enabled))) {}

}  // namespace webrtc
