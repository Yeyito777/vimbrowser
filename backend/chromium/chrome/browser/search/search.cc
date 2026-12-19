// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/search/search.h"

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/search_engines/ui_thread_search_terms_data.h"
#include "chrome/common/webui_url_constants.h"
#include "components/search/search.h"
#include "components/search_engines/template_url_service.h"
#include "url/gurl.h"

namespace search {

bool DefaultSearchProviderIsGoogle(Profile* profile) {
  return DefaultSearchProviderIsGoogle(
      TemplateURLServiceFactory::GetForProfile(profile));
}

GURL GetNewTabPageURL(Profile* profile) {
  if (profile->IsOffTheRecord()) {
    return GURL();
  }
  auto* service = TemplateURLServiceFactory::GetForProfile(profile);
  if (DefaultSearchProviderIsGoogle(service)) {
    return GURL(chrome::kChromeUINewTabPageURL);
  }
  const auto* provider = service ? service->GetDefaultSearchProvider() : nullptr;
  if (provider) {
    GURL url(provider->new_tab_url_ref().ReplaceSearchTerms(
        TemplateURLRef::SearchTermsArgs(std::u16string()),
        UIThreadSearchTermsData()));
    if (url.is_valid() && url.SchemeIsCryptographic()) {
      return url;
    }
  }
  return GURL(chrome::kChromeUINewTabPageThirdPartyURL);
}

}  // namespace search
