// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/ozone/platform/x11/linux_ui_delegate_x11.h"

#include "base/functional/callback.h"
#include "base/strings/stringprintf.h"

namespace ui {

LinuxUiDelegateX11::LinuxUiDelegateX11() = default;

LinuxUiDelegateX11::~LinuxUiDelegateX11() = default;

LinuxUiBackend LinuxUiDelegateX11::GetBackend() const {
  return LinuxUiBackend::kX11;
}

void LinuxUiDelegateX11::ExportWindowHandle(
    gfx::AcceleratedWidget window_id,
    base::OnceCallback<void(std::string)> callback) {
  std::move(callback).Run(base::StringPrintf("x11:%#x", window_id));
}

}  // namespace ui
