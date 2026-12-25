// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef MEDIA_FORMATS_MP4_DTSX_H_
#define MEDIA_FORMATS_MP4_DTSX_H_

#include <stdint.h>

#include <vector>

#include "media/base/media_export.h"
#include "media/base/media_log.h"

namespace media {

namespace mp4 {

// This class parses the DTSX information from decoder specific information
// embedded in the udts box in an ISO BMFF file.
// Please refer to SCTE DVS 243-4 Part 4 Table 12 - DTS-UHD Specific Box for
// more details.
class MEDIA_EXPORT DTSX {
 public:
  DTSX();
  DTSX(const DTSX& other);
  ~DTSX();

  // Parse the DTSX config from the udts box.
  bool Parse(const std::vector<uint8_t>& data, MediaLog* media_log);

  int GetFrameDuration() const;
  uint32_t GetChannelMask() const;

 private:
  // Logs the parameters of a DTSX stream to DVLOG level 3.
  void LogDtsxParameters();

  // Indicates the DTS-UHD decoder profile required to decode this stream
  uint8_t decoder_profile_code_ = 0;

  // Frame duration in samples.
  // Relative to BaseSamplingFrequency.
  int frame_duration_ = 0;

  // Indicates the maximum size of the audio payload.
  // Maxpayload is not the size of the largest audio frame in the presentation,
  // but rather a "not to exceed" value for buffer configuration and digital
  // audio interface purposes, and is inclusive of all required preambles,
  // headers, burst spacing, etc.
  int max_payload_ = 0;

  // The num of audio presentations encoded within DTS-UHD elementary stream.
  uint32_t num_presentations_ = 0;

  // A bit mask that indicates the channel layout encoded in the default
  // resentation
  // of the DTS-UHD bitstream.
  uint32_t channel_mask_ = 0;

  // The sampling frequency of the audio samples stored in the bitstream.
  // Calucalated by multiplying the BaseSamplingFrequency by SampleRateMod.
  int sampling_frequency_ = 0;
};

}  // namespace mp4

}  // namespace media

#endif  // MEDIA_FORMATS_MP4_DTSX_H_
