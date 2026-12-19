// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/plugins/chrome_plugin_service_filter.h"

#include <utility>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_selections.h"
#include "chrome/common/chrome_content_client.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/plugin_service.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/common/webplugininfo.h"

ChromePluginServiceFilter::ChromePluginServiceFilter() = default;
ChromePluginServiceFilter::~ChromePluginServiceFilter() = default;

// static
ChromePluginServiceFilter* ChromePluginServiceFilter::GetInstance() {
  static base::NoDestructor<ChromePluginServiceFilter> filter;
  return filter.get();
}

void ChromePluginServiceFilter::RegisterProfile(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto registrar = std::make_unique<PrefChangeRegistrar>();
  // OTR profiles share this setting but each has its own plugin cache.
  registrar->Init(profile->GetOriginalProfile()->GetPrefs());
  registrar->Add(prefs::kPluginsAlwaysOpenPdfExternally,
                 base::BindRepeating(
                     [](Profile* profile) {
                       content::PluginService::PurgePluginListCache(profile);
                     },
                     profile));
  profiles_.emplace(profile, std::move(registrar));
  content::PluginService::PurgePluginListCache(profile);
}

void ChromePluginServiceFilter::UnregisterProfile(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  profiles_.erase(profile);
}

bool ChromePluginServiceFilter::ShouldHandlePdf(
    content::BrowserContext* context) const {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!profiles_.contains(context)) {
    return false;
  }
  Profile* profile = Profile::FromBrowserContext(context);
  return !AreKeyedServicesDisabledForProfileByDefault(profile) &&
         !profile->GetOriginalProfile()->GetPrefs()->GetBoolean(
             prefs::kPluginsAlwaysOpenPdfExternally) &&
         !profile->GetPrefs()->GetBoolean(prefs::kPluginsAlwaysOpenPdfExternally);
}

bool ChromePluginServiceFilter::IsPluginAvailable(
    content::BrowserContext* context,
    const content::WebPluginInfo& plugin) {
  if (plugin.path.value() == ChromeContentClient::kPDFInternalPluginPath) {
    return profiles_.contains(context);
  }
  return plugin.path.value() == ChromeContentClient::kPDFExtensionPluginPath &&
         ShouldHandlePdf(context);
}

bool ChromePluginServiceFilter::CanLoadPlugin(int render_process_id,
                                              const base::FilePath& path) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!render_process_id) {
    return true;
  }
  // Only PDFium executes as a plugin. The public handler navigates to a
  // browser-created OOPIF and never grants the web renderer plugin access.
  auto* process = content::RenderProcessHost::FromID(render_process_id);
  return process && process->IsPdf() &&
         profiles_.contains(process->GetBrowserContext()) &&
         path.value() == ChromeContentClient::kPDFInternalPluginPath;
}
