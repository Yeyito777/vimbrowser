// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef SERVICES_VIDEO_CAPTURE_DEVICE_FACTORY_H_
#define SERVICES_VIDEO_CAPTURE_DEVICE_FACTORY_H_

#include "base/memory/raw_ptr.h"
#include "media/capture/mojom/video_capture_types.mojom.h"
#include "services/video_capture/device.h"

namespace video_capture {

class DeviceFactory {
 public:
  struct DeviceInfo {
    raw_ptr<Device> device;
    media::VideoCaptureError result_code;
  };
  using CreateDeviceCallback = base::OnceCallback<void(DeviceInfo)>;
  using GetDeviceInfosCallback = base::OnceCallback<void(
      const std::vector<media::VideoCaptureDeviceInfo>&)>;

  virtual void GetDeviceInfos(GetDeviceInfosCallback callback) = 0;

  virtual void CreateDevice(const std::string& device_id,
                            CreateDeviceCallback callback) = 0;

  virtual void StopDevice(const std::string device_id) = 0;

  virtual ~DeviceFactory() = default;
};

}  // namespace video_capture

#endif  // SERVICES_VIDEO_CAPTURE_DEVICE_FACTORY_H_
