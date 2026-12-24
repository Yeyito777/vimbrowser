// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/shared_highlighting/core/common/fragment_directives_constants.h"

namespace shared_highlighting {

const char kFragmentsUrlDelimiter[] = ":~:";
const int kFragmentsUrlDelimiterLength = strlen(kFragmentsUrlDelimiter);

const char kSelectorDirectiveParameterName[] = "selector(";
const int kSelectorDirectiveParameterNameLength =
    strlen(kSelectorDirectiveParameterName);

const char kSelectorDirectiveSuffix[] = ")";
const int kSelectorDirectiveSuffixLength = strlen(kSelectorDirectiveSuffix);

const char kSelectorDirectiveValuePrefix[] = "value=";
const int kSelectorDirectiveValuePrefixLength =
    strlen(kSelectorDirectiveValuePrefix);

const char kSelectorDirectiveTypePrefix[] = "type=";
const int kSelectorDirectiveTypePrefixLength =
    strlen(kSelectorDirectiveTypePrefix);

const char kTypeCssSelector[] = "CssSelector";

const char kFragmentPrefixKey[] = "prefix";
const char kFragmentTextStartKey[] = "textStart";
const char kFragmentTextEndKey[] = "textEnd";
const char kFragmentSuffixKey[] = "suffix";

// Light purple.
const int kFragmentTextBackgroundColorARGB = 0xFFE9D2FD;

}  // namespace shared_highlighting
