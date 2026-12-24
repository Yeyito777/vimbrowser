// Copyright 2016 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Original code copyright 2014 Foxit Software Inc. http://www.foxitsoftware.com

#ifndef CORE_FPDFAPI_PARSER_CPDF_LINEARIZED_HEADER_H_
#define CORE_FPDFAPI_PARSER_CPDF_LINEARIZED_HEADER_H_

class CPDF_SyntaxParser;

// Whether the file `parser` reads starts with a valid linearization dictionary.
bool HasLinearizedHeader(CPDF_SyntaxParser* parser);

#endif  // CORE_FPDFAPI_PARSER_CPDF_LINEARIZED_HEADER_H_
