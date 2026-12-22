/*
    Copyright (C) 2000 Harri Porten (porten@kde.org)
    Copyright (C) 2000 Daniel Molkentin (molkentin@kde.org)
    Copyright (C) 2000 Stefan Schimanski (schimmi@kde.org)
    Copyright (C) 2003, 2004, 2005, 2006, 2007 Apple Inc. All Rights Reserved.
    Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)

    This library is free software; you can redistribute it and/or
    modify it under the terms of the GNU Library General Public
    License as published by the Free Software Foundation; either
    version 2 of the License, or (at your option) any later version.

    This library is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
    Library General Public License for more details.

    You should have received a copy of the GNU Library General Public License
    along with this library; see the file COPYING.LIB.  If not, write to
    the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
    Boston, MA 02110-1301, USA.
*/

#include "third_party/blink/renderer/core/page/pdf_viewer.h"

#include "third_party/blink/renderer/core/exported/web_view_impl.h"
#include "third_party/blink/renderer/core/frame/local_frame.h"
#include "third_party/blink/renderer/core/loader/frame_loader.h"
#include "third_party/blink/renderer/core/page/chrome_client.h"
#include "third_party/blink/renderer/core/page/page.h"

namespace blink {

bool IsPdfViewerEnabled(LocalFrame* frame) {
  if (!frame || !frame->GetPage() || !frame->Loader().AllowPlugins()) {
    return false;
  }
  auto* view = frame->GetPage()->GetChromeClient().GetWebView();
  return view && view->GetWebPreferences().pdf_viewer_enabled;
}

bool SupportsPdfMimeType(LocalFrame* frame, const String& mime_type) {
  if (mime_type == "application/x-google-chrome-pdf") {
    // PDFium still checks its process, remote parent and browser stream.
    return frame && frame->GetPage() && frame->Loader().AllowPlugins();
  }
  return mime_type == "application/pdf" && IsPdfViewerEnabled(frame);
}

}  // namespace blink
