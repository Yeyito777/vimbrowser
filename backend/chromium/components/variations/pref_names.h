// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_VARIATIONS_PREF_NAMES_H_
#define COMPONENTS_VARIATIONS_PREF_NAMES_H_

namespace variations::prefs {

// Alphabetical list of preference names specific to the variations component.

// base64-encoded compressed serialized form of the variations seed protobuf.
inline constexpr char kVariationsCompressedSeed[] =
    "variations_compressed_seed";

// The latest country code received by the VariationsService for evaluating
// studies.
inline constexpr char kVariationsCountry[] = "variations_country";

// The serialized base::Time from the last successful seed fetch (i.e. when the
// Variations server responds with 200 or 304). This is a client timestamp.
inline constexpr char kVariationsLastFetchTime[] = "variations_last_fetch_time";

// Pair of <Chrome version string, country code string> representing the country
// used for filtering permanent consistency studies until the next time Chrome
// is updated.
inline constexpr char kVariationsPermanentConsistencyCountry[] =
    "variations_permanent_consistency_country";

// A country code string representing the country used for filtering permanent
// consistency studies. This is not updated when Chrome is updated, but it can
// be changed via chrome://translate-internals and is intended for testing and
// developer use.
inline constexpr char kVariationsPermanentOverriddenCountry[] =
    "variations_permanent_overridden_country";

// The last known "safe" variations seed, stored as the result of compressing
// the base64-encoded serialized form of the variations seed protobuf. Empty if
// there is no known "safe" seed. A seed is deemed "safe" if, while the seed is
// active, it has been observed to be possible to reach the variations server
// and download a new seed. Design doc:
// https://docs.google.com/document/d/17UN2pLSa5JZqk8f3LeYZIftXewxqcITotgalTrJvGSY
inline constexpr char kVariationsSafeCompressedSeed[] =
    "variations_safe_compressed_seed";

// The digital signature of the last known "safe" variations seed's binary data,
// base64-encoded. Empty if there is no known "safe" seed.
inline constexpr char kVariationsSafeSeedSignature[] =
    "variations_safe_seed_signature";

// Digital signature of the binary variations seed data, base64-encoded.
inline constexpr char kVariationsSeedSignature[] = "variations_seed_signature";

}  // namespace variations::prefs

#endif  // COMPONENTS_VARIATIONS_PREF_NAMES_H_
