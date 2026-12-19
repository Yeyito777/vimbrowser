// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/performance_manager/public/chrome_browser_main_extra_parts_performance_manager.h"

#include <memory>

#include "base/byte_count.h"
#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "base/power_monitor/battery_state_sampler.h"
#include "base/power_monitor/power_monitor_buildflags.h"
#include "base/system/sys_info.h"
#include "base/time/default_tick_clock.h"
#include "build/build_config.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/memory/enterprise_memory_limit_pref_observer.h"
#include "chrome/browser/performance_manager/decorators/helpers/page_live_state_decorator_helper.h"
#include "chrome/browser/performance_manager/execution_context_priority/side_panel_loading_voter.h"
#include "chrome/browser/performance_manager/metrics/metrics_provider_desktop.h"
#include "chrome/browser/performance_manager/observers/page_load_metrics_observer.h"
#include "chrome/browser/performance_manager/policies/background_tab_loading_policy.h"
#include "chrome/browser/performance_manager/policies/best_effort_task_inhibiting_policy.h"
#include "chrome/browser/performance_manager/policies/frame_throttling_policy.h"
#include "chrome/browser/performance_manager/policies/keep_alive_dse_policy.h"
#include "chrome/browser/performance_manager/policies/policy_features.h"
#include "chrome/browser/performance_manager/policies/termination_target_policy.h"
#include "chrome/browser/performance_manager/policies/transient_keep_alive_policy.h"
#include "chrome/browser/performance_manager/policies/working_set_trimmer_policy.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/browser/sessions/session_restore.h"
#include "chrome/common/chrome_features.h"
#include "components/memory_pressure/multi_source_memory_pressure_monitor.h"
#include "components/performance_manager/decorators/page_aggregator.h"
#include "components/performance_manager/embedder/graph_features.h"
#include "components/performance_manager/embedder/performance_manager_lifetime.h"
#include "components/performance_manager/embedder/performance_manager_registry.h"
#include "components/performance_manager/embedder/scoped_global_scenario_memory.h"
#include "components/performance_manager/graph/policies/process_priority_policy.h"
#include "components/performance_manager/performance_manager_feature_observer_client.h"
#include "components/performance_manager/public/decorators/page_live_state_decorator.h"
#include "components/performance_manager/public/decorators/page_load_tracker_decorator_helper.h"
#include "components/performance_manager/public/decorators/process_metrics_decorator.h"
#include "components/performance_manager/public/execution_context_priority/priority_voting_system.h"
#include "components/performance_manager/public/features.h"
#include "components/performance_manager/public/graph/graph.h"
#include "components/performance_manager/public/metrics/page_resource_monitor.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/common/content_features.h"
#include "content/public/common/content_switches.h"


#if BUILDFLAG(ENABLE_EXTENSIONS)
#include "chrome/browser/performance_manager/extension_watcher.h"
#endif

#include "chrome/browser/tab_contents/form_interaction_tab_helper.h"
#include "components/performance_manager/freezing/freezer.h"
#include "components/performance_manager/freezing/freezing_policy.h"
#include "components/performance_manager/public/freezing/freezing.h"


namespace {

ChromeBrowserMainExtraPartsPerformanceManager* g_instance = nullptr;

// vimbrowser: tab discarding is removed, so frozen pages whose memory keeps
// growing are left alone.
class FreezingDiscarder : public performance_manager::freezing::Discarder {
 public:
  FreezingDiscarder() = default;
  ~FreezingDiscarder() override = default;

  // performance_manager::freezing::Discarder:
  void DiscardPages(
      performance_manager::Graph* graph,
      std::vector<const performance_manager::PageNode*> page_nodes) override {}
};


}  // namespace

ChromeBrowserMainExtraPartsPerformanceManager::
    ChromeBrowserMainExtraPartsPerformanceManager()
    : feature_observer_client_(
          std::make_unique<
              performance_manager::PerformanceManagerFeatureObserverClient>()),
      global_performance_scenario_memory_(
          std::make_unique<performance_manager::ScopedGlobalScenarioMemory>()) {
  DCHECK(!g_instance);
  g_instance = this;
}

