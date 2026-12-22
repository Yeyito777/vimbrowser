// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/font_family_cache.h"

#include <algorithm>
#include <string_view>

#include "base/functional/bind.h"
#include "base/memory/ptr_util.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/font_pref_change_notifier_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/pref_font_family_names.h"
#include "components/prefs/pref_service.h"

// Identifies the user data on the profile.
const char kFontFamilyCacheKey[] = "FontFamilyCacheKey";

FontFamilyCache::FontFamilyCache(Profile* profile)
    : prefs_(profile->GetPrefs()) {
  font_change_registrar_.Register(
      FontPrefChangeNotifierFactory::GetForProfile(profile),
      base::BindRepeating(&FontFamilyCache::OnPrefsChanged,
                          base::Unretained(this)));
}

FontFamilyCache::~FontFamilyCache() = default;

void FontFamilyCache::FillFontFamilyMap(
    Profile* profile,
    const char* map_name,
    blink::web_pref::ScriptFontFamilyMap* map) {
  FontFamilyCache* cache =
      static_cast<FontFamilyCache*>(profile->GetUserData(&kFontFamilyCacheKey));
  if (!cache) {
    cache = new FontFamilyCache(profile);
    profile->SetUserData(&kFontFamilyCacheKey, base::WrapUnique(cache));
  }

  cache->FillFontFamilyMap(map_name, map);
}

void FontFamilyCache::FillFontFamilyMap(
    const char* map_name,
    blink::web_pref::ScriptFontFamilyMap* map) {
  const std::string_view family(map_name);
  auto cached = families_.find(family);
  if (cached == families_.end()) {
    cached = families_.try_emplace(map_name).first;
    const auto& names = prefs::kFontFamilyPrefNames;
    for (auto it = std::ranges::lower_bound(names, family);
         it != names.end() && it->starts_with(family); ++it) {
      if (it->size() <= family.size() || (*it)[family.size()] != '.') {
        continue;
      }
      const auto& font = prefs_->GetString(*it);
      if (!font.empty()) {
        cached->second.emplace(it->substr(family.size() + 1),
                               base::UTF8ToUTF16(font));
      }
    }
  }

  // Preserve any defaults supplied by the embedder for other scripts.
  for (const auto& [script, font] : cached->second) {
    map->insert_or_assign(script, font);
  }
}

void FontFamilyCache::OnPrefsChanged(const std::string& pref_name) {
  // Invalidate the family even when the changed script used to be empty.
  // PrefsTabHelper posts its renderer update after all observers have run.
  std::string_view name(pref_name);
  auto cached = families_.find(name.substr(0, name.rfind('.')));
  if (cached != families_.end()) {
    families_.erase(cached);
  }
}
