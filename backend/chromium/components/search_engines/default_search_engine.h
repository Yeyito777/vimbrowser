// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SEARCH_ENGINES_DEFAULT_SEARCH_ENGINE_H_
#define COMPONENTS_SEARCH_ENGINES_DEFAULT_SEARCH_ENGINE_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "url/gurl.h"

class PrefService;

// The search engine whose result pages get the performance treatment Chromium
// gives the default one, and which DevTools searches with. It is read from the
// preferences each time: the DefaultSearchProvider* policies, else the engine
// an earlier browser saved in the profile, else Google.
class DefaultSearchEngine {
 public:
  // Returns nullopt when policy turns the default search engine off.
  static std::optional<DefaultSearchEngine> FromPrefs(const PrefService& prefs);

  DefaultSearchEngine(const DefaultSearchEngine&);
  DefaultSearchEngine(DefaultSearchEngine&&);
  ~DefaultSearchEngine();

  // Whether `url` is a page of results for some non-empty search.
  bool IsResultsPage(const GURL& url) const;

  // The page of results for `terms`, which are sent as UTF-8.
  GURL GetSearchUrl(std::u16string_view terms) const;

  // Where the engine completes searches. Not expanded: Google's is not a URL.
  GURL suggestions_url() const { return GURL(suggestions_url_); }

 private:
  DefaultSearchEngine(std::vector<std::string> urls,
                      std::string suggestions_url);

  // Templates, with {searchTerms} for what is searched. The first one is used
  // to search, the others are only recognized.
  std::vector<std::string> urls_;
  std::string suggestions_url_;
};

// Whether `url` is a well-formed template with a place for the search terms.
bool IsSearchUrlTemplate(std::string_view url);

#endif  // COMPONENTS_SEARCH_ENGINES_DEFAULT_SEARCH_ENGINE_H_
