// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_PLUGINS_CHROME_PLUGIN_SERVICE_FILTER_H_
#define CHROME_BROWSER_PLUGINS_CHROME_PLUGIN_SERVICE_FILTER_H_

#include <memory>

#include "base/containers/flat_map.h"
#include "base/no_destructor.h"
#include "content/public/browser/plugin_service_filter.h"

class PrefChangeRegistrar;
class Profile;

// The plugin registry is Blink's source for navigator.pdfViewerEnabled and
// <embed>/<object> classification. It only advertises the built-in PDF pair.
// All operations, including profile lifetime notifications, run on the UI thread.
class ChromePluginServiceFilter final : public content::PluginServiceFilter {
 public:
  static ChromePluginServiceFilter* GetInstance();

  void RegisterProfile(Profile* profile);
  void UnregisterProfile(Profile* profile);
  bool ShouldHandlePdf(content::BrowserContext* context) const;

  bool IsPluginAvailable(content::BrowserContext* context,
                         const content::WebPluginInfo& plugin) override;
  bool CanLoadPlugin(int render_process_id, const base::FilePath& path) override;

 private:
  friend class base::NoDestructor<ChromePluginServiceFilter>;
  ChromePluginServiceFilter();
  ~ChromePluginServiceFilter() override;

  base::flat_map<content::BrowserContext*, std::unique_ptr<PrefChangeRegistrar>>
      profiles_;
};

#endif  // CHROME_BROWSER_PLUGINS_CHROME_PLUGIN_SERVICE_FILTER_H_
