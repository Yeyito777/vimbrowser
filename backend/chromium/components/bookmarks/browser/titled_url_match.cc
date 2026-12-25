// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/bookmarks/browser/titled_url_match.h"

#include <string>

#include "base/check_op.h"

namespace bookmarks {

TitledUrlMatch::TitledUrlMatch() : node(nullptr), has_ancestor_match(false) {}

TitledUrlMatch::TitledUrlMatch(const TitledUrlMatch& other) = default;

TitledUrlMatch::~TitledUrlMatch() = default;

}  // namespace bookmarks
