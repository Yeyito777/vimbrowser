// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Shared web-app identifiers used by desktop Chrome code. These are not Ash
// implementation details and remain available in the Linux/macOS-only build.
#ifndef CHROME_COMMON_WEB_APP_ID_CONSTANTS_H_
#define CHROME_COMMON_WEB_APP_ID_CONSTANTS_H_

namespace ash {

// The URLs used to generate the app IDs MUST match the start_url field of the
// manifest served by the PWA.
// Please maintain the alphabetical order when adding new app IDs.

#if !defined(OFFICIAL_BUILD)
#endif  // !defined(OFFICIAL_BUILD)

}  // namespace ash

#endif  // CHROME_COMMON_WEB_APP_ID_CONSTANTS_H_
