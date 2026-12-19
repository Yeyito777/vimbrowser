// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/pdf/pdf_help_bubble_handler_factory.h"

#include <memory>
#include <utility>
#include <vector>

#include "base/features.h"
#include "chrome/browser/ui/browser_element_identifiers.h"
#include "content/public/browser/document_service.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/common/constants.h"
#include "pdf/buildflags.h"
#include "pdf/pdf_features.h"
#include "ui/base/interaction/element_identifier.h"
#include "ui/webui/resources/cr_components/help_bubble/help_bubble.mojom.h"

namespace pdf {

DEFINE_CLASS_ELEMENT_IDENTIFIER_VALUE(PdfHelpBubbleHandlerFactory,
                                      kPdfInkSignaturesDrawElementId);

// static
void PdfHelpBubbleHandlerFactory::Create(
    content::RenderFrameHost* render_frame_host,
    HelpFactoryPendingReceiver receiver) {
#if BUILDFLAG(ENABLE_PDF_INK2)
  if (!base::FeatureList::IsEnabled(chrome_pdf::features::kPdfInk2)) {
    return;
  }
#else
  // vimbrowser: the Ink help bubbles have nothing to show without Ink.
  return;
#endif

  const GURL& url = render_frame_host->GetLastCommittedURL();
  if (!url.SchemeIs(extensions::kExtensionScheme) ||
      url.host() != extension_misc::kPdfExtensionId) {
    return;
  }

  // This class inherits from content::DocumentService<>, so its lifetime is
  // bound to the associated `render_frame_host`.
  new PdfHelpBubbleHandlerFactory(render_frame_host, std::move(receiver));
}

PdfHelpBubbleHandlerFactory::PdfHelpBubbleHandlerFactory(
    content::RenderFrameHost* render_frame_host,
    HelpFactoryPendingReceiver receiver)
    : DocumentService(*render_frame_host, std::move(receiver)) {}

PdfHelpBubbleHandlerFactory::~PdfHelpBubbleHandlerFactory() = default;

void PdfHelpBubbleHandlerFactory::CreateHelpBubbleHandler(
    mojo::PendingRemote<help_bubble::mojom::HelpBubbleClient> client,
    mojo::PendingReceiver<help_bubble::mojom::HelpBubbleHandler> handler) {
  // vimbrowser: help bubbles are gone (user_education). Keep the factory bound
  // so the PDF viewer's request is not a bad message, and drop both pipes.
}

}  // namespace pdf
