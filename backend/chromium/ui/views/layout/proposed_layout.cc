// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/views/layout/proposed_layout.h"

#include <algorithm>
#include <map>
#include <sstream>
#include <string>

#include "base/strings/strcat.h"
#include "ui/gfx/animation/tween.h"
#include "ui/views/view.h"

namespace views {

bool ChildLayout::operator==(const ChildLayout& other) const {
  // Note: if the view is not visible, the bounds do not matter as they will not
  // be set.
  return child_view == other.child_view && visible == other.visible &&
         (!visible || bounds == other.bounds);
}

ChildLayout* ProposedLayout::GetLayoutFor(const View* child_view) {
  // Defer to the const implementation and then cast back.
  return const_cast<ChildLayout*>(
      const_cast<const ProposedLayout*>(this)->GetLayoutFor(child_view));
}

const ChildLayout* ProposedLayout::GetLayoutFor(const View* child_view) const {
  const auto found = std::ranges::find_if(
      child_layouts, [child_view](const auto& child_layout) {
        return child_view == child_layout.child_view;
      });
  return found == child_layouts.end() ? nullptr : &*found;
}

std::string ChildLayout::ToString() const {
  return base::StrCat({"{", child_view->GetClassName(),
                       (visible ? " visible " : " not visible "),
                       bounds.ToString(), " / ", available_size.ToString(),
                       "}"});
}

ProposedLayout::ProposedLayout() = default;
ProposedLayout::ProposedLayout(const ProposedLayout& other) = default;
ProposedLayout::ProposedLayout(ProposedLayout&& other) = default;
ProposedLayout::ProposedLayout(
    const gfx::Size& size,
    const std::initializer_list<ChildLayout>& children)
    : host_size(size), child_layouts(children) {}
ProposedLayout::~ProposedLayout() = default;
ProposedLayout& ProposedLayout::operator=(const ProposedLayout& other) =
    default;
ProposedLayout& ProposedLayout::operator=(ProposedLayout&& other) = default;

std::string ProposedLayout::ToString() const {
  std::ostringstream oss;
  oss << "{" << host_size.ToString() << " {";
  bool first = true;
  for (const auto& child_layout : child_layouts) {
    if (first) {
      first = false;
    } else {
      oss << ", ";
    }
    oss << child_layout.ToString();
  }
  oss << "}}";
  return oss.str();
}

}  // namespace views
