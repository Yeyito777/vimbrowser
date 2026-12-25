// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "mojo/core/embedder/embedder.h"

#include <stdint.h>

#include <optional>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/task/single_thread_task_runner.h"
#include "base/task/task_runner.h"
#include "build/build_config.h"
#include "mojo/core/configuration.h"
#include "mojo/core/core_ipcz.h"
#include "mojo/core/ipcz_api.h"
#include "mojo/core/ipcz_driver/base_shared_memory_service.h"
#include "mojo/core/ipcz_driver/driver.h"
#include "mojo/core/ipcz_driver/transport.h"
#include "mojo/public/c/system/thunks.h"

namespace mojo::core {

void Init(const Configuration& configuration) {
  internal::g_configuration = configuration;

  CHECK(InitializeIpczNodeForProcess({
      .is_broker = configuration.is_broker_process,
      .use_local_shared_memory_allocation =
          configuration.is_broker_process ||
          configuration.force_direct_shared_memory_allocation,
  }));
  MojoEmbedderSetSystemThunks(GetMojoIpczImpl());
}

void Init() {
  Init(Configuration());
}

void ShutDown() {
  DestroyIpczNodeForProcess();
}

scoped_refptr<base::SingleThreadTaskRunner> GetIOTaskRunner() {
  return ipcz_driver::Transport::GetIOTaskRunner();
}

void InstallMojoIpczBaseSharedMemoryHooks() {
  ipcz_driver::BaseSharedMemoryService::InstallHooks();
}

}  // namespace mojo::core
