// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/user_education/browser_user_education_service.h"

#include "base/no_destructor.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/ui/tabs/features.h"
#include "chrome/browser/ui/ui_features.h"
#include "chrome/browser/ui/views/user_education/browser_help_bubble.h"
#include "chrome/browser/user_education/user_education_service.h"
#include "chrome/common/pref_names.h"
#include "components/lens/lens_features.h"
#include "components/prefs/pref_service.h"
#include "components/user_education/common/feature_promo/feature_promo_registry.h"
#include "components/user_education/common/feature_promo/impl/feature_promo_controller_impl.h"
#include "components/user_education/common/new_badge/new_badge_controller.h"
#include "components/user_education/common/new_badge/new_badge_specification.h"
#include "components/user_education/common/user_education_features.h"
#include "components/user_education/common/user_education_metadata.h"

// vimbrowser: Chrome's browser window (where IPH promos, tutorials and help
// bubbles are anchored) is never created, so no promos or tutorials are
// registered and there is no feature promo controller. "New" Badges stay
// registered: context menus still ask for them.

user_education::HelpBubbleDelegate* GetHelpBubbleDelegate() {
  static base::NoDestructor<BrowserHelpBubbleDelegate> delegate;
  return delegate.get();
}

void RegisterChromeHelpBubbleFactories(
    user_education::HelpBubbleFactoryRegistry& registry) {}

void MaybeRegisterChromeFeaturePromos(
    user_education::FeaturePromoRegistry& registry) {}

void MaybeRegisterChromeTutorials(
    user_education::TutorialRegistry& tutorial_registry) {}

void MaybeRegisterChromeNewBadges(user_education::NewBadgeRegistry& registry) {
  if (registry.IsFeatureRegistered(
          user_education::features::kNewBadgeTestFeature)) {
    return;
  }

  registry.RegisterFeature(user_education::NewBadgeSpecification(
      user_education::features::kNewBadgeTestFeature,
      user_education::Metadata(124, "Frizzle Team",
                               "Used to test \"New\" Badge logic.")));

  registry.RegisterFeature(user_education::NewBadgeSpecification(
      lens::features::kLensOverlay,
      user_education::Metadata(126, "jdonnelly@google.com, dfried@google.com",
                               "Shown in app and web context menus.")));

  registry.RegisterFeature(user_education::NewBadgeSpecification(
      features::kSideBySide,
      user_education::Metadata(
          141, "emshack@chromium.org",
          "Shown in the tab context menu when the user enters or exits split "
          "view.")));

  registry.RegisterFeature(user_education::NewBadgeSpecification(
      features::kSideBySideLinkMenuNewBadge,
      user_education::Metadata(141, "emshack@chromium.org",
                               "Shown in the link context menu to open the "
                               "link in a new split tab.")));

  registry.RegisterFeature(user_education::NewBadgeSpecification(
      tabs::kVerticalTabsPreviewBadge,
      user_education::Metadata(146, "stluong@chromium.org",
                               "Show the preview badge in the system context "
                               "menu to toggle the horizontal tab strip "
                               "to be a vertical tab strip")));

  registry.RegisterFeature(user_education::NewBadgeSpecification(
      tabs::kVerticalTabsNewBadge,
      user_education::Metadata(147, "stluong@chromium.org",
                               "Show the new badge in the system context menu "
                               "to toggle the horizontal tab strip "
                               "to be a vertical tab strip")));
}

std::unique_ptr<user_education::FeaturePromoControllerImpl>
CreateUserEducationResources(UserEducationService& user_education_service) {
  CHECK(user_education_service.new_badge_registry());
  MaybeRegisterChromeNewBadges(*user_education_service.new_badge_registry());
  user_education_service.new_badge_controller()->InitData();
  return nullptr;
}

void QueueLegalAndPrivacyNotices(Profile* profile) {}

bool DoesEnterprisePolicyBlockPromotions() {
  PrefService* local_state = g_browser_process->local_state();
  if (local_state && !local_state->GetBoolean(prefs::kPromotionsEnabled)) {
    return true;
  }
  return false;
}
