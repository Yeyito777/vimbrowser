// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CONTENT_CHILD_INIT_FEATURE_LIST_H_
#define CONTENT_CHILD_INIT_FEATURE_LIST_H_

namespace content {

// Installs the FeatureList of a child process: the overrides the browser passed
// on the command line.
void InitChildFeatureList();

}  // namespace content

#endif  // CONTENT_CHILD_INIT_FEATURE_LIST_H_
