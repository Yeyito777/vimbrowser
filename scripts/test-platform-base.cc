// Linux feature inheritance probes. See test-platform-base.py.

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "base/at_exit.h"
#include "base/base_switches.h"
#include "base/check.h"
#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/memory/shared_memory_switch.h"
#include "base/metrics/field_trial.h"
#include "base/metrics/field_trial_params.h"
#include "base/no_destructor.h"
#include "base/posix/global_descriptors.h"
#include "base/process/launch.h"
#include "base/process/process.h"

namespace {

using base::FeatureList;
using base::FieldTrialList;
constexpr int kDescriptor = 17;
BASE_FEATURE(kPlatformDefault, base::FEATURE_ENABLED_BY_DEFAULT);
BASE_FEATURE(kReported, base::FEATURE_DISABLED_BY_DEFAULT);
BASE_FEATURE(kConfigured, base::FEATURE_DISABLED_BY_DEFAULT);

void CheckChild(const base::CommandLine& command, const std::string& mode) {
  const bool snapshot = mode != "plain";
  CHECK(command.HasSwitch(switches::kFieldTrialHandle) == snapshot);
  if (snapshot) {
    base::GlobalDescriptors::GetInstance()->Set(kDescriptor, kDescriptor);
  }
  auto list = std::make_unique<FeatureList>();
  FieldTrialList::InitializeChildFeatures(command, list.get());
  CHECK(list->IsFeatureOverriddenFromCommandLine(
      "Disabled", FeatureList::OVERRIDE_DISABLE_FEATURE));
  CHECK(list->IsFeatureOverriddenFromCommandLine(
      "Reported", FeatureList::OVERRIDE_ENABLE_FEATURE));
  CHECK(list->IsFeatureOverridden("KeepDefault") == (mode == "default"));
  FeatureList::SetInstance(std::move(list));
  CHECK(!FeatureList::IsEnabled(kPlatformDefault));
  if (mode == "trials") {
    CHECK(FieldTrialList::IsTrialActive("AlreadyActive"));
    CHECK(FieldTrialList::IsTrialActive("Private"));
    CHECK(!FieldTrialList::IsTrialActive("Report"));
    CHECK(!FieldTrialList::IsTrialActive("Study"));
    base::FieldTrial::ActiveGroups active;
    FieldTrialList::GetActiveFieldTrialGroups(&active);
    CHECK(active.size() == 1);
    CHECK(active[0].trial_name == "AlreadyActive");
    CHECK(active[0].group_name == "Chosen");
    CHECK(active[0].is_overridden);
    CHECK(FeatureList::IsEnabled(kReported));
    CHECK(FieldTrialList::IsTrialActive("Report"));
    CHECK(FeatureList::IsEnabled(kConfigured));
    CHECK(FieldTrialList::IsTrialActive("Study"));
    base::FieldTrialParams params;
    CHECK(base::GetFieldTrialParamsByFeature(kConfigured, &params));
    CHECK(params.size() == 2);
    CHECK(params.at("empty").empty());
    CHECK(params.at("text") == "punctuation:/%,.<*");
  }
}

void Launch(const base::CommandLine& command, const std::string& mode) {
  auto list = std::make_unique<FeatureList>();
  list->InitFromCommandLine(mode == "default" ? "Reported,Disabled,*KeepDefault"
                                              : "Reported,Disabled",
                            "Disabled");
  list->RegisterExtraFeatureOverrides(
      {{std::cref(kPlatformDefault), FeatureList::OVERRIDE_DISABLE_FEATURE}});
  if (mode == "trials") {
    CHECK(
        FieldTrialList::CreateTrialsFromString("*AlreadyActive/Chosen/", true));
    FieldTrialList::CreateFieldTrial("Private", "Low", true)->Activate();
    list->AssociateReportingFieldTrial(
        "Reported", FeatureList::OVERRIDE_ENABLE_FEATURE,
        FieldTrialList::CreateFieldTrial("Report", "Pending"));
    CHECK(base::AssociateFieldTrialParams(
        "Study", "Group", {{"empty", ""}, {"text", "punctuation:/%,.<*"}}));
    list->RegisterFieldTrialOverride(
        "Configured", FeatureList::OVERRIDE_ENABLE_FEATURE,
        FieldTrialList::CreateFieldTrial("Study", "Group"));
  }
  FeatureList::SetInstance(std::move(list));

  base::CommandLine child(command.GetProgram());
  child.AppendSwitch("child");
  child.AppendSwitchASCII("mode", mode);
  base::LaunchOptions options;
  base::shared_memory::SharedMemorySwitch transport(switches::kFieldTrialHandle,
                                                    0, kDescriptor);
  FieldTrialList::PopulateLaunchOptionsWithFieldTrialState(&transport, &child,
                                                           &options);
  auto& fd = transport.out_descriptor_to_share;
  CHECK(fd.is_valid() == (mode != "plain"));
  if (fd.is_valid()) {
    options.fds_to_remap.emplace_back(fd.get(), kDescriptor);
  }
  auto process = base::LaunchProcess(child, options);
  int status;
  CHECK(process.WaitForExit(&status));
  CHECK(status == 0);
}

}  // namespace

int main(int argc, char** argv) {
  base::AtExitManager at_exit;
  base::CommandLine::Init(argc, argv);
  const auto& command = *base::CommandLine::ForCurrentProcess();
  const auto mode = command.GetSwitchValueASCII("mode");
  static base::NoDestructor<FieldTrialList> trials;
  if (command.HasSwitch("child")) {
    CheckChild(command, mode);
  } else {
    Launch(command, mode);
  }
}
