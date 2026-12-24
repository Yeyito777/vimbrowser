// Copyright (c) 2012 The Chromium Embedded Framework Authors. All rights
// reserved. Use of this source code is governed by a BSD-style license that
// can be found in the LICENSE file.

#include "cef/libcef/common/command_line_impl.h"

#include "base/files/file_path.h"
#include "base/logging.h"
#include "base/strings/string_util.h"

CefCommandLineImpl::CefCommandLineImpl(base::CommandLine* value,
                                       bool will_delete,
                                       bool read_only)
    : CefValueBase<CefCommandLine, base::CommandLine>(
          value,
          nullptr,
          will_delete ? kOwnerWillDelete : kOwnerNoDelete,
          read_only,
          nullptr) {}

CefCommandLineImpl::CefCommandLineImpl(const base::CommandLine& value)
    : CefCommandLineImpl(const_cast<base::CommandLine*>(&value),
                         /*will_delete=*/false,
                         /*read_only=*/true) {}

bool CefCommandLineImpl::HasSwitch(const CefString& name) {
  CEF_VALUE_VERIFY_RETURN(false, false);
  return const_value().HasSwitch(base::ToLowerASCII(name.ToString()));
}

CefString CefCommandLineImpl::GetSwitchValue(const CefString& name) {
  CEF_VALUE_VERIFY_RETURN(false, CefString());
  return const_value().GetSwitchValueNative(
      base::ToLowerASCII(name.ToString()));
}

void CefCommandLineImpl::AppendSwitch(const CefString& name) {
  CEF_VALUE_VERIFY_RETURN_VOID(true);
  mutable_value()->AppendSwitch(name.ToString());
}

void CefCommandLineImpl::AppendSwitchWithValue(const CefString& name,
                                               const CefString& value) {
  CEF_VALUE_VERIFY_RETURN_VOID(true);
  mutable_value()->AppendSwitchNative(name.ToString(), value.ToString());
}

void CefCommandLineImpl::RemoveSwitch(const CefString& name) {
  CEF_VALUE_VERIFY_RETURN_VOID(true);
  mutable_value()->RemoveSwitch(base::ToLowerASCII(name.ToString()));
}

// CefCommandLine implementation.

// static
CefRefPtr<CefCommandLine> CefCommandLine::GetGlobalCommandLine() {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
  // Uses a singleton reference object.
  static CefRefPtr<CefCommandLineImpl> commandLinePtr;
#pragma clang diagnostic pop
  if (!commandLinePtr.get()) {
    base::CommandLine* command_line = base::CommandLine::ForCurrentProcess();
    if (command_line) {
      commandLinePtr = new CefCommandLineImpl(command_line, false, true);
    }
  }
  return commandLinePtr.get();
}
