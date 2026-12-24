// Copyright 2020 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Original code copyright 2014 Foxit Software Inc. http://www.foxitsoftware.com

#include "fpdfsdk/cpdfsdk_renderpage.h"

#include <memory>
#include <utility>

#include "core/fpdfapi/page/cpdf_pageimagecache.h"
#include "core/fpdfapi/render/cpdf_pagerendercontext.h"
#include "core/fpdfapi/render/cpdf_progressiverenderer.h"
#include "core/fpdfapi/render/cpdf_renderoptions.h"
#include "core/fpdfdoc/cpdf_annotlist.h"
#include "core/fxge/cfx_renderdevice.h"
#include "fpdfsdk/cpdfsdk_helpers.h"
#include "fpdfsdk/cpdfsdk_pauseadapter.h"

namespace {

void RenderPageImpl(CPDF_PageRenderContext* context,
                    CPDF_Page* pPage,
                    const CFX_Matrix& matrix,
                    const FX_RECT& clipping_rect,
                    int flags,
                    bool need_to_restore,
                    CPDFSDK_PauseAdapter* pause) {
  if (!context->options_) {
    context->options_ = std::make_unique<CPDF_RenderOptions>();
  }

  context->options_->GetOptions().bClearType = !!(flags & FPDF_LCD_TEXT);
  context->options_->SetOCContext(
      pdfium::MakeRetain<CPDF_OCContext>(pPage->GetDocument()));

  context->device_->SaveState();
  context->device_->SetBaseClip(clipping_rect);
  context->device_->SetClip_Rect(clipping_rect);
  context->context_ = std::make_unique<CPDF_RenderContext>(
      pPage->GetDocument(), pPage->GetMutablePageResources(),
      pPage->GetPageImageCache());

  context->context_->AppendLayer(pPage, matrix);

  if (flags & FPDF_ANNOT) {
    auto pOwnedList = std::make_unique<CPDF_AnnotList>(pPage);
    CPDF_AnnotList* pList = pOwnedList.get();
    context->annots_ = std::move(pOwnedList);
    pList->DisplayAnnots(context->context_.get(), matrix);
  }

  context->renderer_ = std::make_unique<CPDF_ProgressiveRenderer>(
      context->context_.get(), context->device_.get(), context->options_.get());
  context->renderer_->Start(pause);
  if (need_to_restore) {
    context->device_->RestoreState(false);
  }
}

}  // namespace

void CPDFSDK_RenderPageWithContext(CPDF_PageRenderContext* context,
                                   CPDF_Page* pPage,
                                   int start_x,
                                   int start_y,
                                   int size_x,
                                   int size_y,
                                   int rotate,
                                   int flags,
                                   bool need_to_restore,
                                   CPDFSDK_PauseAdapter* pause) {
  const FX_RECT rect(start_x, start_y, start_x + size_x, start_y + size_y);
  RenderPageImpl(context, pPage, pPage->GetDisplayMatrixForRect(rect, rotate),
                 rect, flags, need_to_restore, pause);
}
