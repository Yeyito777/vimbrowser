// Copyright 2016 The PDFium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Original code copyright 2014 Foxit Software Inc. http://www.foxitsoftware.com

#include "core/fxge/cfx_gemodule.h"

#include "core/fxcrt/check.h"
#include "core/fxge/cfx_folderfontinfo.h"
#include "core/fxge/cfx_fontmgr.h"

namespace {

CFX_GEModule* g_GEModule = nullptr;

}  // namespace

CFX_GEModule::CFX_GEModule()
    : platform_(PlatformIface::Create()),
      font_mgr_(std::make_unique<CFX_FontMgr>()) {}

CFX_GEModule::~CFX_GEModule() = default;

// static
void CFX_GEModule::Create() {
  DCHECK(!g_GEModule);
  g_GEModule = new CFX_GEModule();
  g_GEModule->platform_->Init();
#if BUILDFLAG(IS_APPLE)
  // Elsewhere the embedder calls FPDF_SetSystemFontInfo().
  g_GEModule->font_mgr_->GetBuiltinMapper()->SetSystemFontInfo(
      g_GEModule->platform_->CreateDefaultSystemFontInfo());
#endif
}

// static
void CFX_GEModule::Destroy() {
  DCHECK(g_GEModule);
  g_GEModule->platform_->Terminate();
  delete g_GEModule;
  g_GEModule = nullptr;
}

// static
CFX_GEModule* CFX_GEModule::Get() {
  DCHECK(g_GEModule);
  return g_GEModule;
}