ChromeBrowserMainExtraPartsPerformanceManager::
    ~ChromeBrowserMainExtraPartsPerformanceManager() {
  DCHECK_EQ(this, g_instance);
  g_instance = nullptr;
}

// static
ChromeBrowserMainExtraPartsPerformanceManager*
ChromeBrowserMainExtraPartsPerformanceManager::GetInstance() {
  return g_instance;
}

// static
void ChromeBrowserMainExtraPartsPerformanceManager::CreatePoliciesAndDecorators(
    performance_manager::Graph* graph) {
  graph->PassToGraph(
      std::make_unique<performance_manager::ProcessMetricsDecorator>());
  graph->PassToGraph(
      std::make_unique<performance_manager::PageLiveStateDecorator>());

  if (performance_manager::policies::WorkingSetTrimmerPolicy::
          PlatformSupportsWorkingSetTrim()) {
    graph->PassToGraph(performance_manager::policies::WorkingSetTrimmerPolicy::
                           CreatePolicyForPlatform());
  }

  // vimbrowser: no discard eligibility policy or page discarding helper (tab
  // discarding is removed).

  graph->PassToGraph(FormInteractionTabHelper::CreateGraphObserver());

  // vimbrowser: no urgent page discarding (tab discarding is removed).

  graph->PassToGraph(std::make_unique<
                     performance_manager::policies::BackgroundTabLoadingPolicy>(
      base::BindRepeating([]() {
        content::GetUIThreadTaskRunner({})->PostTask(
            FROM_HERE,
            base::BindOnce(&SessionRestore::OnTabLoaderFinishedLoadingTabs));
      })));

  // The freezing policy isn't enabled on Android yet as it doesn't play well
  // with the freezing logic already in place in renderers. This logic should be
  // moved to PerformanceManager, this is tracked in https://crbug.com/1156803.
  // vimbrowser: no discard opt-out checker (tab discarding is removed).
  graph->PassToGraph(std::make_unique<performance_manager::FreezingPolicy>(
      std::make_unique<FreezingDiscarder>(), /*opt_out_checker=*/nullptr));

  if (base::FeatureList::IsEnabled(performance_manager::features::
                                       kEnableBestEffortTaskInhibitingPolicy)) {
    graph->PassToGraph(
        std::make_unique<
            performance_manager::policies::BestEffortTaskInhibitingPolicy>());
  }

  graph->PassToGraph(
      std::make_unique<performance_manager::metrics::PageResourceMonitor>());

  if (base::FeatureList::IsEnabled(
          performance_manager::features::kThrottleUnimportantFrameRate)) {
    graph->PassToGraph(std::make_unique<
                       performance_manager::policies::FrameThrottlingPolicy>());
  }

  if (base::FeatureList::IsEnabled(
          performance_manager::features::kPMProcessPriorityPolicy)) {
    graph->PassToGraph(std::make_unique<
                       performance_manager::policies::ProcessPriorityPolicy>());
  }


  if (auto* voting_system = graph->GetRegisteredObjectAs<
                            performance_manager::execution_context_priority::
                                PriorityVotingSystem>()) {
    // Ensures the contents of a Side Panel loads at a high priority, even when
    // it is not visible.
    voting_system
        ->AddPriorityVoter<performance_manager::execution_context_priority::
                               SidePanelLoadingVoter>();
  }

  if (base::FeatureList::IsEnabled(performance_manager::features::
                                       kKeepDefaultSearchEngineRendererAlive)) {
    graph->PassToGraph(
        std::make_unique<performance_manager::policies::KeepAliveDSEPolicy>());
  }

  if (base::FeatureList::IsEnabled(
          performance_manager::features::kTransientKeepAlivePolicy)) {
    graph->PassToGraph(
        std::make_unique<
            performance_manager::policies::TransientKeepAlivePolicy>());
  }
}

content::FeatureObserverClient*
ChromeBrowserMainExtraPartsPerformanceManager::GetFeatureObserverClient() {
  return feature_observer_client_.get();
}

