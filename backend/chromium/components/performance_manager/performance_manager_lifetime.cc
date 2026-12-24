// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/performance_manager/embedder/performance_manager_lifetime.h"

#include "base/functional/bind.h"
#include "components/performance_manager/decorators/frame_visibility_decorator.h"
#include "components/performance_manager/decorators/page_load_tracker_decorator.h"
#include "components/performance_manager/decorators/process_priority_aggregator.h"
#include "components/performance_manager/execution_context/execution_context_registry_impl.h"
#include "components/performance_manager/execution_context_priority/force_foreground_voter.h"
#include "components/performance_manager/execution_context_priority/frame_audible_voter.h"
#include "components/performance_manager/execution_context_priority/frame_capturing_media_stream_voter.h"
#include "components/performance_manager/execution_context_priority/frame_visibility_voter.h"
#include "components/performance_manager/execution_context_priority/inherit_client_priority_voter.h"
#include "components/performance_manager/graph/tracing_observer.h"
#include "components/performance_manager/performance_manager_impl.h"
#include "components/performance_manager/public/execution_context_priority/priority_voting_system.h"
#include "components/performance_manager/public/graph/graph.h"
#include "components/performance_manager/public/user_tuning/prefs.h"
#include "components/prefs/pref_service.h"

#if BUILDFLAG(IS_MAC)
#include "components/performance_manager/execution_context_priority/inherit_parent_priority_voter.h"
#endif  // BUILDFLAG(IS_MAC)

namespace performance_manager {

namespace {

// Adds the default set of execution context voters.
void AddVoters(GraphImpl* graph, PrefService* pref_service) {
  if (auto* priority_voting_system =
          graph->GetRegisteredObjectAs<
              execution_context_priority::PriorityVotingSystem>()) {
    // When a frame is visible, casts a USER_BLOCKING vote.
    priority_voting_system
        ->AddPriorityVoter<execution_context_priority::FrameVisibilityVoter>();

    // Casts a USER_BLOCKING vote when a frame is audible.
    priority_voting_system
        ->AddPriorityVoter<execution_context_priority::FrameAudibleVoter>();

    // Casts a USER_BLOCKING vote when a frame is capturing a media stream.
    priority_voting_system->AddPriorityVoter<
        execution_context_priority::FrameCapturingMediaStreamVoter>();

    // Casts a vote for each child worker with the client's priority.
    priority_voting_system->AddPriorityVoter<
        execution_context_priority::InheritClientPriorityVoter>();

#if !BUILDFLAG(IS_ANDROID)
    bool force_foreground_priority_policy_enabled =
        pref_service &&
        pref_service->GetBoolean(performance_manager::user_tuning::prefs::
                                     kForceForegroundPriorityForAllTabs);
#else
    // User tuning local state prefs are not registered on Android.
    bool force_foreground_priority_policy_enabled = false;
#endif  // !BUILDFLAG(IS_ANDROID)
    // Casts a USER_BLOCKING vote for all frames and workers.
    if (force_foreground_priority_policy_enabled) {
      priority_voting_system->AddPriorityVoter<
          execution_context_priority::ForceForegroundVoter>();
    }

#if BUILDFLAG(IS_MAC)
    // Casts a vote for each child frame with the parent's priority.
    priority_voting_system->AddPriorityVoter<
        execution_context_priority::InheritParentPriorityVoter>();
#endif
  }
}

void InstallGraphFeatures(Graph* graph) {
  graph->PassToGraph(std::make_unique<FrameVisibilityDecorator>());
  graph->PassToGraph(std::make_unique<PageLoadTrackerDecorator>());
  // The PriorityVotingSystem depends on FrameVisibilityDecorator and so must be
  // installed after.
  graph->PassToGraph(
      std::make_unique<execution_context_priority::PriorityVotingSystem>());
  graph->PassToGraph(std::make_unique<ProcessPriorityAggregator>());
  graph->PassToGraph(std::make_unique<TracingObserverList>());
}

}  // namespace

PerformanceManagerLifetime::PerformanceManagerLifetime(
    GraphCreatedCallback graph_created_callback,
    PrefService* pref_service) {
  performance_manager_ = PerformanceManagerImpl::Create();
  GraphImpl* graph = PerformanceManagerImpl::GetGraphImpl();
  InstallGraphFeatures(graph);
  AddVoters(graph, pref_service);
  std::move(graph_created_callback).Run(graph);
  performance_manager_registry_ =
      performance_manager::PerformanceManagerRegistry::Create();
}

PerformanceManagerLifetime::~PerformanceManagerLifetime() {
  // There may still be worker hosts, WebContents and RenderProcessHosts with
  // attached user data, retaining WorkerNodes, PageNodes, FrameNodes and
  // ProcessNodes. Tear down the registry to release these nodes.
  performance_manager_registry_->TearDown();
  performance_manager_registry_.reset();
  performance_manager::DestroyPerformanceManager(
      std::move(performance_manager_));
}

void DestroyPerformanceManager(std::unique_ptr<PerformanceManager> instance) {
  PerformanceManagerImpl::Destroy(std::move(instance));
}

}  // namespace performance_manager
