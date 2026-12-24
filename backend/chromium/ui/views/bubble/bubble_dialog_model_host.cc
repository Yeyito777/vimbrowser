// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/views/bubble/bubble_dialog_model_host.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/mojom/ui_base_types.mojom-shared.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/range/range.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/controls/styled_label.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/layout/layout_provider.h"
#include "ui/views/style/typography.h"
#include "ui/views/view_class_properties.h"

namespace views {
namespace {

// Extra margin to be added to contents view when it's inside a scroll view.
constexpr int kScrollViewVerticalMargin = 2;

std::unique_ptr<View> CreateViewForLabel(const ui::DialogModelLabel& label) {
  if (label.replacements().empty()) {
    auto text_label = std::make_unique<Label>(
        label.string(), style::CONTEXT_DIALOG_BODY_TEXT, style::STYLE_PRIMARY);
    text_label->SetMultiLine(true);
    text_label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    return text_label;
  }

  std::vector<std::u16string> replacements;
  for (const auto& replacement : label.replacements()) {
    replacements.push_back(replacement.text());
  }
  std::vector<size_t> offsets;
  const std::u16string text =
      l10n_util::GetStringFUTF16(label.message_id(), replacements, &offsets);

  auto styled_label = std::make_unique<StyledLabel>();
  styled_label->SetText(text);
  styled_label->SetDefaultTextStyle(style::STYLE_PRIMARY);

  DCHECK_EQ(replacements.size(), offsets.size());
  for (size_t i = 0; i < replacements.size(); ++i) {
    StyledLabel::RangeStyleInfo style_info;
    style_info.text_style = style::STYLE_EMPHASIZED;
    styled_label->AddStyleRange(
        gfx::Range(offsets[i], offsets[i] + replacements[i].length()),
        style_info);
  }
  return styled_label;
}

}  // namespace

BubbleDialogModelHost::BubbleDialogModelHost(
    std::unique_ptr<ui::DialogModel> model)
    : BubbleDialogDelegate(nullptr,
                           BubbleBorder::Arrow::NONE,
                           BubbleBorder::DIALOG_SHADOW,
                           /*autosize=*/true) {
  SetOwnedByWidget(OwnedByWidgetPassKey());
  SetModalType(ui::mojom::ModalType::kChild);
  SetTitle(model->title());
  SetShowCloseButton(false);

  int buttons = static_cast<int>(ui::mojom::DialogButton::kNone);
  const auto add_button = [&](ui::mojom::DialogButton type,
                              const ui::DialogModel::Button& button) {
    buttons |= static_cast<int>(type);
    SetButtonLabel(type, button.label());
    if (model->initially_focused_field() &&
        model->initially_focused_field() == button.id()) {
      initially_focused_button_ = type;
    }
  };
  if (auto* ok_button = model->ok_button()) {
    add_button(ui::mojom::DialogButton::kOk, *ok_button);
    SetAcceptCallback(ok_button->TakeCallback());
  }
  if (auto* cancel_button = model->cancel_button()) {
    add_button(ui::mojom::DialogButton::kCancel, *cancel_button);
    SetCancelCallback(cancel_button->TakeCallback());
  }
  SetButtons(buttons);
  SetCloseCallback(model->TakeCloseActionCallback());

  const LayoutProvider* const layout_provider = LayoutProvider::Get();
  set_fixed_width(layout_provider->GetDistanceMetric(
      DISTANCE_MODAL_DIALOG_PREFERRED_WIDTH));

  // Between-child spacing is set on each paragraph with kMarginsKey. Without a
  // title the first one gets the title's margin instead.
  gfx::Insets paragraph_insets =
      layout_provider->GetInsetsMetric(InsetsMetric::INSETS_DIALOG);
  paragraph_insets.set_top(
      model->title().empty()
          ? layout_provider->GetInsetsMetric(InsetsMetric::INSETS_DIALOG_TITLE)
                .top()
          : 0);
  paragraph_insets.set_bottom(0);

  auto contents = std::make_unique<BoxLayoutView>();
  contents->SetOrientation(BoxLayout::Orientation::kVertical);
  // The dialog's margins are outside the scroll view, which would clip the
  // edges of the text. Move part of them inside.
  contents->SetInsideBorderInsets(
      gfx::Insets::VH(kScrollViewVerticalMargin, 0));
  for (const ui::DialogModelLabel& label : model->paragraphs()) {
    contents->AddChildView(CreateViewForLabel(label))
        ->SetProperty(kMarginsKey, paragraph_insets);
    paragraph_insets.set_top(layout_provider->GetDistanceMetric(
        DISTANCE_UNRELATED_CONTROL_VERTICAL));
  }

  auto scroll_view = std::make_unique<ScrollView>();
  scroll_view->ClipHeightTo(
      0, layout_provider->GetDistanceMetric(
             DISTANCE_MODAL_DIALOG_SCROLLABLE_AREA_MAX_HEIGHT));
  scroll_view->SetHorizontalScrollBarMode(ScrollView::ScrollBarMode::kDisabled);
  scroll_view->SetContents(std::move(contents));
  SetContentsView(std::move(scroll_view));

  const auto outer_margin = [&](DistanceMetric metric) {
    return std::max(0, layout_provider->GetDistanceMetric(metric) -
                           kScrollViewVerticalMargin);
  };
  set_margins(gfx::Insets::TLBR(
      outer_margin(DISTANCE_DIALOG_CONTENT_MARGIN_TOP_TEXT), 0,
      outer_margin(DISTANCE_DIALOG_CONTENT_MARGIN_BOTTOM_TEXT), 0));
}

BubbleDialogModelHost::~BubbleDialogModelHost() = default;

View* BubbleDialogModelHost::GetInitiallyFocusedView() {
  switch (initially_focused_button_) {
    case ui::mojom::DialogButton::kOk:
      return GetOkButton();
    case ui::mojom::DialogButton::kCancel:
      return GetCancelButton();
    case ui::mojom::DialogButton::kNone:
      return BubbleDialogDelegate::GetInitiallyFocusedView();
  }
}

}  // namespace views
