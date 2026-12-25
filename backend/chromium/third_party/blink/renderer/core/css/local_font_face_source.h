// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_CSS_LOCAL_FONT_FACE_SOURCE_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_CSS_LOCAL_FONT_FACE_SOURCE_H_

#include "third_party/blink/renderer/core/css/css_font_face_source.h"
#include "third_party/blink/renderer/platform/heap/member.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"
#include "third_party/blink/renderer/platform/wtf/text/atomic_string.h"

namespace blink {

class FontSelector;

// LocalFontFaceSource represents a src: local(<unique_name>) font face
// source. Lookups are performed immediately.
class LocalFontFaceSource final : public CSSFontFaceSource,
                                  public GarbageCollectedMixin {
 public:
  LocalFontFaceSource(FontSelector*, const String& font_name);
  ~LocalFontFaceSource() override;

  bool IsLocalNonBlocking() const override { return true; }
  bool IsLocalFontAvailable(const FontDescription&) const override;
  bool IsValid() const override;

  void Trace(Visitor* visitor) const override;

 private:
  const SimpleFontData* CreateFontData(
      const FontDescription&,
      const FontSelectionCapabilities&) override;

  class LocalFontHistograms {
    DISALLOW_NEW();

   public:
    LocalFontHistograms() : reported_(false) {}
    void Record(bool load_success);

   private:
    bool reported_;
  };

  Member<FontSelector> font_selector_;

  AtomicString font_name_;
  LocalFontHistograms histograms_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_CSS_LOCAL_FONT_FACE_SOURCE_H_
