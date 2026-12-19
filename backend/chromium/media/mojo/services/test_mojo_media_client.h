// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef MEDIA_MOJO_SERVICES_TEST_MOJO_MEDIA_CLIENT_H_
#define MEDIA_MOJO_SERVICES_TEST_MOJO_MEDIA_CLIENT_H_

#include <memory>

#include "media/mojo/services/mojo_media_client.h"

namespace media {

class AudioManager;
// Test MojoMediaClient for MediaService.
class TestMojoMediaClient final : public MojoMediaClient {
 public:
  TestMojoMediaClient();

  TestMojoMediaClient(const TestMojoMediaClient&) = delete;
  TestMojoMediaClient& operator=(const TestMojoMediaClient&) = delete;

  ~TestMojoMediaClient() final;

  // MojoMediaClient implementation.
  void Initialize() final;
  std::unique_ptr<CdmFactory> CreateCdmFactory(
      mojom::FrameInterfaceFactory* /* frame_interfaces */) final;

 private:
  std::unique_ptr<AudioManager> audio_manager_;
};

}  // namespace media

#endif  // MEDIA_MOJO_SERVICES_TEST_MOJO_MEDIA_CLIENT_H_
