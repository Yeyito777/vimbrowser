// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: in-product help (IPH) is never shown. Tracker::Create returns a
// tracker that records nothing, never triggers a promo and is initialized from
// the start. The event database, the IPH configurations and their field-trial
// plumbing are not built.

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/task/sequenced_task_runner.h"
#include "components/feature_engagement/public/session_controller.h"
#include "components/feature_engagement/public/tracker.h"

namespace feature_engagement {

namespace {

class NoopTracker : public Tracker {
 public:
  NoopTracker() = default;
  ~NoopTracker() override = default;

  void NotifyEvent(const std::string& event) override {}
  void NotifyUsedEvent(const base::Feature& feature) override {}
  void ClearEventData(const base::Feature& feature) override {}
  EventList ListEvents(const base::Feature& feature) const override {
    return {};
  }
  bool ShouldTriggerHelpUI(const base::Feature& feature) override {
    return false;
  }
  TriggerDetails ShouldTriggerHelpUIWithSnooze(
      const base::Feature& feature) override {
    return TriggerDetails(false, false);
  }
  bool WouldTriggerHelpUI(const base::Feature& feature) const override {
    return false;
  }
  bool HasEverTriggered(const base::Feature& feature,
                        bool from_window) const override {
    return false;
  }
  TriggerState GetTriggerState(const base::Feature& feature) const override {
    return TriggerState::HAS_NOT_BEEN_DISPLAYED;
  }
  void Dismissed(const base::Feature& feature) override {}
  void DismissedWithSnooze(const base::Feature& feature,
                           std::optional<SnoozeAction> snooze_action) override {
  }
  std::unique_ptr<DisplayLockHandle> AcquireDisplayLock() override {
    return nullptr;
  }
  void SetPriorityNotification(const base::Feature& feature) override {}
  std::optional<std::string> GetPendingPriorityNotification() override {
    return std::nullopt;
  }
  void RegisterPriorityNotificationHandler(const base::Feature& feature,
                                           base::OnceClosure callback) override {
  }
  void UnregisterPriorityNotificationHandler(
      const base::Feature& feature) override {}
  bool IsInitialized() const override { return true; }
  void AddOnInitializedCallback(OnInitializedCallback callback) override {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(callback), true));
  }
  const Configuration* GetConfigurationForTesting() const override {
    return nullptr;
  }
  void SetClockForTesting(const base::Clock& clock,
                          base::Time initial_now) override {}
  bool IsInFeatureTestMode() const override { return false; }
};

}  // namespace

// static
std::unique_ptr<Tracker> Tracker::Create(
    const base::FilePath& storage_dir,
    const base::FilePath& device_storage_dir,
    PrefService* pref_service,
    const scoped_refptr<base::SequencedTaskRunner>& background_task_runner,
    leveldb_proto::ProtoDatabaseProvider* db_provider,
    std::unique_ptr<TrackerEventExporter> event_exporter,
    const ConfigurationProviderList& configuration_providers,
    std::unique_ptr<SessionController> session_controller) {
  return std::make_unique<NoopTracker>();
}

// static
void Tracker::PropagateTestStateToChildProcess(
    base::CommandLine& command_line) {}

}  // namespace feature_engagement
