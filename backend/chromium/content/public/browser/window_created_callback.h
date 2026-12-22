// Copyright 2026 The vimbrowser Authors. All rights reserved.

#ifndef CONTENT_PUBLIC_BROWSER_WINDOW_CREATED_CALLBACK_H_
#define CONTENT_PUBLIC_BROWSER_WINDOW_CREATED_CALLBACK_H_

#include "base/functional/callback_forward.h"

namespace content {

class WebContents;

// Optional embedder handoff for a single synchronous window.open request.
// Called with the opener and its new contents before navigation. Rejection or
// early return destroys the callback and everything it owns.
using WindowCreatedCallback = base::OnceCallback<void(WebContents*, WebContents*)>;

}  // namespace content

#endif  // CONTENT_PUBLIC_BROWSER_WINDOW_CREATED_CALLBACK_H_
