// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "gpu/command_buffer/service/context_state.h"

#include <algorithm>

#include "gpu/command_buffer/service/feature_info.h"
#include "ui/gl/gl_bindings.h"

namespace gpu {
namespace gles2 {

ContextState::ContextState(FeatureInfo* feature_info)
    : feature_info_(feature_info) {
  Initialize();
}

ContextState::~ContextState() = default;

void ContextState::DoLineWidth(GLfloat width) const {
  api()->glLineWidthFn(std::clamp(width, 0.0f, 1.0f));
}

void ContextState::RestoreBufferBindings() const {
  api()->glBindBufferFn(GL_ARRAY_BUFFER, 0);
  if (feature_info_->IsES3Capable()) {
    api()->glBindBufferFn(GL_COPY_READ_BUFFER, 0);
    api()->glBindBufferFn(GL_COPY_WRITE_BUFFER, 0);
    api()->glBindBufferFn(GL_PIXEL_PACK_BUFFER, 0);
    UpdatePackParameters();
    api()->glBindBufferFn(GL_PIXEL_UNPACK_BUFFER, 0);
    UpdateUnpackParameters();
    api()->glBindBufferFn(GL_TRANSFORM_FEEDBACK_BUFFER, 0);
    api()->glBindBufferFn(GL_UNIFORM_BUFFER, 0);
  }
}

void ContextState::RestoreProgramBindings() const {
  api()->glUseProgramFn(0);
}

void ContextState::RestoreGlobalState(const ContextState* prev_state) const {
  InitCapabilities(prev_state);
  InitState(prev_state);
}

void ContextState::RestoreState(const ContextState* prev_state) {
  // GrContext is not aware of sampler objects and skia will not restore them,
  // so we need to reset them to ground state.
  // TODO(penghuang): Remove it when GrContext is created for ES 3.0.
  if (!prev_state && feature_info_->IsES3Capable()) {
    for (size_t i = 0; i < num_sampler_units_; ++i) {
      api()->glBindSamplerFn(i, 0);
    }
  }
  RestoreBufferBindings();
  RestoreProgramBindings();
  if (feature_info_->IsES3Capable()) {
    api()->glBindTransformFeedbackFn(GL_TRANSFORM_FEEDBACK, 0);
  }
  RestoreGlobalState(prev_state);
}

void ContextState::EnableDisable(GLenum pname, bool enable) const {
  if (pname == GL_PRIMITIVE_RESTART_FIXED_INDEX &&
      feature_info_->feature_flags().emulate_primitive_restart_fixed_index) {
    return;
  }
  if (enable) {
    api()->glEnableFn(pname);
  } else {
    api()->glDisableFn(pname);
  }
}

void ContextState::UpdatePackParameters() const {
  if (!feature_info_->IsES3Capable())
    return;
  api()->glPixelStoreiFn(GL_PACK_ROW_LENGTH, 0);
}

void ContextState::UpdateUnpackParameters() const {
  if (!feature_info_->IsES3Capable())
    return;
  api()->glPixelStoreiFn(GL_UNPACK_ROW_LENGTH, 0);
  api()->glPixelStoreiFn(GL_UNPACK_IMAGE_HEIGHT, 0);
}

void ContextState::UpdateWindowRectangles() const {
  if (!feature_info_->feature_flags().ext_window_rectangles) {
    return;
  }
  // Window rectangles must not take effect on the backbuffer.
  api()->glWindowRectanglesEXTFn(GL_EXCLUSIVE_EXT, 0, nullptr);
}

void ContextState::InitStateManual(const ContextState*) const {
  // Here we always reset the states whether it's different from previous ones.
  // We have very limited states here; also, once we switch to MANGLE, MANGLE
  // will opmitize this.
  UpdatePackParameters();
  UpdateUnpackParameters();
  UpdateWindowRectangles();
}

// Include the auto-generated part of this file. We split this because it means
// we can easily edit the non-auto generated parts right here in this file
// instead of having to edit some template or the code generator.
#include "gpu/command_buffer/service/context_state_impl_autogen.h"

}  // namespace gles2
}  // namespace gpu
