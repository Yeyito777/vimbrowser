// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/ui/views/extensions/extension_post_install_dialog_view_utils.h"

#include "build/build_config.h"
#include "extensions/common/extension.h"
#include "ui/base/models/dialog_model.h"

namespace extensions {

#if !BUILDFLAG(IS_CHROMEOS) && !BUILDFLAG(IS_ANDROID)
void MaybeAddSigninPromoFootnoteView(
    Profile* profile,
    content::WebContents* web_contents,
    const extensions::Extension& extension,
    ui::DialogModel::Builder& dialog_model_builder) {
  // vimbrowser: no Chrome sign-in, so no sign-in promo footnote.
}
#endif  // !BUILDFLAG(IS_CHROMEOS) && !BUILDFLAG(IS_ANDROID)

}  // namespace extensions
