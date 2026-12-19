// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PLUGINS_PDF_PLACEHOLDER_HOST_H_
#define CHROME_BROWSER_PLUGINS_PDF_PLACEHOLDER_HOST_H_

#include "chrome/common/plugin.mojom.h"
#include "content/public/browser/document_user_data.h"
#include "mojo/public/cpp/bindings/associated_receiver_set.h"

// Created on demand for the download button shown in place of a disabled PDF.
// This is an ordinary document's download request, separate from the viewer API.
class PdfPlaceholderHost final
    : public content::DocumentUserData<PdfPlaceholderHost>,
      public chrome::mojom::PdfPlaceholderHost {
 public:
  static void Bind(
      content::RenderFrameHost* frame,
      mojo::PendingAssociatedReceiver<chrome::mojom::PdfPlaceholderHost> receiver);

  ~PdfPlaceholderHost() override;

 private:
  friend class content::DocumentUserData<PdfPlaceholderHost>;
  explicit PdfPlaceholderHost(content::RenderFrameHost* frame);

  void OpenPDF(const GURL& url) override;

  mojo::AssociatedReceiverSet<chrome::mojom::PdfPlaceholderHost> receivers_;

  DOCUMENT_USER_DATA_KEY_DECL();
};

#endif  // CHROME_BROWSER_PLUGINS_PDF_PLACEHOLDER_HOST_H_
