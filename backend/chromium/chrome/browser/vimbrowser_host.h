// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_VIMBROWSER_HOST_H_
#define CHROME_BROWSER_VIMBROWSER_HOST_H_

class Profile;

// The four handoffs from Content startup to the shell. BrowserMainParts owns
// this host until shutdown. Named and off-the-record contexts are opened by
// the shell directly and never run the primary profile handoff.
class VimbrowserHost {
 public:
  virtual ~VimbrowserHost() = default;
  virtual void ToolkitInitialized() = 0;
  virtual void OpenPrimaryContext(Profile& profile) = 0;
  virtual void StartAcceptingRelaunches() = 0;
  virtual void PrepareMainLoop() = 0;
};

#endif  // CHROME_BROWSER_VIMBROWSER_HOST_H_
