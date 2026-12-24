// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CC_TILES_TILE_TASK_MANAGER_H_
#define CC_TILES_TILE_TASK_MANAGER_H_

#include <stddef.h>
#include <memory>

#include "base/memory/raw_ptr.h"
#include "cc/raster/raster_buffer_provider.h"
#include "cc/raster/task_graph_runner.h"
#include "cc/raster/tile_task.h"

namespace cc {

class CC_EXPORT TileTaskManager {
 public:
  TileTaskManager(const TileTaskManager&) = delete;
  ~TileTaskManager();

  TileTaskManager& operator=(const TileTaskManager&) = delete;

  static std::unique_ptr<TileTaskManager> Create(
      TaskGraphRunner* task_graph_runner);

  // Schedule running of tile tasks in |graph| and all dependencies.
  // Previously scheduled tasks that are not in |graph| will be canceled unless
  // already running. Once scheduled and if not canceled by next scheduling,
  // tasks are guaranteed to run.
  void ScheduleTasks(TaskGraph* graph);

  // Check for completed tasks and call OnTaskCompleted() on them.
  void CheckForCompletedTasks();

  // Shutdown after canceling all previously scheduled tasks.
  void Shutdown();

 private:
  explicit TileTaskManager(TaskGraphRunner* task_graph_runner);

  raw_ptr<TaskGraphRunner> task_graph_runner_;
  const NamespaceToken namespace_token_;
};

}  // namespace cc

#endif  // CC_TILES_TILE_TASK_MANAGER_H_
