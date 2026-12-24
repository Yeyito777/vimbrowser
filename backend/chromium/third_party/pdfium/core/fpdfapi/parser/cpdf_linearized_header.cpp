// Copyright 2016 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Original code copyright 2014 Foxit Software Inc. http://www.foxitsoftware.com

#include "core/fpdfapi/parser/cpdf_linearized_header.h"

#include <algorithm>
#include <limits>
#include <utility>

#include "core/fpdfapi/parser/cpdf_array.h"
#include "core/fpdfapi/parser/cpdf_dictionary.h"
#include "core/fpdfapi/parser/cpdf_number.h"
#include "core/fpdfapi/parser/cpdf_parser.h"
#include "core/fpdfapi/parser/cpdf_syntax_parser.h"
#include "core/fxcrt/check.h"
#include "core/fxcrt/fx_safe_types.h"
#include "core/fxcrt/ptr_util.h"

namespace {

constexpr FX_FILESIZE kLinearizedHeaderOffset = 9;
constexpr size_t kMaxInt = static_cast<size_t>(std::numeric_limits<int>::max());

template <class T>
bool IsValidNumericDictionaryValue(const CPDF_Dictionary* dict,
                                   ByteStringView key,
                                   T min_value,
                                   bool must_exist = true) {
  if (!dict->KeyExist(key)) {
    return !must_exist;
  }
  RetainPtr<const CPDF_Number> pNum = dict->GetNumberFor(key);
  if (!pNum || !pNum->IsInteger()) {
    return false;
  }
  const int raw_value = pNum->GetInteger();
  if (!pdfium::IsValueInRangeForNumericType<T>(raw_value)) {
    return false;
  }
  return static_cast<T>(raw_value) >= min_value;
}

}  // namespace

bool HasLinearizedHeader(CPDF_SyntaxParser* parser) {
  parser->SetPos(kLinearizedHeaderOffset);

  const auto dict = ToDictionary(
      parser->GetIndirectObject(nullptr, CPDF_SyntaxParser::ParseType::kLoose));

  if (!dict || !dict->KeyExist("Linearized") ||
      !IsValidNumericDictionaryValue<FX_FILESIZE>(dict.Get(), "L", 1) ||
      !IsValidNumericDictionaryValue<uint32_t>(dict.Get(), "P", 0, false) ||
      !IsValidNumericDictionaryValue<FX_FILESIZE>(dict.Get(), "T", 1) ||
      !IsValidNumericDictionaryValue<uint32_t>(dict.Get(), "N", 1) ||
      !IsValidNumericDictionaryValue<FX_FILESIZE>(dict.Get(), "E", 1) ||
      !IsValidNumericDictionaryValue<uint32_t>(dict.Get(), "O", 1)) {
    return false;
  }
  // Move parser to the start of the xref table for the documents first page.
  // (skpping endobj keyword)
  if (parser->GetNextWord().word != "endobj") {
    return false;
  }

  const FX_FILESIZE document_size = parser->GetDocumentSize();
  const uint32_t first_page_no = dict->GetIntegerFor("P");
  int hint_start = 0;
  RetainPtr<const CPDF_Array> hint_range = dict->GetArrayFor("H");
  if (hint_range && (hint_range->size() == 2 || hint_range->size() == 4)) {
    hint_start = hint_range->GetIntegerAt(0);
  }
  return dict->GetIntegerFor("L") == document_size &&
         first_page_no < kMaxInt &&
         first_page_no < static_cast<uint32_t>(dict->GetIntegerFor("N")) &&
         dict->GetIntegerFor("T") < document_size &&
         dict->GetIntegerFor("E") < document_size &&
         static_cast<uint32_t>(dict->GetIntegerFor("O")) <=
             CPDF_Parser::kMaxObjectNumber &&
         parser->GetPos() < document_size && hint_start < document_size;
}
