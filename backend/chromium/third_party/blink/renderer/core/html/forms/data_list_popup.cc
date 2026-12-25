// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "third_party/blink/renderer/core/html/forms/data_list_popup.h"

#include <algorithm>

#include "base/auto_reset.h"
#include "third_party/blink/public/common/input/web_keyboard_event.h"
#include "third_party/blink/public/platform/task_type.h"
#include "third_party/blink/renderer/core/accessibility/ax_object_cache.h"
#include "third_party/blink/renderer/core/css/properties/computed_style_utils.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/events/event.h"
#include "third_party/blink/renderer/core/editing/ime/input_method_controller.h"
#include "third_party/blink/renderer/core/event_type_names.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/frame/local_frame_view.h"
#include "third_party/blink/renderer/core/frame/web_frame_widget_impl.h"
#include "third_party/blink/renderer/core/frame/web_local_frame_impl.h"
#include "third_party/blink/renderer/core/html/forms/chooser_resource_loader.h"
#include "third_party/blink/renderer/core/html/forms/html_data_list_element.h"
#include "third_party/blink/renderer/core/html/forms/html_input_element.h"
#include "third_party/blink/renderer/core/html/forms/html_option_element.h"
#include "third_party/blink/renderer/core/html/forms/internal_popup_menu.h"
#include "third_party/blink/renderer/core/html/parser/html_parser_idioms.h"
#include "third_party/blink/renderer/core/page/chrome_client.h"
#include "third_party/blink/renderer/core/page/page_popup.h"
#include "third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h"
#include "third_party/blink/renderer/core/scroll/scrollable_area.h"
#include "third_party/blink/renderer/platform/json/json_values.h"
#include "third_party/blink/renderer/platform/text/platform_locale.h"
#include "third_party/blink/renderer/platform/wtf/functional.h"
#include "third_party/blink/renderer/platform/wtf/text/strcat.h"
#include "third_party/blink/renderer/platform/wtf/text/string_to_number.h"
#include "ui/events/keycodes/keyboard_codes.h"

