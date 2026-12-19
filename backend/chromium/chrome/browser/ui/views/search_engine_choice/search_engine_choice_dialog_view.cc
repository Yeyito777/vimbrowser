// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/search_engine_choice/search_engine_choice_dialog_view.h"

#include <algorithm>

#include "chrome/browser/ui/search_engine_choice/search_engine_choice_tab_helper.h"
#include "ui/base/metadata/metadata_impl_macros.h"

// vimbrowser: gutted (anonymous-namespace helpers dropped).

// static
void SearchEngineChoiceDialog::Show(
    Browser& browser,
    std::optional<gfx::Size> boundary_dimensions_for_test,
    std::optional<double> zoom_factor_for_test) {}

bool CanWindowHeightFitSearchEngineChoiceDialog(Browser& browser) {
  return {};
}

// vimbrowser: gutted (SearchEngineChoiceDialogView::SearchEngineChoiceDialogView is never constructed).

SearchEngineChoiceDialogView::~SearchEngineChoiceDialogView() {
  NOTREACHED();
}

void SearchEngineChoiceDialogView::Initialize() {}

void SearchEngineChoiceDialogView::ShowNativeView() {}

base::OnceClosure SearchEngineChoiceDialogView::GetCloseViewClosure() {
  return {};
}

void SearchEngineChoiceDialogView::CloseView() {}

BEGIN_METADATA(SearchEngineChoiceDialogView)
END_METADATA

