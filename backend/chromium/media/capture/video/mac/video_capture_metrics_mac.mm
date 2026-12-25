// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import "media/capture/video/mac/video_capture_metrics_mac.h"

#include <AVFoundation/AVFoundation.h>
#include <CoreMediaIO/CoreMediaIO.h>
#include <Foundation/Foundation.h>
#import <IOKit/audio/IOAudioTypes.h>

#include "base/apple/bridging.h"
#include "base/apple/scoped_cftyperef.h"
#include "base/metrics/histogram_functions.h"
#import "media/capture/video/apple/video_capture_device_avfoundation.h"
#include "media/capture/video/video_capture_device_info.h"

@interface AVCaptureDevice (SPI)
- (UInt32)connectionID;
@end

namespace media {

namespace {
bool HasPrefix(NSString* string, NSString* prefix) {
  return [string rangeOfString:prefix
                       options:NSCaseInsensitiveSearch | NSAnchoredSearch]
             .location != NSNotFound;
}

}  // namespace

}  // namespace media
