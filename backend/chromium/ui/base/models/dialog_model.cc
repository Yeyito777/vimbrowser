// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/base/models/dialog_model.h"

#include <utility>

#include "base/check.h"

namespace ui {

DialogModelLabel::TextReplacement::TextReplacement(std::u16string text)
    : text_(std::move(text)) {}
DialogModelLabel::TextReplacement::TextReplacement(const TextReplacement&) =
    default;
DialogModelLabel::TextReplacement::~TextReplacement() = default;

DialogModelLabel::DialogModelLabel(std::u16string fixed_string)
    : message_id_(-1), string_(std::move(fixed_string)) {}
DialogModelLabel::DialogModelLabel(int message_id,
                                   std::vector<TextReplacement> replacements)
    : message_id_(message_id), replacements_(std::move(replacements)) {
  CHECK(!replacements_.empty());
}
DialogModelLabel::DialogModelLabel(const DialogModelLabel&) = default;
DialogModelLabel::~DialogModelLabel() = default;

// static
DialogModelLabel DialogModelLabel::CreateWithReplacement(
    int message_id,
    TextReplacement replacement) {
  return CreateWithReplacements(message_id, {std::move(replacement)});
}

// static
DialogModelLabel DialogModelLabel::CreateWithReplacements(
    int message_id,
    std::vector<TextReplacement> replacements) {
  return DialogModelLabel(message_id, std::move(replacements));
}

// static
DialogModelLabel::TextReplacement DialogModelLabel::CreateEmphasizedText(
    std::u16string text) {
  return TextReplacement(std::move(text));
}

DialogModel::Button::Params::Params() = default;
DialogModel::Button::Params::~Params() = default;

DialogModel::Button::Params& DialogModel::Button::Params::SetId(
    ElementIdentifier id) {
  CHECK(id);
  id_ = id;
  return *this;
}

DialogModel::Button::Params& DialogModel::Button::Params::SetLabel(
    std::u16string label) {
  label_ = std::move(label);
  return *this;
}

DialogModel::Button::Button(base::OnceClosure callback, const Params& params)
    : id_(params.id_), label_(params.label_), callback_(std::move(callback)) {
  CHECK(callback_);
}

DialogModel::Button::~Button() = default;

base::OnceClosure DialogModel::Button::TakeCallback() {
  return std::move(callback_);
}

DialogModel::Builder::Builder()
    : model_(std::make_unique<DialogModel>(base::PassKey<Builder>())) {}

DialogModel::Builder::~Builder() {
  CHECK(!model_) << "Model should've been built.";
}

std::unique_ptr<DialogModel> DialogModel::Builder::Build() {
  CHECK(model_);
  return std::move(model_);
}

DialogModel::Builder& DialogModel::Builder::SetTitle(std::u16string title) {
  model_->title_ = std::move(title);
  return *this;
}

DialogModel::Builder& DialogModel::Builder::AddParagraph(
    const DialogModelLabel& label) {
  model_->paragraphs_.push_back(label);
  return *this;
}

DialogModel::Builder& DialogModel::Builder::AddOkButton(
    base::OnceClosure callback,
    const Button::Params& params) {
  CHECK(!model_->ok_button_);
  model_->ok_button_.emplace(std::move(callback), params);
  return *this;
}

DialogModel::Builder& DialogModel::Builder::AddCancelButton(
    base::OnceClosure callback,
    const Button::Params& params) {
  CHECK(!model_->cancel_button_);
  model_->cancel_button_.emplace(std::move(callback), params);
  return *this;
}

DialogModel::Builder& DialogModel::Builder::SetCloseActionCallback(
    base::OnceClosure callback) {
  model_->close_action_callback_ = std::move(callback);
  return *this;
}

DialogModel::Builder& DialogModel::Builder::SetInitiallyFocusedField(
    ElementIdentifier id) {
  CHECK(id);
  CHECK(!model_->initially_focused_field_);
  CHECK((model_->ok_button_ && model_->ok_button_->id() == id) ||
        (model_->cancel_button_ && model_->cancel_button_->id() == id));
  model_->initially_focused_field_ = id;
  return *this;
}

DialogModel::DialogModel(base::PassKey<Builder>) {}

DialogModel::~DialogModel() = default;

base::OnceClosure DialogModel::TakeCloseActionCallback() {
  return std::move(close_action_callback_);
}

}  // namespace ui
