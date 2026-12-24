// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "components/search_engines/default_search_engine.h"

#include <utility>

#include "base/i18n/rtl.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "components/google/core/common/google_util.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/default_search_manager.h"
#include "url/url_util.h"

namespace {

// Stands for the search terms while a template is matched against a URL. URL
// parsing leaves it as it is in every component but the host.
constexpr std::string_view kTermsMarker = "vimbrowserSearchTerms";

std::string GoogleBaseUrl() {
  const GURL& base = google_util::CommandLineGoogleBaseURL();
  return base.is_valid() ? base.spec() : google_util::kGoogleHomepageURL;
}

// Puts `terms` in the place of {searchTerms} and the values this browser has
// in the place of the other {parameters}; those it does not know are removed.
// Braces can nest, only the innermost ones are parameters. Returns nullopt if
// one is left open. `terms_count` is how often the terms were put in.
std::optional<std::string> Expand(std::string_view url,
                                  std::string_view terms,
                                  size_t* terms_count) {
  std::string result;
  *terms_count = 0;
  size_t position = 0;
  while (true) {
    const size_t start = url.find('{', position);
    if (start == std::string_view::npos) {
      break;
    }
    const size_t end = url.find('}', start);
    if (end == std::string_view::npos) {
      return std::nullopt;
    }
    const size_t nested = url.find('{', start + 1);
    if (nested < end) {
      base::StrAppend(&result, {url.substr(position, nested - position)});
      position = nested;
      continue;
    }

    base::StrAppend(&result, {url.substr(position, start - position)});
    std::string_view name = url.substr(start + 1, end - start - 1);
    const bool optional = name.ends_with('?');
    if (optional) {
      name.remove_suffix(1);
    }
    if (name == "searchTerms" || name == "google:unescapedSearchTerms") {
      base::StrAppend(&result, {terms});
      ++*terms_count;
    } else if (name == "google:baseURL") {
      result += GoogleBaseUrl();
    } else if (name == "inputEncoding") {
      result += "UTF-8";
    } else if (name == "language") {
      result += base::i18n::GetConfiguredLocale();
    } else if (name == "yandex:searchPath") {
      result += "search/";
    } else if (!optional) {
      if (name == "count") {
        result += "10";
      } else if (name == "outputEncoding") {
        result += "UTF-8";
      } else if (name == "startIndex" || name == "startPage") {
        result += "1";
      }
    }
    position = end + 1;
  }
  base::StrAppend(&result, {url.substr(position)});
  return result;
}

// The value of `key` in `query`, or nullopt unless it is there once.
std::optional<std::string_view> FindValue(std::string_view query,
                                          std::string_view key) {
  std::optional<std::string_view> found;
  url::Component rest(0, static_cast<int>(query.size())), name, value;
  while (url::ExtractQueryKeyValue(query, &rest, &name, &value)) {
    if (name.is_nonempty() && query.substr(name.begin, name.len) == key) {
      if (found) {
        return std::nullopt;
      }
      found = value.is_nonempty() ? query.substr(value.begin, value.len)
                                  : std::string_view();
    }
  }
  return found;
}

// Whether there are terms in `text` where `pattern` has the marker. Returns
// nullopt if the rest of it is not the same.
std::optional<bool> HasTerms(std::string_view text, std::string_view pattern) {
  const size_t marker = pattern.find(kTermsMarker);
  const std::string_view prefix = pattern.substr(0, marker);
  const std::string_view suffix = pattern.substr(marker + kTermsMarker.size());
  const size_t size = prefix.size() + suffix.size();
  if (text.size() < size || !text.starts_with(prefix) ||
      !text.ends_with(suffix)) {
    return std::nullopt;
  }
  return text.size() > size;
}

// The key and value that hold the marker in `query`.
std::optional<std::pair<std::string_view, std::string_view>> FindMarker(
    std::string_view query) {
  url::Component rest(0, static_cast<int>(query.size())), name, value;
  while (url::ExtractQueryKeyValue(query, &rest, &name, &value)) {
    if (name.is_nonempty() && value.is_nonempty() &&
        query.substr(value.begin, value.len).contains(kTermsMarker)) {
      return std::pair(query.substr(name.begin, name.len),
                       query.substr(value.begin, value.len));
    }
  }
  return std::nullopt;
}

// Whether `url`, which has to be of the form of `url_template`, has terms in
// it. Returns nullopt if it is not of that form.
std::optional<bool> HasTermsOf(const GURL& url, std::string_view url_template) {
  size_t terms_count;
  const std::optional<std::string> expanded =
      Expand(url_template, kTermsMarker, &terms_count);
  if (!expanded || terms_count != 1) {
    return std::nullopt;
  }
  const GURL pattern(*expanded);
  if (!pattern.is_valid() || url.host() != pattern.host() ||
      url.port() != pattern.port()) {
    return std::nullopt;
  }
  if (pattern.path().contains(kTermsMarker)) {
    return HasTerms(url.path(), pattern.path());
  }
  if (url.path() != pattern.path()) {
    return std::nullopt;
  }
  const bool in_query = pattern.query().contains(kTermsMarker);
  const auto marked = FindMarker(in_query ? pattern.query() : pattern.ref());
  if (!marked) {
    return std::nullopt;
  }
  const std::optional<std::string_view> value =
      FindValue(in_query ? url.query() : url.ref(), marked->first);
  return value ? HasTerms(*value, marked->second) : std::nullopt;
}

}  // namespace

