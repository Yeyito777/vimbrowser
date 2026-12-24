// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/views/view_utils.h"

#include <string>

#include "base/command_line.h"
#include "base/debug/stack_trace.h"
#include "base/logging.h"
#include "base/strings/strcat.h"
#include "ui/views/view.h"
#include "ui/views/views_switches.h"

DEFINE_EXPORTED_UI_CLASS_PROPERTY_TYPE(VIEWS_EXPORT, base::debug::StackTrace*)

namespace views {

DEFINE_OWNED_UI_CLASS_PROPERTY_KEY(base::debug::StackTrace, kViewStackTraceKey)

namespace {

std::string GetViewTreeAsString(View* view) {
  if (!view->parent()) {
    return std::string(view->GetClassName());
  }
  return base::StrCat(
      {GetViewTreeAsString(view->parent()), " -> ", view->GetClassName()});
}

}  // namespace

std::string GetViewDebugInfo(View* view) {
  std::string debug_string =
      base::StrCat({"\nView: ", view->GetClassName(), "\nHierarchy:\n    ",
                    GetViewTreeAsString(view), "\nView created here:\n"});

  static bool has_stack_trace =
      base::CommandLine::ForCurrentProcess()->HasSwitch(
          switches::kViewStackTraces);
  if (has_stack_trace) {
    debug_string += view->GetProperty(kViewStackTraceKey)->ToString();
  } else {
    debug_string +=
        base::StrCat({"  Run with --", switches::kViewStackTraces,
                      " to get a stack trace for when this View was created."});
  }

  return debug_string;
}

}  // namespace views
