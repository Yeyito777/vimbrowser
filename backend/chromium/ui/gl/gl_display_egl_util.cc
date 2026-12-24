// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "ui/gl/gl_display_egl_util.h"

namespace gl {

namespace {

GLDisplayEglUtil* g_instance = nullptr;

}  // namespace

// static
GLDisplayEglUtil* GLDisplayEglUtil::GetInstance() {
  return g_instance;
}

// static
void GLDisplayEglUtil::SetInstance(GLDisplayEglUtil* gl_display_util) {
  g_instance = gl_display_util;
}

}  // namespace gl
