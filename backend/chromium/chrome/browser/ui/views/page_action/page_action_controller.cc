// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/page_action/page_action_controller.h"

#include <memory>
#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_forward.h"
#include "base/timer/timer.h"
#include "chrome/browser/ui/toolbar/pinned_toolbar/pinned_toolbar_actions_model.h"
#include "chrome/browser/ui/views/page_action/chip_selector.h"
#include "chrome/browser/ui/views/page_action/page_action_metrics_recorder.h"
#include "chrome/browser/ui/views/page_action/page_action_metrics_recorder_interface.h"
#include "chrome/browser/ui/views/page_action/page_action_model.h"
#include "chrome/browser/ui/views/page_action/page_action_page_metrics_recorder.h"
#include "chrome/browser/ui/views/page_action/page_action_properties_provider.h"
#include "chrome/browser/ui/views/page_action/page_action_view.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/actions/action_id.h"
#include "ui/actions/actions.h"

namespace page_actions {

using PassKey = base::PassKey<PageActionController>;

// vimbrowser: gutted (ScopedPageActionActivity::ScopedPageActionActivity is never constructed).

// vimbrowser: gutted (ScopedPageActionActivity::ScopedPageActionActivity is never constructed).

ScopedPageActionActivity& ScopedPageActionActivity::operator=(
    ScopedPageActionActivity&& other) noexcept {
  NOTREACHED();
}

ScopedPageActionActivity::~ScopedPageActionActivity() {
  NOTREACHED();
}

void ScopedPageActionActivity::RegisterWillDestroyControllerCallback() {}

// vimbrowser: gutted (PageActionControllerImpl::PageActionControllerImpl is never constructed).

PageActionControllerImpl::~PageActionControllerImpl() {
  NOTREACHED();
}

void PageActionControllerImpl::Initialize(
    tabs::TabInterface& tab_interface,
    const std::vector<actions::ActionId>& action_ids,
    const PageActionPropertiesProviderInterface& properties_provider) {}

void PageActionControllerImpl::Register(
    actions::ActionId action_id,
    bool is_tab_active,
    bool is_ephemeral,
    bool is_exempt_from_omnibox_suppression) {}

void PageActionControllerImpl::Show(actions::ActionId action_id) {}

void PageActionControllerImpl::Hide(actions::ActionId action_id) {}

void PageActionControllerImpl::ShowSuggestionChip(actions::ActionId action_id) {}

void PageActionControllerImpl::ShowSuggestionChip(
    actions::ActionId action_id,
    const SuggestionChipConfig& config) {}

void PageActionControllerImpl::DoShowSuggestionChip(
    actions::ActionId action_id,
    const SuggestionChipConfig& config) {}

void PageActionControllerImpl::HideSuggestionChip(actions::ActionId action_id) {}

void PageActionControllerImpl::DoHideSuggestionChip(
    actions::ActionId action_id) {}

void PageActionControllerImpl::ShowAnchoredMessage(
    actions::ActionId action_id) {}

void PageActionControllerImpl::DoShowAnchoredMessage(
    actions::ActionId action_id) {}

void PageActionControllerImpl::HideAnchoredMessage(
    actions::ActionId action_id) {}

void PageActionControllerImpl::DoHideAnchoredMessage(
    actions::ActionId action_id) {}

ScopedPageActionActivity PageActionControllerImpl::AddActivity(
    actions::ActionId action_id) {
  NOTREACHED();
}

void PageActionControllerImpl::DecrementActivityCounter(
    actions::ActionId action_id) {}

void PageActionControllerImpl::ActionItemChanged(
    const actions::ActionItem* action_item) {}

void PageActionControllerImpl::OnTabActivated(tabs::TabInterface* tab) {}

void PageActionControllerImpl::OnTabWillDeactivate(tabs::TabInterface* tab) {}

void PageActionControllerImpl::SetModelsTabActive(bool is_active) {}

void PageActionControllerImpl::OverrideText(
    actions::ActionId action_id,
    const std::u16string& override_text) {}

void PageActionControllerImpl::ClearOverrideText(actions::ActionId action_id) {}

void PageActionControllerImpl::OverrideAccessibleName(
    actions::ActionId action_id,
    const std::u16string& override_accessible_name) {}

void PageActionControllerImpl::ClearOverrideAccessibleName(
    actions::ActionId action_id) {}

void PageActionControllerImpl::OverrideImage(
    actions::ActionId action_id,
    const ui::ImageModel& override_image) {}

void PageActionControllerImpl::OverrideImage(
    actions::ActionId action_id,
    const ui::ImageModel& override_image,
    PageActionColorSource color_source) {}

void PageActionControllerImpl::ClearOverrideImage(actions::ActionId action_id) {}

void PageActionControllerImpl::OverrideTooltip(
    actions::ActionId action_id,
    const std::u16string& override_tooltip) {}

void PageActionControllerImpl::ClearOverrideTooltip(
    actions::ActionId action_id) {}

void PageActionControllerImpl::SetAnchoredMessageText(
    actions::ActionId action_id,
    const std::u16string& anchored_message_text) {}

void PageActionControllerImpl::SetAnchoredMessageIcon(
    actions::ActionId action_id,
    const ui::ImageModel& icon) {}

void PageActionControllerImpl::ClearAnchoredMessageIcon(
    actions::ActionId action_id) {}

void PageActionControllerImpl::ShouldShowAnchoredMessageCloseIcon(
    actions::ActionId action_id,
    bool show) {}

void PageActionControllerImpl::AddObserver(
    actions::ActionId action_id,
    base::ScopedObservation<PageActionModelInterface, PageActionModelObserver>&
        observation) {}

base::CallbackListSubscription
PageActionControllerImpl::CreateActionItemSubscription(
    actions::ActionItem* action_item) {
  return {};
}

void PageActionControllerImpl::SetShouldHidePageActions(
    bool should_hide_page_actions) {}

void PageActionControllerImpl::OnActionsChanged() {}

void PageActionControllerImpl::PinnedActionsModelChanged() {}

PageActionModelInterface& PageActionControllerImpl::FindPageActionModel(
    actions::ActionId action_id) const {
  NOTREACHED();
}

std::unique_ptr<PageActionModelInterface> PageActionControllerImpl::CreateModel(
    actions::ActionId action_id,
    bool is_ephemeral) {
  return {};
}

std::unique_ptr<PageActionPerActionMetricsRecorderInterface>
PageActionControllerImpl::CreatePerActionMetricsRecorder(
    tabs::TabInterface& tab_interface,
    const PageActionProperties& properties,
    PageActionModelInterface& model,
    VisibleEphemeralPageActionsCountCallback
        visible_ephemeral_page_actions_count_callback) {
  return {};
}

std::unique_ptr<PageActionPageMetricsRecorderInterface>
PageActionControllerImpl::CreatePageMetricsRecorder(
    tabs::TabInterface& tab_interface,
    VisibleEphemeralPageActionsCountCallback
        visible_ephemeral_page_actions_count_callback) {
  return {};
}

base::RepeatingCallback<void(PageActionTrigger)>
PageActionControllerImpl::GetClickCallback(base::PassKey<PageActionView>,
                                           actions::ActionId action_id) {
  return {};
}

void PageActionControllerImpl::RecordClickMetric(
    actions::ActionId action_id,
    PageActionTrigger trigger_source) {}

base::RepeatingClosure
PageActionControllerImpl::GetAnchoredMessageCloseCallback(
    base::PassKey<PageActionView>,
    actions::ActionId action_id) {
  return {};
}

int PageActionControllerImpl::GetVisibleEphemeralPageActionsCount() const {
  return {};
}

base::CallbackListSubscription
PageActionControllerImpl::RegisterOnWillDestroyCallback(
    base::OnceCallback<void(PageActionController&)> callback) {
  return {};
}

void PageActionControllerImpl::RegisterCallbacks(
    base::PassKey<PageActionView>,
    actions::ActionId action_id,
    PageActionView* page_action_view) {}

void PageActionControllerImpl::OnIsChipShowingChanged(
    actions::ActionId action_id,
    bool is_chip_showing) {}

std::ostream& operator<<(std::ostream& os, const SuggestionChipConfig& config) {
  NOTREACHED();
}

}  // namespace page_actions

