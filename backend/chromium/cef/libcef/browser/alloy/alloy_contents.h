// Copyright 2024 The Chromium Embedded Framework Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CEF_LIBCEF_BROWSER_ALLOY_ALLOY_CONTENTS_H_
#define CEF_LIBCEF_BROWSER_ALLOY_ALLOY_CONTENTS_H_
#pragma once

namespace content {
class WebContents;
}  // namespace content

namespace cef {

// Returns true if |contents| is owned by an Alloy style CefBrowserHost.
bool IsAlloyContents(content::WebContents* contents);

}  // namespace cef

#endif  // CEF_LIBCEF_BROWSER_ALLOY_ALLOY_CONTENTS_H_
