// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef UI_GL_SCOPED_BINDERS_H_
#define UI_GL_SCOPED_BINDERS_H_

#include <array>

#include "base/memory/raw_ptr.h"
#include "ui/gl/gl_export.h"

namespace gl {
class GL_EXPORT ScopedFramebufferBinder {
 public:
  explicit ScopedFramebufferBinder(unsigned int fbo);

  ScopedFramebufferBinder(const ScopedFramebufferBinder&) = delete;
  ScopedFramebufferBinder& operator=(const ScopedFramebufferBinder&) = delete;

  ~ScopedFramebufferBinder();

 private:
  int old_fbo_;
};

class GL_EXPORT ScopedTextureBinder {
 public:
  ScopedTextureBinder(unsigned int target, unsigned int id);

  ScopedTextureBinder(const ScopedTextureBinder&) = delete;
  ScopedTextureBinder& operator=(const ScopedTextureBinder&) = delete;

  ~ScopedTextureBinder();

 private:
  int target_;
  int old_id_;
};

class GL_EXPORT ScopedVertexAttribArray {
 public:
  ScopedVertexAttribArray(unsigned int index,
                          int size,
                          unsigned int type,
                          char normalized,
                          int stride,
                          const void* pointer);

  ScopedVertexAttribArray(const ScopedVertexAttribArray&) = delete;
  ScopedVertexAttribArray& operator=(const ScopedVertexAttribArray&) = delete;

  ~ScopedVertexAttribArray();

 private:
  int buffer_;
  int enabled_;
  int index_;
  int size_;
  int type_;
  int normalized_;
  int stride_;
  raw_ptr<void> pointer_;
};

class GL_EXPORT ScopedBufferBinder {
 public:
  ScopedBufferBinder(unsigned int target, unsigned int index);

  ScopedBufferBinder(const ScopedBufferBinder&) = delete;
  ScopedBufferBinder& operator=(const ScopedBufferBinder&) = delete;

  ~ScopedBufferBinder();

 private:
  int target_;
  int old_id_;
};

class GL_EXPORT ScopedVertexAttribPointer {
 public:
  ScopedVertexAttribPointer(unsigned index,
                            int size,
                            unsigned type,
                            char normalized,
                            int stride,
                            const void* pointer);

  ScopedVertexAttribPointer(const ScopedVertexAttribPointer&) = delete;
  ScopedVertexAttribPointer& operator=(const ScopedVertexAttribPointer&) =
      delete;

  ~ScopedVertexAttribPointer();
};

class GL_EXPORT ScopedColorMask {
 public:
  ScopedColorMask(char red, char green, char blue, char alpha);

  ScopedColorMask(const ScopedColorMask&) = delete;
  ScopedColorMask& operator=(const ScopedColorMask&) = delete;

  ~ScopedColorMask();

 private:
  std::array<unsigned char, 4> colors_ = {};
};

class GL_EXPORT ScopedCapability {
 public:
  ScopedCapability(unsigned capability, unsigned char enabled);

  ScopedCapability(const ScopedCapability&) = delete;
  ScopedCapability& operator=(const ScopedCapability&) = delete;

  ~ScopedCapability();

 private:
  unsigned capability_;
  unsigned char enabled_;
};

}  // namespace gl

#endif  // UI_GL_SCOPED_BINDERS_H_
