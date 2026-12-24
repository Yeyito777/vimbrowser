// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_VIEWS_CASCADING_PROPERTY_H_
#define UI_VIEWS_CASCADING_PROPERTY_H_

#include "third_party/skia/include/core/SkColor.h"
#include "ui/views/views_export.h"

namespace views {

class View;

VIEWS_EXPORT SkColor GetCascadingBackgroundColor(View* view);

VIEWS_EXPORT SkColor GetCascadingAccentColor(View* view);

}  // namespace views

#endif  // UI_VIEWS_CASCADING_PROPERTY_H_
