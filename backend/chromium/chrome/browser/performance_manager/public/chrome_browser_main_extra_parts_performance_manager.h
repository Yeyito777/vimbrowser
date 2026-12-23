// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PERFORMANCE_MANAGER_PUBLIC_CHROME_BROWSER_MAIN_EXTRA_PARTS_PERFORMANCE_MANAGER_H_
#define CHROME_BROWSER_PERFORMANCE_MANAGER_PUBLIC_CHROME_BROWSER_MAIN_EXTRA_PARTS_PERFORMANCE_MANAGER_H_

#include <memory>

#include "base/scoped_multi_source_observation.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager_observer.h"
#include "chrome/browser/profiles/profile_observer.h"

class Profile;

namespace memory {
class EnterpriseMemoryLimitPrefObserver;
}  // namespace memory

namespace performance_manager {
class Graph;
class PageLoadTrackerDecoratorHelper;
class PageMirroredStateHelper;
class PerformanceManagerLifetime;
class ScopedGlobalScenarioMemory;
}  // namespace performance_manager

// Handles the initialization of the performance manager and a few dependent
// classes that create/manage graph nodes.
class ChromeBrowserMainExtraPartsPerformanceManager
    : public ProfileManagerObserver,
      public ProfileObserver {
 public:
  ChromeBrowserMainExtraPartsPerformanceManager();

  ChromeBrowserMainExtraPartsPerformanceManager(
      const ChromeBrowserMainExtraPartsPerformanceManager&) = delete;
  ChromeBrowserMainExtraPartsPerformanceManager& operator=(
      const ChromeBrowserMainExtraPartsPerformanceManager&) = delete;

  ~ChromeBrowserMainExtraPartsPerformanceManager() override;

  void PostCreateThreads();
  void PostBrowserStart();
  void PostMainMessageLoopRun();

 private:
  static void CreatePoliciesAndDecorators(performance_manager::Graph* graph);

  // ProfileManagerObserver:
  void OnProfileAdded(Profile* profile) override;

  // ProfileObserver:
  void OnOffTheRecordProfileCreated(Profile* off_the_record) override;
  void OnProfileWillBeDestroyed(Profile* profile) override;

  // Manages the lifetime of the PerformanceManager graph and registry for the
  // browser process.
  std::unique_ptr<performance_manager::PerformanceManagerLifetime>
      performance_manager_lifetime_;

  base::ScopedMultiSourceObservation<Profile, ProfileObserver>
      profile_observations_{this};

  // Needed to maintain the PageNode::IsBeingMirrored() property.
  std::unique_ptr<performance_manager::PageMirroredStateHelper>
      page_mirrored_state_helper_;

  // Needed to maintain the PageNode::IsLoading() property.
  std::unique_ptr<performance_manager::PageLoadTrackerDecoratorHelper>
      page_load_tracker_decorator_helper_;

  std::unique_ptr<performance_manager::ScopedGlobalScenarioMemory>
      global_performance_scenario_memory_;

  // Tracks changes to the MemoryLimitMbEnabled enterprise policy, and
  // starts/stops the EnterpriseMemoryLimitEvaluator accordingly.
  //
  // Only supported on some platforms, see
  // EnterpriseMemoryLimitPrefObserver::PlatformIsSupported for the list of
  // supported platforms.
  std::unique_ptr<memory::EnterpriseMemoryLimitPrefObserver>
      memory_limit_pref_observer_;
};

#endif  // CHROME_BROWSER_PERFORMANCE_MANAGER_PUBLIC_CHROME_BROWSER_MAIN_EXTRA_PARTS_PERFORMANCE_MANAGER_H_