void ChromeBrowserMainExtraPartsPerformanceManager::PostCreateThreads() {
  CHECK(g_browser_process->local_state());
  performance_manager_lifetime_ =
      std::make_unique<performance_manager::PerformanceManagerLifetime>(
          performance_manager::GraphFeatures::WithDefault(),
          base::BindOnce(&ChromeBrowserMainExtraPartsPerformanceManager::
                             CreatePoliciesAndDecorators),
          g_browser_process->local_state());

  // There are no existing loaded profiles.
  DCHECK(g_browser_process->profile_manager()->GetLoadedProfiles().empty());

  g_browser_process->profile_manager()->AddObserver(this);

  // vimbrowser: no Memory Saver, Battery Saver or performance detection
  // (performance controls are removed).
  page_load_metrics_observer_ =
      std::make_unique<performance_manager::PageLoadMetricsObserver>();
  page_live_state_data_helper_ =
      std::make_unique<performance_manager::PageLiveStateDecoratorHelper>();
  page_load_tracker_decorator_helper_ =
      std::make_unique<performance_manager::PageLoadTrackerDecoratorHelper>();
#if BUILDFLAG(ENABLE_EXTENSIONS)
  extension_watcher_ =
      std::make_unique<performance_manager::ExtensionWatcher>();
#endif

  // Some browser tests need to control how the battery state behaves, so they
  // install a test `BatteryStateSampler` before browser setup.
  if (!base::BatteryStateSampler::HasTestingInstance()) {
    // The ChromeOS `BatteryLevelProvider` and `SamplingEventSource`
    // implementations are in `components` for dependency reasons, so they need
    // to be created here and passed in explicitly to `BatteryStateSampler`.
    // TODO(crbug.com/40871810): All of the battery level machinery should be in
    // the same location, and the ifdefs should be contained to the
    // `BatteryLevelProvider` and SamplingEventSource` instantiation functions.
#if BUILDFLAG(HAS_BATTERY_LEVEL_PROVIDER_IMPL)
    battery_state_sampler_ = std::make_unique<base::BatteryStateSampler>();
#endif
  }
}

void ChromeBrowserMainExtraPartsPerformanceManager::PostBrowserStart() {
  // The MemoryPressureMonitor might not be available in some tests.
  if (memory_pressure::MultiSourceMemoryPressureMonitor::Get()) {
    if (memory::EnterpriseMemoryLimitPrefObserver::PlatformIsSupported()) {
      memory_limit_pref_observer_ =
          std::make_unique<memory::EnterpriseMemoryLimitPrefObserver>(
              g_browser_process->local_state());
    }
  }
}

void ChromeBrowserMainExtraPartsPerformanceManager::PreMainMessageLoopRun() {
  // This object is created by the metrics service before threads, but is
  // initialized here.
  performance_manager::MetricsProviderDesktop::GetInstance()->Initialize();
}

void ChromeBrowserMainExtraPartsPerformanceManager::PostMainMessageLoopRun() {
  // |memory_limit_pref_observer_| must be destroyed before its |pref_service_|
  // is destroyed, as the observer's PrefChangeRegistrar's destructor uses the
  // pref_service.
  memory_limit_pref_observer_.reset();

  g_browser_process->profile_manager()->RemoveObserver(this);
  profile_observations_.RemoveAllObservations();

#if BUILDFLAG(ENABLE_EXTENSIONS)
  extension_watcher_.reset();
#endif
  page_load_tracker_decorator_helper_.reset();
  page_live_state_data_helper_.reset();
  page_load_metrics_observer_.reset();


  if (battery_state_sampler_)
    battery_state_sampler_->Shutdown();

  // Releasing `performance_manager_lifetime_` will tear down the registry and
  // graph safely.
  performance_manager_lifetime_.reset();
}

void ChromeBrowserMainExtraPartsPerformanceManager::OnProfileAdded(
    Profile* profile) {
  profile_observations_.AddObservation(profile);
  performance_manager::PerformanceManagerRegistry::GetInstance()
      ->NotifyBrowserContextAdded(profile);
}

void ChromeBrowserMainExtraPartsPerformanceManager::
    OnOffTheRecordProfileCreated(Profile* off_the_record) {
  OnProfileAdded(off_the_record);
}

void ChromeBrowserMainExtraPartsPerformanceManager::OnProfileWillBeDestroyed(
    Profile* profile) {
  profile_observations_.RemoveObservation(profile);
  performance_manager::PerformanceManagerRegistry::GetInstance()
      ->NotifyBrowserContextRemoved(profile);
}
