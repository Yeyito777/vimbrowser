// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/plugins/pdf_viewer_policy.h"

#include "base/strings/string_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_selections.h"
#include "chrome/common/pref_names.h"
#include "components/pdf/common/constants.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_thread.h"
#include "url/gurl.h"

namespace pdf {

bool ShouldHandlePdf(content::BrowserContext* context) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!context || context->ShutdownStarted()) {
    return false;
  }
  Profile* profile = Profile::FromBrowserContext(context);
  if (AreKeyedServicesDisabledForProfileByDefault(profile) ||
      profile->GetPrefs()->GetBoolean(prefs::kPluginsAlwaysOpenPdfExternally)) {
    return false;
  }
  Profile* original = profile->GetOriginalProfile();
  return original == profile ||
         !original->GetPrefs()->GetBoolean(prefs::kPluginsAlwaysOpenPdfExternally);
}

bool CanHandleResponse(content::BrowserContext* context,
                       const GURL& url,
                       const std::string& mime_type) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (mime_type == kInternalPluginMimeType) {
    // Classification alone does not create a plugin. PDFium still requires
    // an isolated process, a remote viewer parent and a browser-owned stream.
    return context && !context->ShutdownStarted();
  }
  // A suffix can supply a missing type, never override an explicit one.
  if (mime_type.empty() ? !base::EndsWith(url.path(), ".pdf",
                                          base::CompareCase::INSENSITIVE_ASCII)
                        : mime_type != kPDFMimeType) {
    return false;
  }
  return ShouldHandlePdf(context);
}

}  // namespace pdf
