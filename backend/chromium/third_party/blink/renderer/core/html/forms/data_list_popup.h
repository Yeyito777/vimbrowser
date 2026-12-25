// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_HTML_FORMS_DATA_LIST_POPUP_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_HTML_FORMS_DATA_LIST_POPUP_H_

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/core/page/page_popup_client.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/heap/member.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"

namespace blink {

class AXObject;
class HTMLInputElement;
class JSONObject;

// Suggestions of a text field's <datalist>. One object serves the whole page.
//
// The list is a passive PagePopup: the field keeps the focus and the keyboard,
// and WebFrameWidgetImpl offers its keys to HandleOwnerKeyDown() first. The
// selection lives here; the popup's document only displays it. Nothing about
// it is visible to the page until an entry is accepted.
class CORE_EXPORT DataListPopup final
    : public GarbageCollected<DataListPopup>,
      public PagePopupClient {
 public:
  explicit DataListPopup(ChromeClient&);
  void Trace(Visitor*) const;

  // A click, the arrow in the field, or showPicker().
  void Open(HTMLInputElement&);
  // Up or Down in a field without a list. Returns whether the list came up.
  bool OpenFromKey(HTMLInputElement&, bool is_down);
  // The user changed the text.
  void FieldEdited(HTMLInputElement&);
  void OptionsChanged(HTMLInputElement&);
  void Close(HTMLInputElement&);

  bool IsOpen(const HTMLInputElement&) const;
  AXObject* RootAXObject(HTMLInputElement&) const;

 private:
  struct Item {
    String value;
    String label;  // Empty when it only repeats the value.
    bool operator==(const Item&) const = default;
  };

  // Shows, updates or hides the list for what the field holds now.
  void Refresh(HTMLInputElement&);
  void RefreshAfterEdit();
  void RefreshOptions();
  void Select(int index);
  void Accept(wtf_size_t index);
  void ClosePopup();
  void EndSession();
  void AddItems(JSONObject&) const;
  gfx::Rect AnchorRectInScreen() const;

  // PagePopupClient functions:
  void WriteDocument(SegmentedBuffer&) override;
  CSSFontSelector* CreateCSSFontSelector(Document& popup_document) override;
  bool IsPassive() const override { return true; }
  bool HandleOwnerKeyDown(const WebKeyboardEvent&) override;
  void SetValueAndClosePopup(int, const String&, bool) override;
  void SetValue(const String&) override;
  void CancelPopup() override;
  Element& OwnerElement() override;
  ChromeClient& GetChromeClient() override;
  float ZoomFactor() override { return 1.0; }
  Locale& GetLocale() override;
  void DidClosePopup() override;
  void Update(bool force_update) override;

  Member<ChromeClient> chrome_client_;
  // Set from the moment the list was asked for until it is dismissed, even
  // while nothing matches and there is no popup.
  Member<HTMLInputElement> owner_;
  PagePopup* popup_ = nullptr;
  Vector<Item> items_;
  int selected_ = -1;
  gfx::PointF scroll_position_;
  // A field whose last edit the list does not show yet.
  Member<HTMLInputElement> edited_;
  bool refresh_pending_ = false;
  bool keep_session_ = false;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_HTML_FORMS_DATA_LIST_POPUP_H_
