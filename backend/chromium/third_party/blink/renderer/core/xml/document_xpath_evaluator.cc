/*
 * Copyright (C) 2013 Google, Inc.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
 * PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
 * OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "third_party/blink/renderer/core/xml/document_xpath_evaluator.h"

#include "third_party/blink/renderer/core/xml/xpath_evaluator.h"

namespace blink {

XPathExpression* DocumentXPathEvaluator::createExpression(
    Document&,
    const String& expression,
    V8XPathNSResolver* resolver,
    ExceptionState& exception_state) {
  return XPathEvaluator::createExpression(expression, resolver, exception_state);
}

Node* DocumentXPathEvaluator::createNSResolver(Document&,
                                               Node* node_resolver) {
  return XPathEvaluator::createNSResolver(node_resolver);
}

XPathResult* DocumentXPathEvaluator::evaluate(Document&,
                                              const String& expression,
                                              Node* context_node,
                                              V8XPathNSResolver* resolver,
                                              uint16_t type,
                                              const ScriptValue& result,
                                              ExceptionState& exception_state) {
  return XPathEvaluator::evaluate(expression, context_node, resolver, type,
                                  result, exception_state);
}

}  // namespace blink
