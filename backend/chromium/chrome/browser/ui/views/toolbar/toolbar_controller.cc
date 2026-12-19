// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/toolbar/toolbar_controller.h"

#include <optional>
#include <ranges>
#include <string_view>
#include <variant>
#include <vector>

#include "base/containers/adapters.h"
#include "base/metrics/user_metrics.h"
#include "base/metrics/user_metrics_action.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/browser_actions.h"
#include "chrome/browser/ui/browser_element_identifiers.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/side_panel/side_panel_action_callback.h"
#include "chrome/browser/ui/side_panel/side_panel_enums.h"
#include "chrome/browser/ui/toolbar/pinned_toolbar/pinned_toolbar_actions_model.h"
#include "chrome/browser/ui/toolbar_controller_util.h"
#include "chrome/browser/ui/views/contextual_tasks/contextual_tasks_button.h"
#include "chrome/browser/ui/views/toolbar/overflow_button.h"
#include "chrome/browser/ui/views/toolbar/pinned_toolbar_button_status_indicator.h"
#include "chrome/browser/ui/views/toolbar/toolbar_button.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/grit/generated_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"
#include "ui/actions/actions.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/controls/menu/menu_item_view.h"
#include "ui/views/controls/menu/menu_model_adapter.h"
#include "ui/views/controls/menu/submenu_view.h"
#include "ui/views/interaction/element_tracker_views.h"
#include "ui/views/layout/flex_layout.h"
#include "ui/views/layout/flex_layout_types.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_utils.h"

// vimbrowser: gutted (anonymous-namespace helpers dropped).

// vimbrowser: gutted (PopOutState is never constructed).
ToolbarController::PopOutState::~PopOutState() {
  NOTREACHED();
}

// vimbrowser: gutted (ToolbarController::PopOutHandler::PopOutHandler is never constructed).

ToolbarController::PopOutHandler::~PopOutHandler() {
  NOTREACHED();
}

void ToolbarController::PopOutHandler::OnElementShown(
    ui::TrackedElement* element) {}

void ToolbarController::PopOutHandler::OnElementHidden(
    ui::TrackedElement* element) {}

ToolbarController::ElementIdInfo::ElementIdInfo(
    ui::ElementIdentifier overflow_identifier,
    int menu_text_id,
    raw_ptr<const gfx::VectorIcon> menu_icon,
    ui::ElementIdentifier activate_identifier,
    std::optional<ui::ElementIdentifier> observed_identifier)
    : overflow_identifier(overflow_identifier),
      menu_text_id(menu_text_id),
      menu_icon(menu_icon),
      activate_identifier(activate_identifier),
      observed_identifier(observed_identifier) {}

ToolbarController::ResponsiveElementInfo::ResponsiveElementInfo(
    std::variant<ElementIdInfo, actions::ActionId> overflow_id,
    bool is_section_end)
    : overflow_id(overflow_id), is_section_end(is_section_end) {}

ToolbarController::ResponsiveElementInfo::ResponsiveElementInfo(
    const ResponsiveElementInfo& info) = default;
ToolbarController::ResponsiveElementInfo::~ResponsiveElementInfo() {
  NOTREACHED();
}

// vimbrowser: gutted (ToolbarController::ToolbarController is never constructed).

ToolbarController::~ToolbarController() {
  NOTREACHED();
}

std::vector<ToolbarController::ResponsiveElementInfo>
ToolbarController::GetDefaultResponsiveElements(Browser* browser) {
  return {};
}

std::vector<ui::ElementIdentifier>
ToolbarController::GetDefaultOverflowOrder() {
  return {};
}

// Every activate identifier should have an action name in order to emit
// metrics. Please update action names in actions.xml to match this map.
std::string ToolbarController::GetActionNameFromElementIdentifier(
    std::variant<ui::ElementIdentifier, actions::ActionId> identifier) {
  return {};
}

bool ToolbarController::PopOut(ui::ElementIdentifier identifier) {
  return {};
}

bool ToolbarController::EndPopOut(ui::ElementIdentifier identifier) {
  return {};
}

bool ToolbarController::ShouldShowOverflowButton(gfx::Size available_size) {
  return {};
}

bool ToolbarController::InOverflowMode() const {
  return {};
}

std::u16string ToolbarController::GetMenuText(
    const ResponsiveElementInfo& element_info) const {
  return {};
}

std::optional<ui::ImageModel> ToolbarController::GetMenuIcon(
    const ResponsiveElementInfo& element_info) const {
  return {};
}

views::View* ToolbarController::FindToolbarElementWithId(
    views::View* view,
    ui::ElementIdentifier id) {
  return {};
}

std::vector<const ToolbarController::ResponsiveElementInfo*>
ToolbarController::GetOverflowedElements() {
  return {};
}

bool ToolbarController::IsOverflowed(
    const ResponsiveElementInfo& element,
    const views::ProposedLayout* proposed_layout) const {
  return {};
}

void ToolbarController::OnActionsChanged() {}

// This function returns responsive_elements_ but with some portions reordered.
// It rearranges any consecutive sequence of elements that have overflow_id
// of type ActionId.
// Elements with overflow_id of type ElementIdInfo are left in their original
// position. pinned_actions_delegate_->PinnedActionIds() determines the new
// order for the ActionId elements. ActionId elements that aren't in
// PinnedActionIds() are sorted to the front (i.e. placed closer to index 0).
std::vector<ToolbarController::ResponsiveElementInfo>
ToolbarController::GetResponsiveElementsWithOrderedActions() const {
  return {};
}

std::unique_ptr<ui::SimpleMenuModel>
ToolbarController::CreateOverflowMenuModel() {
  return {};
}

bool ToolbarController::IsCommandIdEnabled(int command_id) const {
  return {};
}

void ToolbarController::ExecuteCommand(int command_id, int event_flags) {}

void ToolbarController::ShowStatusIndicator() {}

void ToolbarController::ActionItemChanged(actions::ActionItem* action_item) {}

void ToolbarController::PopulateMenu(views::MenuItemView* parent) {}

void ToolbarController::ShowMenu() {}

bool ToolbarController::IsMenuRunning() const {
  return {};
}

void ToolbarController::CloseMenu() {}

