// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef COMPONENTS_SERVICES_FONT_DATA_FONT_DATA_SERVICE_IMPL_H_
#define COMPONENTS_SERVICES_FONT_DATA_FONT_DATA_SERVICE_IMPL_H_

#include <stdint.h>

#include <string>
#include <vector>

#include "base/files/file.h"
#include "base/sequence_checker.h"
#include "base/strings/string_util.h"
#include "components/services/font_data/public/mojom/font_data_service.mojom.h"
#include "mojo/public/cpp/bindings/receiver_set.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "third_party/skia/include/core/SkFontMgr.h"
#include "third_party/skia/include/core/SkTypeface.h"

namespace font_data_service {

// FontDataService (receiver) manages font requests from the renderer.
// Does the following:
//     1) Construct the SkTypeface based on the font request details via
//     DWriteFactory.
//     2) Open the font file it came from, for the renderer to map.
//     3) Cache the open file for future requests.
//
// Instantiated in the browser process and lives on a sequence running in the
// thread pool.
//
// This is meant to replace the existing renderer font integration.
// FontDataServiceImpl is the replacement to DWriteFontProxyImpl. This currently
// only runs on Windows desktop browser as part of an experiment: see
// crbug.com/335680565 for more details.
class FontDataServiceImpl : public mojom::FontDataService {
 public:
  FontDataServiceImpl();

  FontDataServiceImpl(const FontDataServiceImpl&) = delete;
  FontDataServiceImpl& operator=(const FontDataServiceImpl&) = delete;

  ~FontDataServiceImpl() override;

  void BindReceiver(mojo::PendingReceiver<mojom::FontDataService> receiver);
  static void ConnectToFontService(
      mojo::PendingReceiver<mojom::FontDataService> receiver);

  // FontDataService:
  // Provides font data from a cache that is populated on-demand. Font data will
  // match based on the `family_name` and `style` inputs. If there is no such
  // match, the font data will be null.
  void MatchFamilyName(const std::string& family_name,
                       mojom::TypefaceStylePtr style,
                       MatchFamilyNameCallback callback) override;

  // Provides fallback font data for `character`.
  void MatchFamilyNameCharacter(
      const std::string& family_name,
      mojom::TypefaceStylePtr style,
      const std::vector<std::string>& bcp47s,
      int32_t character,
      MatchFamilyNameCharacterCallback callback) override;

  // Gets all the available font families on the system. Usage of this function
  // is strongly discouraged as it iterates over all installed fonts.
  void GetAllFamilyNames(GetAllFamilyNamesCallback callback) override;

  // Gets a typeface matching `family_name` and `style`, or the default typeface
  // if `family_name` is `nullopt`.
  void LegacyMakeTypeface(const std::optional<std::string>& family_name,
                          mojom::TypefaceStylePtr style,
                          LegacyMakeTypefaceCallback callback) override;

 protected:
  // Checks if `actual_size` matches the required styles for the requested
  // family. See the comments in the implementation for more information.
  // Protected to allow unit testing.
  bool CheckMatchesRequiredStyle(const SkFontStyle& actual_style,
                                 const std::string& requested_family_name,
                                 const SkFontStyle& requested_style);

 private:
  // Where a typeface's data is: an index into `files_`, and its index in that
  // file or 0 if the file is not a collection.
  struct TypefaceSource {
    size_t file_index;
    int ttc_index;
  };

  // Returns where the data of `typeface` is, opening its file on first use, or
  // null if it has no readable file.
  const TypefaceSource* GetSource(SkTypeface& typeface);

  // Prepares a MatchFamilyNameResult representing `typeface` that can be sent
  // over mojo from `MatchFamilyName*` calls.
  mojom::MatchFamilyNameResultPtr CreateMatchFamilyNameResult(
      sk_sp<SkTypeface> typeface,
      const std::string& family_name,
      const SkFontStyle& requested_style);

  mojo::ReceiverSet<mojom::FontDataService> receivers_;

  // The default font manager in the browser that creates the SkTypeface. On
  // Windows, this would be the DWrite font manager (SkFontMgr_DirectWrite).
  sk_sp<SkFontMgr> font_manager_;

  // The font files in use, read-only. Never reordered: the index is the ID the
  // children know a file by.
  std::vector<base::File> files_;

  // Path of a font file to its index in `files_`.
  absl::flat_hash_map<std::string, size_t> file_indexes_;

  absl::flat_hash_map<SkTypefaceID, TypefaceSource> typeface_sources_;

  SEQUENCE_CHECKER(sequence_checker_);
};

}  // namespace font_data_service

#endif  // COMPONENTS_SERVICES_FONT_DATA_FONT_DATA_SERVICE_IMPL_H_
