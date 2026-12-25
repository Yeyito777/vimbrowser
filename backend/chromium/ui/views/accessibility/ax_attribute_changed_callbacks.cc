// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/views/accessibility/ax_attribute_changed_callbacks.h"

#include <utility>

#include "base/memory/ptr_util.h"
#include "ui/accessibility/ax_enums.mojom.h"

namespace ui {

AXAttributeChangedCallbacks::AXAttributeChangedCallbacks() = default;

AXAttributeChangedCallbacks::~AXAttributeChangedCallbacks() = default;

void AXAttributeChangedCallbacks::NotifyRoleChanged(ax::mojom::Role role) {
  on_role_changed_callbacks_.Notify(role);
}

void AXAttributeChangedCallbacks::NotifyStringAttributeChanged(
    ax::mojom::StringAttribute attribute,
    const std::optional<std::string>& value) {
  if (on_string_attribute_changed_callbacks_map_) {
    auto it = on_string_attribute_changed_callbacks_map_->find(attribute);

    if (it != on_string_attribute_changed_callbacks_map_->end()) {
      it->second->Notify(attribute, value);
    }
  }
}

void AXAttributeChangedCallbacks::NotifyIntAttributeChanged(
    ax::mojom::IntAttribute attribute,
    std::optional<int> value) {
  if (on_int_attribute_changed_callbacks_map_) {
    auto it = on_int_attribute_changed_callbacks_map_->find(attribute);

    if (it != on_int_attribute_changed_callbacks_map_->end()) {
      it->second->Notify(attribute, value);
    }
  }
}

void AXAttributeChangedCallbacks::NotifyBoolAttributeChanged(
    ax::mojom::BoolAttribute attribute,
    std::optional<bool> value) {
  if (on_bool_attribute_changed_callbacks_map_) {
    auto it = on_bool_attribute_changed_callbacks_map_->find(attribute);

    if (it != on_bool_attribute_changed_callbacks_map_->end()) {
      it->second->Notify(attribute, value);
    }
  }
}

void AXAttributeChangedCallbacks::NotifyStateChanged(ax::mojom::State state,
                                                     bool value) {
  if (on_state_changed_callbacks_map_) {
    auto it = on_state_changed_callbacks_map_->find(state);

    if (it != on_state_changed_callbacks_map_->end()) {
      it->second->Notify(state, value);
    }
  }
}

void AXAttributeChangedCallbacks::NotifyIntListAttributeChanged(
    ax::mojom::IntListAttribute attribute,
    const std::optional<std::vector<int>>& value) {
  if (on_int_list_attribute_changed_callbacks_map_) {
    auto it = on_int_list_attribute_changed_callbacks_map_->find(attribute);

    if (it != on_int_list_attribute_changed_callbacks_map_->end()) {
      it->second->Notify(attribute, value);
    }
  }
}

}  // namespace ui
