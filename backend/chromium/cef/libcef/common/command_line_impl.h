// Copyright (c) 2012 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that
// can be found in the LICENSE file.

#ifndef CEF_LIBCEF_COMMON_COMMAND_LINE_IMPL_H_
#define CEF_LIBCEF_COMMON_COMMAND_LINE_IMPL_H_
#pragma once

#include "base/command_line.h"
#include "cef/include/cef_command_line.h"
#include "cef/libcef/common/value_base.h"

// CefCommandLine implementation
class CefCommandLineImpl
    : public CefValueBase<CefCommandLine, base::CommandLine> {
 public:
  // If |will_delete=false| make sure to call |std::ignore =
  // obj->Detach(nullptr);| to invalidate this object when the client should no
  // longer be accessing it.
  CefCommandLineImpl(base::CommandLine* value,
                     bool will_delete,
                     bool read_only);

  // Shortcut for |will_delete=false|, |read_only=true|.
  explicit CefCommandLineImpl(const base::CommandLine& value);

  CefCommandLineImpl(const CefCommandLineImpl&) = delete;
  CefCommandLineImpl& operator=(const CefCommandLineImpl&) = delete;

  bool HasSwitch(const CefString& name) override;
  CefString GetSwitchValue(const CefString& name) override;
  void AppendSwitch(const CefString& name) override;
  void AppendSwitchWithValue(const CefString& name,
                             const CefString& value) override;
  void RemoveSwitch(const CefString& name) override;

  // Must hold the controller lock while using this value.
  const base::CommandLine& command_line() { return const_value(); }
};

#endif  // CEF_LIBCEF_COMMON_COMMAND_LINE_IMPL_H_
