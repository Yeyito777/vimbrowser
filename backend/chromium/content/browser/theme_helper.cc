// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "content/browser/theme_helper.h"

#include "base/no_destructor.h"
#include "build/build_config.h"
#include "content/browser/renderer_host/render_process_host_impl.h"
#include "content/common/renderer.mojom.h"
#include "content/public/browser/browser_thread.h"

namespace content {

// static
ThemeHelper* ThemeHelper::GetInstance() {
  static base::NoDestructor<ThemeHelper> s_theme_helper;
  return s_theme_helper.get();
}

ThemeHelper::ThemeHelper() : theme_observation_(this) {
  theme_observation_.Observe(ui::NativeTheme::GetInstanceForWeb());
}

ThemeHelper::~ThemeHelper() {}

void ThemeHelper::SetVimbrowserShaderEnabled(bool enabled) {
  DCHECK_CURRENTLY_ON(BrowserThread::UI);
  if (vimbrowser_shader_enabled_ == enabled) {
    return;
  }
  vimbrowser_shader_enabled_ = enabled;
  ui::NativeTheme::set_element_shader_enabled(enabled);
  BroadcastSystemColorInfo();
}

void ThemeHelper::OnNativeThemeUpdated(ui::NativeTheme* observed_theme) {
  DCHECK(theme_observation_.IsObservingSource(observed_theme));
  BroadcastSystemColorInfo();
}

void ThemeHelper::BroadcastSystemColorInfo() {
  for (auto iter = RenderProcessHost::AllHostsIterator(); !iter.IsAtEnd();
       iter.Advance()) {
    if (iter.GetCurrentValue()->IsInitializedAndNotDead()) {
      SendSystemColorInfo(iter.GetCurrentValue()->GetRendererInterface());
    }
  }
}

void ThemeHelper::SendSystemColorInfo(mojom::Renderer* renderer) const {
  auto params = mojom::UpdateSystemColorInfoParams::New();
#if BUILDFLAG(IS_CHROMEOS) || BUILDFLAG(IS_WIN) || BUILDFLAG(IS_LINUX)
  params->accent_color = ui::NativeTheme::GetInstanceForWeb()->user_color();
#endif
  params->vimbrowser_shader_enabled = vimbrowser_shader_enabled_;
  renderer->UpdateSystemColorInfo(std::move(params));
}

}  // namespace content
