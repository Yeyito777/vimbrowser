// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_BASE_MODELS_DIALOG_MODEL_H_
#define UI_BASE_MODELS_DIALOG_MODEL_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/component_export.h"
#include "base/functional/callback.h"
#include "base/types/pass_key.h"
#include "ui/base/interaction/element_identifier.h"

namespace ui {

// The text of a paragraph: a fixed string, or a message with emphasized
// replacements.
class COMPONENT_EXPORT(UI_BASE) DialogModelLabel {
 public:
  class COMPONENT_EXPORT(UI_BASE) TextReplacement {
   public:
    TextReplacement(const TextReplacement&);
    ~TextReplacement();

    const std::u16string& text() const { return text_; }

   private:
    friend class DialogModelLabel;

    explicit TextReplacement(std::u16string text);

    const std::u16string text_;
  };

  explicit DialogModelLabel(std::u16string fixed_string);
  DialogModelLabel(const DialogModelLabel&);
  DialogModelLabel& operator=(const DialogModelLabel&) = delete;
  ~DialogModelLabel();

  static DialogModelLabel CreateWithReplacement(int message_id,
                                                TextReplacement replacement);
  static DialogModelLabel CreateWithReplacements(
      int message_id,
      std::vector<TextReplacement> replacements);

  static TextReplacement CreateEmphasizedText(std::u16string text);

  // The fixed string. Labels with replacements() are built from message_id().
  const std::u16string& string() const { return string_; }

  int message_id() const { return message_id_; }
  const std::vector<TextReplacement>& replacements() const {
    return replacements_;
  }

 private:
  DialogModelLabel(int message_id, std::vector<TextReplacement> replacements);

  const int message_id_;
  const std::u16string string_;
  const std::vector<TextReplacement> replacements_;
};

// The contents of a tab-modal dialog: a title, paragraphs of text and OK and
// Cancel buttons. views::BubbleDialogModelHost displays it.
class COMPONENT_EXPORT(UI_BASE) DialogModel final {
 public:
  class COMPONENT_EXPORT(UI_BASE) Button final {
   public:
    class COMPONENT_EXPORT(UI_BASE) Params final {
     public:
      Params();
      Params(const Params&) = delete;
      Params& operator=(const Params&) = delete;
      ~Params();

      Params& SetId(ElementIdentifier id);

      // Without a label the button gets the default "OK" or "Cancel".
      Params& SetLabel(std::u16string label);

     private:
      friend class Button;

      ElementIdentifier id_;
      std::u16string label_;
    };

    Button(base::OnceClosure callback, const Params& params);
    Button(const Button&) = delete;
    Button& operator=(const Button&) = delete;
    ~Button();

    ElementIdentifier id() const { return id_; }
    const std::u16string& label() const { return label_; }
    base::OnceClosure TakeCallback();

   private:
    const ElementIdentifier id_;
    const std::u16string label_;
    base::OnceClosure callback_;
  };

  class COMPONENT_EXPORT(UI_BASE) Builder final {
   public:
    Builder();
    Builder(const Builder&) = delete;
    Builder& operator=(const Builder&) = delete;
    ~Builder();

    [[nodiscard]] std::unique_ptr<DialogModel> Build();

    Builder& SetTitle(std::u16string title);
    Builder& AddParagraph(const DialogModelLabel& label);

    // `callback` is called when the dialog is accepted or cancelled, before it
    // closes.
    Builder& AddOkButton(base::OnceClosure callback,
                         const Button::Params& params = Button::Params());
    Builder& AddCancelButton(base::OnceClosure callback,
                             const Button::Params& params = Button::Params());

    // Called when the dialog is closed without a button. Not called after
    // accept or cancel.
    Builder& SetCloseActionCallback(base::OnceClosure callback);

    // Sets which button is focused when the dialog opens. `id` is the id of a
    // button that has already been added.
    Builder& SetInitiallyFocusedField(ElementIdentifier id);

   private:
    std::unique_ptr<DialogModel> model_;
  };

  explicit DialogModel(base::PassKey<Builder>);
  DialogModel(const DialogModel&) = delete;
  DialogModel& operator=(const DialogModel&) = delete;
  ~DialogModel();

  const std::u16string& title() const { return title_; }
  const std::vector<DialogModelLabel>& paragraphs() const {
    return paragraphs_;
  }
  Button* ok_button() { return ok_button_ ? &*ok_button_ : nullptr; }
  Button* cancel_button() {
    return cancel_button_ ? &*cancel_button_ : nullptr;
  }
  ElementIdentifier initially_focused_field() const {
    return initially_focused_field_;
  }
  base::OnceClosure TakeCloseActionCallback();

 private:
  std::u16string title_;
  std::vector<DialogModelLabel> paragraphs_;
  std::optional<Button> ok_button_;
  std::optional<Button> cancel_button_;
  base::OnceClosure close_action_callback_;
  ElementIdentifier initially_focused_field_;
};

}  // namespace ui

#endif  // UI_BASE_MODELS_DIALOG_MODEL_H_
