// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/base/ime/init/input_method_factory.h"

#include "base/command_line.h"
#include "base/memory/ptr_util.h"
#include "build/build_config.h"
#include "ui/base/ime/mock_input_method.h"
#include "ui/base/ui_base_features.h"
#include "ui/gfx/switches.h"

#if BUILDFLAG(IS_APPLE)
#include "ui/base/ime/mac/input_method_mac.h"
#elif BUILDFLAG(IS_OZONE)
#include "ui/ozone/public/ozone_platform.h"
#else
#include "ui/base/ime/input_method_minimal.h"
#endif

namespace ui {

std::unique_ptr<InputMethod> CreateInputMethod(
    ImeKeyEventDispatcher* ime_key_event_dispatcher,
    gfx::AcceleratedWidget widget) {
  if (base::CommandLine::ForCurrentProcess()->HasSwitch(switches::kHeadless))
    return base::WrapUnique(new MockInputMethod(ime_key_event_dispatcher));

#if BUILDFLAG(IS_APPLE)
  return std::make_unique<InputMethodMac>(ime_key_event_dispatcher);
#elif BUILDFLAG(IS_OZONE)
  return ui::OzonePlatform::GetInstance()->CreateInputMethod(
      ime_key_event_dispatcher, widget);
#else
  return std::make_unique<InputMethodMinimal>(ime_key_event_dispatcher);
#endif
}

}  // namespace ui
