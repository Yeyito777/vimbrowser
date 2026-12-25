// Linux feature inheritance probe. See test-platform-base.py.

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "base/at_exit.h"
#include "base/base_switches.h"
#include "base/check.h"
#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/process/launch.h"
#include "base/process/process.h"

namespace {

using base::FeatureList;
BASE_FEATURE(kPlatformDefault, base::FEATURE_ENABLED_BY_DEFAULT);
BASE_FEATURE(kPlatformEnabled, base::FEATURE_DISABLED_BY_DEFAULT);
BASE_FEATURE(kOnByDefault, base::FEATURE_ENABLED_BY_DEFAULT);
BASE_FEATURE(kOffByDefault, base::FEATURE_DISABLED_BY_DEFAULT);
BASE_FEATURE(kPlain, base::FEATURE_DISABLED_BY_DEFAULT);
BASE_FEATURE(kWithParams, base::FEATURE_DISABLED_BY_DEFAULT);
BASE_FEATURE(kWithTrial, base::FEATURE_DISABLED_BY_DEFAULT);
BASE_FEATURE(kDisabled, base::FEATURE_ENABLED_BY_DEFAULT);
constexpr base::FeatureParam<int> kLimit{&kWithParams, "limit", 3};
constexpr base::FeatureParam<std::string> kText{&kWithParams, "text", "abc"};

void CheckFeatures() {
  CHECK(FeatureList::IsEnabled(kPlain));
  CHECK(FeatureList::IsEnabled(kWithParams));
  CHECK(FeatureList::IsEnabled(kWithTrial));
  // The switches win over the platform's list, disabling wins over enabling.
  CHECK(!FeatureList::IsEnabled(kDisabled));
  CHECK(!FeatureList::IsEnabled(kPlatformDefault));
  CHECK(FeatureList::IsEnabled(kPlatformEnabled));
  CHECK(FeatureList::IsEnabled(kOnByDefault));
  CHECK(!FeatureList::IsEnabled(kOffByDefault));
  CHECK(!FeatureList::GetStateIfOverridden(kOnByDefault));
  CHECK(FeatureList::GetStateIfOverridden(kPlain) == true);
  // Parameters keep their defaults.
  CHECK(kLimit.Get() == 3);
  CHECK(kText.Get() == "abc");
}

void Launch(const base::CommandLine& command) {
  auto list = std::make_unique<FeatureList>();
  list->InitFromCommandLine(
      "Plain,WithParams:limit/7/text/x,WithTrial<Study.Group,Disabled",
      "Disabled");
  list->RegisterExtraFeatureOverrides(
      {{std::cref(kPlatformDefault), FeatureList::OVERRIDE_DISABLE_FEATURE},
       {std::cref(kPlatformEnabled), FeatureList::OVERRIDE_ENABLE_FEATURE},
       {std::cref(kPlain), FeatureList::OVERRIDE_DISABLE_FEATURE}});
  CHECK(list->IsFeatureOverriddenFromCommandLine(
      "Disabled", FeatureList::OVERRIDE_DISABLE_FEATURE));
  CHECK(list->IsFeatureOverriddenFromCommandLine(
      "WithParams", FeatureList::OVERRIDE_ENABLE_FEATURE));
  CHECK(!list->IsFeatureOverridden("OnByDefault"));
  FeatureList::SetInstance(std::move(list));
  CheckFeatures();

  std::string enabled;
  std::string disabled;
  FeatureList::GetInstance()->GetFeatureOverrides(&enabled, &disabled);
  base::CommandLine child(command.GetProgram());
  child.AppendSwitch("child");
  child.AppendSwitchASCII(switches::kEnableFeatures, enabled);
  child.AppendSwitchASCII(switches::kDisableFeatures, disabled);
  auto process = base::LaunchProcess(child, base::LaunchOptions());
  int status;
  CHECK(process.WaitForExit(&status));
  CHECK(status == 0);
}

}  // namespace

int main(int argc, char** argv) {
  base::AtExitManager at_exit;
  base::CommandLine::Init(argc, argv);
  const auto& command = *base::CommandLine::ForCurrentProcess();
  if (command.HasSwitch("child")) {
    FeatureList::InitInstance(
        command.GetSwitchValueASCII(switches::kEnableFeatures),
        command.GetSwitchValueASCII(switches::kDisableFeatures));
    CheckFeatures();
  } else {
    Launch(command);
  }
}