namespace blink {

namespace {

// The same limits as Chrome's suggestion popup.
constexpr wtf_size_t kMaxItems = 512;
constexpr unsigned kMaxTextLength = 1024;

// A page can add options one by one.
constexpr base::TimeDelta kOptionsChangedDelay = base::Milliseconds(20);

bool CanSuggest(const HTMLInputElement& input) {
  return input.isConnected() && !input.IsDisabledOrReadOnly() &&
         input.GetLayoutObject() && input.DataList() &&
         input.InnerEditorValue().length() <= kMaxTextLength;
}

bool CaretIsAtEnd(const HTMLInputElement& input) {
  const unsigned end = input.InnerEditorValue().length();
  return input.selectionStart() == end && input.selectionEnd() == end;
}

}  // namespace

DataListPopup::DataListPopup(ChromeClient& chrome_client)
    : chrome_client_(chrome_client) {}

void DataListPopup::Trace(Visitor* visitor) const {
  visitor->Trace(chrome_client_);
  visitor->Trace(owner_);
  visitor->Trace(edited_);
}

void DataListPopup::Open(HTMLInputElement& input) {
  if (CanSuggest(input)) {
    Refresh(input);
  }
}

bool DataListPopup::OpenFromKey(HTMLInputElement& input, bool is_down) {
  if (edited_ == &input) {
    // The list of what was just typed is due, and the key is meant for it.
    RefreshAfterEdit();
    if (IsOpen(input)) {
      Select(is_down ? 0 : static_cast<int>(items_.size()) - 1);
      return true;
    }
  }
  if (IsOpen(input) || !CanSuggest(input) || !CaretIsAtEnd(input)) {
    return false;
  }
  Refresh(input);
  return IsOpen(input);
}

void DataListPopup::FieldEdited(HTMLInputElement& input) {
  // Not for edits by script.
  LocalFrame* frame = input.GetDocument().GetFrame();
  if (!frame || (!LocalFrame::HasTransientUserActivation(frame) &&
                 !WebLocalFrameImpl::FromFrame(frame)
                      ->LocalRootFrameWidget()
                      ->IsPasting())) {
    Close(input);
    return;
  }
  // The caret moves only after this. The next key can overtake the task, so
  // whatever handles one calls RefreshAfterEdit() itself.
  edited_ = &input;
  input.GetDocument()
      .GetTaskRunner(TaskType::kInternalUserInteraction)
      ->PostTask(FROM_HERE, BindOnce(&DataListPopup::RefreshAfterEdit,
                                     WrapWeakPersistent(this)));
}

void DataListPopup::RefreshAfterEdit() {
  HTMLInputElement* input = edited_.Release();
  if (!input) {
    return;
  }
  if (input->IsFocused() && CanSuggest(*input) &&
      !input->InnerEditorValue().empty() && CaretIsAtEnd(*input)) {
    Refresh(*input);
  } else {
    Close(*input);
  }
}

void DataListPopup::OptionsChanged(HTMLInputElement& input) {
  if (owner_ != &input || refresh_pending_) {
    return;
  }
  refresh_pending_ = true;
  input.GetDocument()
      .GetTaskRunner(TaskType::kInternalUserInteraction)
      ->PostDelayedTask(FROM_HERE,
                        BindOnce(&DataListPopup::RefreshOptions,
                                 WrapWeakPersistent(this)),
                        kOptionsChangedDelay);
}

void DataListPopup::RefreshOptions() {
  refresh_pending_ = false;
  if (!owner_) {
    return;
  }
  if (CanSuggest(*owner_)) {
    // An entry stays selected when only the others change.
    const String selected = selected_ < 0 ? String() : items_[selected_].value;
    Refresh(*owner_);
    for (wtf_size_t i = 0; !selected.IsNull() && i < items_.size(); ++i) {
      if (popup_ && items_[i].value == selected) {
        Select(i);
        break;
      }
    }
  } else {
    EndSession();
  }
}

void DataListPopup::Refresh(HTMLInputElement& input) {
  Vector<Item> items;
  for (const auto& option : input.FilteredDataListOptions()) {
    if (items.size() == kMaxItems) {
      break;
    }
    const String value = option->value();
    const String label = option->label();
    items.push_back(Item{value.Left(kMaxTextLength),
                         label == value ? String()
                                        : label.Left(kMaxTextLength)});
  }

  if (owner_ != &input) {
    EndSession();
    owner_ = &input;
  }
  if (items.empty()) {
    items_.clear();
    ClosePopup();
    return;
  }
  if (popup_ && items == items_) {
    Select(-1);
    return;
  }
  items_ = std::move(items);
  selected_ = -1;

  if (!popup_) {
    // The popup's document is written now and needs the field's final place.
    input.GetDocument().UpdateStyleAndLayout(DocumentUpdateReason::kPagePopup);
    if (!input.GetLayoutObject() ||
        input.VisibleBoundsInLocalRoot().IsEmpty()) {
      EndSession();
      return;
    }
    chrome_client_->NotifyPopupOpeningObservers();
    scroll_position_ =
        input.GetDocument().View()->LayoutViewport()->ScrollPosition();
    popup_ = chrome_client_->OpenPagePopup(this);
    return;
  }

  auto message = std::make_unique<JSONObject>();
  AddItems(*message);
  popup_->PostMessageToPopup(message->ToJSONString());
}

void DataListPopup::AddItems(JSONObject& message) const {
  auto items = std::make_unique<JSONArray>();
  for (const Item& item : items_) {
    auto entry = std::make_unique<JSONObject>();
    entry->SetString("value", item.value);
    if (!item.label.empty()) {
      entry->SetString("label", item.label);
    }
    items->PushObject(std::move(entry));
  }
  message.SetArray("items", std::move(items));
  message.SetInteger("selected", selected_);

  const gfx::Rect anchor = AnchorRectInScreen();
  auto rect = std::make_unique<JSONObject>();
  rect->SetInteger("x", anchor.x());
  rect->SetInteger("y", anchor.y());
  rect->SetInteger("width", anchor.width());
  rect->SetInteger("height", anchor.height());
  message.SetObject("anchorRectInScreen", std::move(rect));
}

gfx::Rect DataListPopup::AnchorRectInScreen() const {
  return chrome_client_->LocalRootToScreenDIPs(
      owner_->VisibleBoundsInLocalRoot(), owner_->GetDocument().View());
}

void DataListPopup::WriteDocument(SegmentedBuffer& data) {
  const ComputedStyle& style = owner_->ComputedStyleRef();
  const FontDescription& font = style.GetFont()->GetFontDescription();
  const float scale = chrome_client_->WindowToViewportScalar(
      owner_->GetDocument().GetFrame(), 1.f);

  // The page's own colours are left out: they are often made for a background
  // that is not part of the field.
  AddString(StrCat({"<!DOCTYPE html><head><meta charset='UTF-8'>"
                    "<meta name='color-scheme' content='only ",
                    style.DarkColorScheme() ? "dark" : "light",
                    "'><style>\n"}),
            data);
  data.Append(ChooserResourceLoader::GetPickerCommonStyleSheet());
  data.Append(ChooserResourceLoader::GetDataListPickerStyleSheet());
  AddString("</style></head><body><div id=main role=listbox></div><script>\n",
            data);
  data.Append(ChooserResourceLoader::GetPickerCommonJS());
  data.Append(ChooserResourceLoader::GetDataListPickerJS());

  JSONObject arguments;
  AddItems(arguments);
  arguments.SetInteger("zoomFactor", 1);
  arguments.SetDouble("scaleFactor", scale);
  arguments.SetBoolean("isRTL", !style.IsLeftToRightDirection());
  arguments.SetDouble("fontSize", font.ComputedPixelSize());
  arguments.SetString(
      "fontFamily",
      ComputedStyleUtils::ValueForFontFamily(font.Family())->CssText());
  // Strings in JSON have their < and > escaped.
  AddString(StrCat({"initialize(", arguments.ToJSONString(),
                    ");\n</script></body>\n"}),
            data);
}

CSSFontSelector* DataListPopup::CreateCSSFontSelector(
    Document& popup_document) {
  return InternalPopupMenu::CreateFontSelector(popup_document,
                                               owner_->GetDocument());
}

bool DataListPopup::HandleOwnerKeyDown(const WebKeyboardEvent& event) {
  if (!popup_ || event.windows_key_code == ui::VKEY_PROCESSKEY) {
    return false;
  }
  LocalFrame* frame = owner_->GetDocument().GetFrame();
  if (!owner_->IsFocused() || !frame ||
      frame->GetInputMethodController().HasComposition()) {
    return false;
  }

  const int modifiers = event.GetModifiers();
  if (modifiers & (WebInputEvent::kControlKey | WebInputEvent::kMetaKey)) {
    return false;
  }
  RefreshAfterEdit();
  if (!popup_) {
    return false;
  }
  const bool alt = modifiers & WebInputEvent::kAltKey;
  const bool shift = modifiers & WebInputEvent::kShiftKey;
  const int last = static_cast<int>(items_.size()) - 1;
  switch (event.windows_key_code) {
    case ui::VKEY_DOWN:
      Select(selected_ >= last ? 0 : selected_ + 1);
      return true;
    case ui::VKEY_UP:
      Select(selected_ <= 0 ? last : selected_ - 1);
      return true;
    case ui::VKEY_PRIOR:
      Select(0);
      return true;
    case ui::VKEY_NEXT:
      Select(last);
      return true;
    case ui::VKEY_RETURN:
      if (selected_ < 0 || alt || shift) {
        return false;
      }
      Accept(selected_);
      return true;
    case ui::VKEY_TAB:
      // The key still moves the focus.
      if (selected_ >= 0 && !alt) {
        Accept(selected_);
      }
      return false;
    default:
      return false;
  }
}

void DataListPopup::Select(int index) {
  if (index == selected_) {
    return;
  }
  selected_ = index;
  JSONObject message;
  message.SetInteger("selected", selected_);
  popup_->PostMessageToPopup(message.ToJSONString());
}

void DataListPopup::Accept(wtf_size_t index) {
  HTMLInputElement* input = owner_;
  String value = items_[index].value;
  edited_ = nullptr;
  EndSession();
  if (input->IsDisabledOrReadOnly() || !input->isConnected()) {
    return;
  }

  // An address replaces the last one of a list, not its leading space.
  if (input->Multiple() &&
      input->FormControlType() == mojom::blink::FormControlType::kInputEmail) {
    const String text = input->InnerEditorValue();
    const auto comma = text.rfind(',');
    wtf_size_t start = comma == String::npos ? 0 : comma + 1;
    while (start < text.length() && IsHTMLSpace(text[start])) {
      ++start;
    }
    value = StrCat({text.Left(start), value});
  }
  if (const int max_length = input->maxLength(); max_length >= 0) {
    value = value.Left(max_length);
  }

  // Pages listen for these; the events are the ones Chrome sends.
  const bool was_focused = input->IsFocused();
  if (!was_focused) {
    static_cast<Element*>(input)->DispatchFocusEvent(
        nullptr, mojom::blink::FocusType::kForward);
  }
  input->DispatchEvent(*Event::CreateBubble(event_type_names::kKeydown));
  input->SetValue(value, TextFieldEventBehavior::kDispatchInputAndChangeEvent,
                  TextControlSetValueSelection::kSetSelectionToEnd);
  input->DispatchEvent(*Event::CreateBubble(event_type_names::kKeyup));
  if (!was_focused) {
    static_cast<Element*>(input)->DispatchBlurEvent(
        nullptr, mojom::blink::FocusType::kForward);
  }
}

void DataListPopup::Close(HTMLInputElement& input) {
  if (owner_ == &input) {
    EndSession();
  }
}

// Leaves the session open.
void DataListPopup::ClosePopup() {
  if (popup_) {
    base::AutoReset<bool> keep(&keep_session_, true);
    chrome_client_->ClosePagePopup(popup_);
  }
}

void DataListPopup::EndSession() {
  if (popup_) {
    chrome_client_->ClosePagePopup(popup_);
  }
  owner_ = nullptr;
  items_.clear();
  selected_ = -1;
}

// The popup can also be closed from outside.
void DataListPopup::DidClosePopup() {
  popup_ = nullptr;
  selected_ = -1;
  if (!keep_session_) {
    owner_ = nullptr;
    items_.clear();
  }
}

void DataListPopup::Update(bool force_update) {
  LocalFrameView* view = owner_->GetDocument().View();
  if (!view || !owner_->GetLayoutObject() ||
      view->LayoutViewport()->ScrollPosition() != scroll_position_ ||
      owner_->VisibleBoundsInLocalRoot().IsEmpty()) {
    EndSession();
    return;
  }
  if (force_update) {
    auto message = std::make_unique<JSONObject>();
    AddItems(*message);
    popup_->PostMessageToPopup(message->ToJSONString());
  }
}

void DataListPopup::SetValueAndClosePopup(int, const String& index, bool) {
  const int item = StringToIntStrict(index).value_or(-1);
  if (item >= 0 && static_cast<wtf_size_t>(item) < items_.size()) {
    Accept(item);
  }
}

// The pointer is over another entry, or over none.
void DataListPopup::SetValue(const String& index) {
  const int item = StringToIntStrict(index).value_or(-1);
  if (item < static_cast<int>(items_.size())) {
    Select(std::max(item, -1));
  }
}

void DataListPopup::CancelPopup() {
  edited_ = nullptr;
  EndSession();
}

Element& DataListPopup::OwnerElement() {
  return *owner_;
}

ChromeClient& DataListPopup::GetChromeClient() {
  return *chrome_client_;
}

Locale& DataListPopup::GetLocale() {
  return Locale::DefaultLocale();
}

bool DataListPopup::IsOpen(const HTMLInputElement& input) const {
  return popup_ && owner_ == &input;
}

AXObject* DataListPopup::RootAXObject(HTMLInputElement& input) const {
  return IsOpen(input) ? popup_->RootAXObject(&input) : nullptr;
}

}  // namespace blink
