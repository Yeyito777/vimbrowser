// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_GL_GL_HELPER_H_
#define UI_GL_GL_HELPER_H_

#include "ui/gl/gl_bindings.h"
#include "ui/gl/gl_export.h"

namespace gl {

class GL_EXPORT GLHelper {
 public:
  // Compiles a shader.
  // Does not check for errors, always returns shader.
  static GLuint CompileShader(GLenum type, const char* src);

  // Attaches 2 shaders and links them to a program.
  // Does not check for errors, always returns program.
  static GLuint LinkProgram(GLuint vertex_shader, GLuint fragment_shader);

  // Draws a quad to the currently bound frame buffer.
  static void DrawQuad(GLuint vertex_buffer);
};

}  // namespace gl

#endif  // UI_GL_GL_HELPER_H_