// static
std::optional<DefaultSearchEngine> DefaultSearchEngine::FromPrefs(
    const PrefService& prefs) {
  const PrefService::Preference* pref = prefs.FindPreference(
      DefaultSearchManager::kDefaultSearchProviderDataPrefName);
  const bool by_policy = pref->IsManaged() || pref->IsRecommended();
  const base::DictValue& data = pref->GetValue()->GetDict();
  if (by_policy &&
      data.FindBool(DefaultSearchManager::kDisabledByPolicy).value_or(false)) {
    return std::nullopt;
  }

  const std::string* url = data.FindString(DefaultSearchManager::kURL);
  if (url && data.FindString(DefaultSearchManager::kKeyword) &&
      data.FindString(DefaultSearchManager::kShortName)) {
    std::vector<std::string> urls = {*url};
    if (const base::ListValue* alternates =
            data.FindList(DefaultSearchManager::kAlternateURLs)) {
      for (const base::Value& alternate : *alternates) {
        if (alternate.is_string()) {
          urls.push_back(alternate.GetString());
        }
      }
    }
    const std::string* suggestions =
        data.FindString(DefaultSearchManager::kSuggestionsURL);
    return DefaultSearchEngine(std::move(urls),
                               suggestions ? *suggestions : std::string());
  }
  if (by_policy) {
    return std::nullopt;
  }

  return DefaultSearchEngine(
      {"{google:baseURL}search?q={searchTerms}&ie={inputEncoding}",
       "{google:baseURL}#q={searchTerms}",
       "{google:baseURL}search#q={searchTerms}",
       "{google:baseURL}webhp#q={searchTerms}",
       "{google:baseURL}s#q={searchTerms}",
       "{google:baseURL}s?q={searchTerms}"},
      std::string());
}

DefaultSearchEngine::DefaultSearchEngine(std::vector<std::string> urls,
                                         std::string suggestions_url)
    : urls_(std::move(urls)), suggestions_url_(std::move(suggestions_url)) {}
DefaultSearchEngine::DefaultSearchEngine(const DefaultSearchEngine&) = default;
DefaultSearchEngine::DefaultSearchEngine(DefaultSearchEngine&&) = default;
DefaultSearchEngine::~DefaultSearchEngine() = default;

bool DefaultSearchEngine::IsResultsPage(const GURL& url) const {
  // The first match decides: Google's /search?q=a#q= shows no results.
  for (size_t i = 1; i < urls_.size(); ++i) {
    if (const std::optional<bool> has_terms = HasTermsOf(url, urls_[i])) {
      return *has_terms;
    }
  }
  return HasTermsOf(url, urls_.front()).value_or(false);
}

GURL DefaultSearchEngine::GetSearchUrl(std::u16string_view terms) const {
  const std::string_view url_template = urls_.front();
  const std::string utf8 = base::UTF16ToUTF8(terms);
  // Spaces are pluses in a query, but not in a path.
  const bool in_query =
      url_template.find('?') < url_template.find("{searchTerms");
  size_t terms_count;
  const std::optional<std::string> expanded =
      Expand(url_template,
             in_query ? base::EscapeQueryParamValue(utf8, /*use_plus=*/true)
                      : base::EscapePath(utf8),
             &terms_count);
  return expanded ? GURL(*expanded) : GURL();
}

bool IsSearchUrlTemplate(std::string_view url) {
  size_t terms_count;
  return Expand(url, kTermsMarker, &terms_count) && terms_count > 0;
}
