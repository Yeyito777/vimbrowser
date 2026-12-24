// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_CSS_PARSER_CSS_PARSER_LOCAL_CONTEXT_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_CSS_PARSER_CSS_PARSER_LOCAL_CONTEXT_H_

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/core/css/css_property_name.h"
#include "third_party/blink/renderer/core/css/css_property_names.h"
#include "third_party/blink/renderer/core/css_value_keywords.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_vector.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"
#include "third_party/blink/renderer/platform/wtf/text/string_builder.h"

namespace blink {

// A wrapper class containing all local context when parsing a property.

class CORE_EXPORT CSSParserLocalContext {
  STACK_ALLOCATED();

 public:
  static CSSParserLocalContext CreateWithoutPropertyForCSSOM() {
    return CSSParserLocalContext();
  }

  // Sometimes we just check if the value matches specified type or syntax, but
  // we don't compute the value, for instance in attr() type(), hence we don't
  // actually need property name there.
  static CSSParserLocalContext CreateWithoutPropertyForSyntaxParsing() {
    return CSSParserLocalContext();
  }

  // Should only be used for testing.
  static CSSParserLocalContext CreateWithoutPropertyForTest() {
    return CSSParserLocalContext();
  }

  // For at-rules and their descriptors.
  static CSSParserLocalContext CreateWithoutPropertyForAtRules() {
    return CSSParserLocalContext();
  }

  // This is used for view-transition pseudo selectors, like
  // ::view-transition-new(),
  // https://drafts.csswg.org/css-view-transitions/#selectordef-view-transition
  static CSSParserLocalContext CreateWithoutPropertyForSelectors() {
    return CSSParserLocalContext();
  }

  // This constructor is used for canvas context.
  static CSSParserLocalContext CreateWithoutPropertyForCanvas() {
    return CSSParserLocalContext();
  }

  // TODO(crbug.com/40068516): We use this constructor to create a local
  // context for all css_parsing_utils::Consume* calls from inspector classes.
  static CSSParserLocalContext CreateWithoutPropertyForInspector() {
    return CSSParserLocalContext();
  }

  // For standard CSS properties, need to pass CSSPropertyName with unresolved
  // property id.
  explicit CSSParserLocalContext(CSSPropertyName property_name,
                                 CSSPropertyID current_shorthand)
      : current_shorthand_(current_shorthand),
        unresolved_property_name_(property_name) {}

  void SetCurrentShorthand(CSSPropertyID current_shorthand) {
    current_shorthand_ = current_shorthand;
  }

  void SetUnresolvedProperty(CSSPropertyName property_name) {
    unresolved_property_name_ = property_name;
  }

  bool UseAliasParsing() const {
    if (!unresolved_property_name_) {
      return false;
    }
    if (unresolved_property_name_->IsCustomProperty()) {
      return false;
    }
    return IsPropertyAlias(unresolved_property_name_->Id());
  }

  CSSPropertyID CurrentShorthand() const { return current_shorthand_; }

  std::optional<CSSPropertyName> UnresolvedPropertyName() const {
    return unresolved_property_name_;
  }

 private:
  CSSParserLocalContext() = default;

  CSSPropertyID current_shorthand_ = CSSPropertyID::kInvalid;
  // The property name used as context for value resolution. This should ideally
  // be a longhand property. However, shorthands with custom expansion logic
  // (e.g., background-position) that avoid generic helpers like
  // ConsumeShorthandGreedilyViaLonghands may leave this as a shorthand ID.
  std::optional<CSSPropertyName> unresolved_property_name_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_CSS_PARSER_CSS_PARSER_LOCAL_CONTEXT_H_
