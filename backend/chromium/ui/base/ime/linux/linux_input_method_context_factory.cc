// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/base/ime/linux/linux_input_method_context_factory.h"

#include "build/build_config.h"
#include "ui/base/ime/linux/fake_input_method_context.h"

#if BUILDFLAG(IS_LINUX)
#include "ui/linux/linux_ui.h"
#include "ui/linux/linux_ui_delegate.h"
#endif

namespace ui {

std::unique_ptr<LinuxInputMethodContext> CreateLinuxInputMethodContext(
    LinuxInputMethodContextDelegate* delegate) {
#if BUILDFLAG(IS_LINUX)
  // Give the toolkit a chance to create the context.
  if (auto* linux_ui = LinuxUi::instance()) {
    if (auto context = linux_ui->CreateInputMethodContext(delegate))
      return context;
  }
#endif

  // Without a toolkit, use a fake context.
  return std::make_unique<FakeInputMethodContext>();
}

}  // namespace ui
