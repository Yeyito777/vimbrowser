// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/side_panel/side_panel_entry_key.h"

#include <string>

#include "base/check.h"
#include "base/check_op.h"
#include "chrome/browser/ui/side_panel/side_panel_entry_id.h"

SidePanelEntryKey::SidePanelEntryKey(SidePanelEntryId id) : id_(id) {
  CHECK_NE(id_, SidePanelEntryId::kExtension);
}

SidePanelEntryKey::SidePanelEntryKey(const SidePanelEntryKey& other) = default;

SidePanelEntryKey::~SidePanelEntryKey() = default;

SidePanelEntryKey& SidePanelEntryKey::operator=(
    const SidePanelEntryKey& other) = default;

bool SidePanelEntryKey::operator==(const SidePanelEntryKey& other) const {
  return id_ == other.id_;
}

auto SidePanelEntryKey::operator<=>(const SidePanelEntryKey& other) const {
  return id_ <=> other.id_;
}

std::string SidePanelEntryKey::ToString() const {
  return SidePanelEntryIdToString(id_);
}
