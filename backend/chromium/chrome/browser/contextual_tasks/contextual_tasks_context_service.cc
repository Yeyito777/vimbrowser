// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/contextual_tasks/contextual_tasks_context_service.h"

#include <utility>

#include "url/gurl.h"

namespace contextual_tasks {

ContextualTasksContextService::ContextualTasksContextService() = default;

ContextualTasksContextService::~ContextualTasksContextService() = default;

void ContextualTasksContextService::GetRelevantTabsForQuery(
    const TabSelectionOptions& options,
    const std::string& query,
    const std::vector<GURL>& explicit_urls,
    base::OnceCallback<void(std::vector<content::WebContents*>)> callback) {
  std::move(callback).Run({});
}

}  // namespace contextual_tasks
