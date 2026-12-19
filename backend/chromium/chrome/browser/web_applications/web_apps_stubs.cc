// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// vimbrowser: web apps / PWAs (install, app windows, app service publishers,
// isolated web apps, banners) are not built. These stubs keep the code that
// still names them linking. Web apps are disabled for every profile, so no
// WebAppProvider exists and these are never reached with real objects.

#include "chrome/browser/web_applications/model/display_override.h"  // nogncheck
#include "chrome/browser/web_applications/model/migration_source.h"  // nogncheck
#include "components/services/app_service/public/cpp/share_target.h"  // nogncheck
#include "base/notreached.h"
#include "base/types/expected.h"
#include "chrome/browser/apps/app_service/app_icon_source.h"  // nogncheck
#include "chrome/browser/apps/app_service/app_service_proxy_base.h"  // nogncheck
#include "chrome/browser/apps/app_service/app_service_proxy_factory.h"  // nogncheck
#include "chrome/browser/apps/app_service/web_contents_app_id_utils.h"  // nogncheck
#include "chrome/browser/apps/link_capturing/link_capturing_navigation_throttle.h"  // nogncheck
#include "chrome/browser/apps/platform_apps/browser_context_keyed_service_factories.h"  // nogncheck
#include "chrome/browser/banners/app_banner_manager_desktop.h"  // nogncheck
#include "chrome/browser/ui/web_applications/app_browser_controller.h"  // nogncheck
#include "chrome/browser/ui/web_applications/navigation_capturing_process.h"  // nogncheck
#include "chrome/browser/ui/web_applications/navigation_capturing_redirection_throttle.h"  // nogncheck
#include "chrome/browser/ui/web_applications/tabbed_web_app_navigation_throttle.h"  // nogncheck
#include "chrome/browser/ui/web_applications/web_app_browser_controller.h"  // nogncheck
#include "chrome/browser/ui/web_applications/web_app_dialog_utils.h"  // nogncheck
#include "chrome/browser/ui/web_applications/web_app_launch_utils.h"  // nogncheck
#include "chrome/browser/ui/web_applications/web_app_ui_utils.h"  // nogncheck
#include "chrome/browser/ui/webui/app_home/app_home_ui.h"  // nogncheck
#include "chrome/browser/ui/webui/app_settings/web_app_settings_navigation_throttle.h"  // nogncheck
#include "chrome/browser/web_applications/commands/internal/command_internal.h"  // nogncheck
#include "chrome/browser/web_applications/extensions/web_app_extension_shortcut.h"  // nogncheck
#include "chrome/browser/web_applications/isolated_web_apps/chrome_content_browser_client_isolated_web_apps_part.h"  // nogncheck
#include "chrome/browser/web_applications/isolated_web_apps/install/isolated_web_app_dev_install_manager.h"  // nogncheck
#include "chrome/browser/web_applications/isolated_web_apps/isolated_web_app_error_page.h"  // nogncheck
#include "chrome/browser/web_applications/isolated_web_apps/isolated_web_app_throttle.h"  // nogncheck
#include "chrome/browser/web_applications/isolated_web_apps/isolated_web_app_url_info.h"  // nogncheck
#include "chrome/browser/web_applications/isolated_web_apps/iwa_permissions_policy_cache.h"  // nogncheck
#include "chrome/browser/web_applications/isolated_web_apps/remove_isolated_web_app_data.h"  // nogncheck
#include "chrome/browser/web_applications/isolated_web_apps/runtime_init.h"  // nogncheck
#include "chrome/browser/web_applications/isolated_web_apps/signed_web_bundle_metadata.h"  // nogncheck
#include "chrome/browser/web_applications/locks/all_apps_lock.h"  // nogncheck
#include "chrome/browser/web_applications/locks/app_lock.h"  // nogncheck
#include "chrome/browser/web_applications/locks/lock.h"  // nogncheck
#include "chrome/browser/web_applications/locks/with_app_resources.h"  // nogncheck
#include "chrome/browser/web_applications/os_integration/web_app_file_handler_manager.h"  // nogncheck
#include "chrome/browser/web_applications/os_integration/web_app_shortcut.h"  // nogncheck
#include "chrome/browser/web_applications/os_integration/web_app_shortcut_linux.h"  // nogncheck
#include "chrome/browser/web_applications/policy/web_app_policy_manager.h"  // nogncheck
#include "chrome/browser/web_applications/preinstalled_web_app_manager.h"  // nogncheck
#include "chrome/browser/web_applications/preinstalled_web_app_utils.h"  // nogncheck
#include "chrome/browser/web_applications/sampling_metrics_provider.h"  // nogncheck
#include "chrome/browser/web_applications/sub_apps_service_impl.h"  // nogncheck
#include "chrome/browser/web_applications/web_app.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_command_manager.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_command_scheduler.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_helpers.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_icon_manager.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_install_utils.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_provider.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_provider_factory.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_registrar.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_registry_update.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_sync_bridge.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_tab_helper.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_utils.h"  // nogncheck
#include "chrome/browser/web_applications/web_install_service_impl.h"  // nogncheck
#include "build/build_config.h"

#if BUILDFLAG(IS_MAC)
#include "chrome/browser/web_applications/extensions/launch.h"  // nogncheck
#include "chrome/browser/web_applications/os_integration/os_integration_test_override.h"  // nogncheck
#endif

void WebAppSettingsNavigationThrottle::MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry) {}
std::string apps::GetAppIdForWebContents(content::WebContents* web_contents) { return {}; }
bool apps::IsInstalledApp(Profile* profile, const std::string& app_id) { return false; }
void apps::SetAppIdForWebContents(Profile* profile, content::WebContents* web_contents, const std::string& app_id) {}
void chrome_apps::EnsureBrowserContextKeyedServiceFactoriesBuilt() {}
bool web_app::AreWebAppsEnabled(Profile* profile) { return false; }
bool web_app::AreWebAppsUserInstallable(Profile* profile) { return false; }
bool web_app::CanCreateWebApp(const Browser* browser) { return false; }
bool web_app::CanPopOutWebApp(Profile* profile) { return false; }
content::mojom::AlternativeErrorPageOverrideInfoPtr web_app::ConstructWebAppErrorPage(const GURL& url, content::RenderFrameHost* render_frame_host, content::BrowserContext* browser_context, std::u16string message, std::u16string supplementary_icon) { return {}; }
web_app::SynchronizeOsOptions web_app::ConvertShortcutLocationsToSynchronizeOptions(const web_app::ShortcutLocations& locations, web_app::ShortcutCreationReason reason) { return {}; }
void web_app::CreateShortcutsWithInfo(ShortcutCreationReason reason, const ShortcutLocations& locations, CreateShortcutsCallback callback, std::unique_ptr<ShortcutInfo> shortcut_info) {}
void web_app::CreateWebAppFromCurrentWebContents(Browser* browser, WebAppInstallFlow flow) {}
bool web_app::CreateWebAppFromManifest(content::WebContents* web_contents, webapps::WebappInstallSource install_source, WebAppInstalledCallback installed_callback, PwaInProductHelpState iph_state) { return false; }
void web_app::CreateWebAppInstallTabHelpers(content::WebContents* web_contents) {}
void web_app::EnqueueLaunchParams(content::WebContents* contents, const webapps::AppId& app_id, const GURL& url, bool wait_for_navigation_to_complete, base::TimeTicks time_navigation_started) {}
std::optional<webapps::AppId> web_app::FindInstalledAppWithUrlInScope(Profile* profile, const GURL& url, bool window_only) { return {}; }
webapps::AppId web_app::GenerateAppId(const std::optional<std::string>& manifest_id_path, const GURL& start_url) { return {}; }
webapps::AppId web_app::GenerateAppIdFromManifestId(const webapps::ManifestId& manifest_id) { return {}; }
std::string web_app::GenerateApplicationNameFromAppId(const webapps::AppId& app_id) { return {}; }
std::string web_app::GenerateApplicationNameFromURL(const GURL& url) { return {}; }
webapps::ManifestId web_app::GenerateManifestIdFromStartUrlOnly(const GURL& start_url) { return {}; }
base::FilePath web_app::GetAppDesktopShortcutFilename(const base::FilePath& profile_path, const std::string& app_id) { return {}; }
webapps::AppId web_app::GetAppIdFromApplicationName(const std::string& app_name) { return {}; }
std::tuple<std::u16string, size_t> web_app::GetFileTypeAssociationsHandledByWebAppForDisplay(Profile* profile, const webapps::AppId& app_id) { return {}; }
bool web_app::GetLabelIdsForAppManagementLinkInPageInfo(content::WebContents* web_contents, int* link_text_id, int* tooltip_text_id) { return false; }
void web_app::GetShortcutInfoForApp(const extensions::Extension* extension, Profile* profile, ShortcutInfoCallback callback) {}
std::optional<webapps::AppId> web_app::GetWebAppForActiveTab(const Browser* browser) { return {}; }
bool web_app::HandleAppManagementLinkClickedInPageInfo(content::WebContents* web_contents) { return false; }
void web_app::InitializeIsolatedWebAppRuntime(base::PassKey<BrowserProcessImpl, TestingBrowserProcess>) {}
bool web_app::IsNonLocallyInstalledAppWithUrlInScope(Profile* profile, const GURL& url) { return false; }
bool web_app::IsRunOnOsLoginModeEnabledForAutostart(RunOnOsLoginMode login_mode) { return false; }
void web_app::MarkAppAsMigratedToWebApp(Profile* profile, const std::string& app_id, bool was_migrated) {}
void web_app::MaybeAddPinnedHomeTab(BrowserWindowInterface* browser, const std::string& app_id) {}
std::unique_ptr<web_app::AppBrowserController> web_app::MaybeCreateAppBrowserController(BrowserWindowInterface* bwi) { return nullptr; }
content::mojom::AlternativeErrorPageOverrideInfoPtr web_app::MaybeGetIsolatedWebAppErrorPageInfo(const GURL& url, content::RenderFrameHost* render_frame_host, content::BrowserContext* browser_context, int32_t error_code) { return {}; }
void web_app::OpenAppSettingsForInstalledRelatedApp(const webapps::AppId& app_id, Profile* profile) {}
void web_app::OpenAppSettingsForParentApp(const webapps::AppId& parent_app_id, base::WeakPtr<Profile> profile) {}
void web_app::RemoveIsolatedWebAppBrowsingData(Profile* profile, const url::Origin& iwa_origin, base::OnceClosure callback) {}
BrowserWindowInterface* web_app::ReparentWebAppForActiveTab(Browser* browser) { return nullptr; }
void web_app::ReparentWebContentsIntoBrowserImpl(Browser* source_browser, content::WebContents* contents, BrowserWindowInterface* target_browser, bool insert_as_pinned_home_tab) {}
void web_app::ShowPwaInstallDialog(BrowserWindowInterface* bwi) {}
bool web_app::WasAppMigratedToWebApp(Profile* profile, const std::string& app_id) { return false; }

namespace apps {

GURL AppIconSource::GetIconURL(const std::string& app_id, int icon_size) { return {}; }
void AppServiceProxyBase::LaunchAppWithParams(AppLaunchParams&& params, LaunchCallback callback) {}
AppServiceProxy* AppServiceProxyFactory::GetForProfile(Profile* profile) { return nullptr; }
AppServiceProxyFactory* AppServiceProxyFactory::GetInstance() { return nullptr; }
bool AppServiceProxyFactory::IsAppServiceAvailableForProfile(Profile* profile) { return false; }

bool LinkCapturingNavigationThrottle::MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry, std::unique_ptr<Delegate> delegate) { return false; }

}  // namespace apps

namespace web_app {

AllAppsLockDescription::AllAppsLockDescription() : LockDescription({}, LockDescription::Type::kAllAppsLock) {}
AllAppsLockDescription::AllAppsLockDescription(AllAppsLockDescription&&) = default;
AllAppsLockDescription::~AllAppsLockDescription() = default;
void AppBrowserController::DraggableRegionsChanged(const std::vector<blink::mojom::DraggableRegionPtr>& regions, content::WebContents* contents) {}
BrowserWindowInterface* AppBrowserController::FindForWebApp(const Profile& profile, const webapps::AppId& app_id) { return nullptr; }
std::u16string AppBrowserController::FormatUrlOrigin(const GURL& url, url_formatter::FormatUrlTypes format_types) { return {}; }
const AppBrowserController* AppBrowserController::From(const BrowserWindowInterface* browser) { return nullptr; }
AppBrowserController* AppBrowserController::From(BrowserWindowInterface* browser) { return nullptr; }
std::u16string AppBrowserController::GetLaunchFlashText() const { return {}; }
const ui::ThemeProvider* AppBrowserController::GetThemeProvider() const { return nullptr; }
std::string AppBrowserController::GetTitleForMediaControls() const { return {}; }
bool AppBrowserController::IsForWebApp(const BrowserWindowInterface* browser, const webapps::AppId& app_id) { return false; }
bool AppBrowserController::IsIsolatedWebApp(const BrowserWindowInterface* browser) { return false; }
bool AppBrowserController::IsWebApp(const BrowserWindowInterface* browser) { return false; }
void AppBrowserController::UpdateCustomTabBarVisibility(bool animate) const {}
AppLockDescription::AppLockDescription(const webapps::AppId& app_id) : LockDescription({app_id}, LockDescription::Type::kApp) {}
AppLockDescription::AppLockDescription(AppLockDescription&&) = default;
AppLockDescription::~AppLockDescription() = default;
bool IsolatedWebAppDevInstallManager::HasIwaInstallSwitch(const base::CommandLine& command_line) { return false; }
void IsolatedWebAppDevInstallManager::MaybeInstallIwaFromCommandLine(const base::CommandLine& command_line, Profile& profile) {}
void IsolatedWebAppThrottle::MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry) {}
base::expected<IsolatedWebAppUrlInfo, std::string> IsolatedWebAppUrlInfo::Create(const GURL& url) { return base::unexpected("web apps are not built"); }
void IsolatedWebAppUrlInfo::CreateFromIsolatedWebAppSource(const IwaSource& source, base::OnceCallback< void(base::expected<IsolatedWebAppUrlInfo, std::string>)> callback) {}
content::StoragePartitionConfig IsolatedWebAppUrlInfo::storage_partition_config(content::BrowserContext* browser_context) const { return {}; }
const IwaPermissionsPolicyCache::CacheEntry* IwaPermissionsPolicyCache::GetPolicy(const IwaOrigin& iwa_origin) const { return nullptr; }
IwaPermissionsPolicyCache* IwaPermissionsPolicyCacheFactory::GetForProfile(Profile* profile) { return nullptr; }
IwaPermissionsPolicyCacheFactory* IwaPermissionsPolicyCacheFactory::GetInstance() { return nullptr; }
bool Lock::IsGranted() const { return false; }
NavigationCapturingOverride::~NavigationCapturingOverride() = default;
void NavigationCapturingProcess::AfterWebContentsCreation(std::unique_ptr<NavigationCapturingProcess> process, content::WebContents& web_contents, content::NavigationHandle* navigation_handle) {}
NavigationCapturingProcess::MaybeNavigationCapturingOverride NavigationCapturingProcess::GetInitialNavigationParamsOverride(const NavigateParams& params) { return {}; }
std::unique_ptr<NavigationCapturingProcess> NavigationCapturingProcess::MaybeHandleAppNavigation(const NavigateParams& navigate_params) { return {}; }
void NavigationCapturingRedirectionThrottle::MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry) {}
void PreinstalledWebAppManager::AddObserver(PreinstalledWebAppManager::Observer* observer) {}
void PreinstalledWebAppManager::RemoveObserver(PreinstalledWebAppManager::Observer* observer) {}
SamplingMetricsProvider::~SamplingMetricsProvider() = default;
void SignedWebBundleMetadata::Create(Profile* profile, WebAppProvider* provider, const IsolatedWebAppUrlInfo& url_info, const IwaSourceBundleWithMode& source, SignedWebBundleMetadataCallback callback) {}
SignedWebBundleMetadata::SignedWebBundleMetadata(const SignedWebBundleMetadata&) = default;
SignedWebBundleMetadata::~SignedWebBundleMetadata() = default;
void SubAppsServiceImpl::CreateIfAllowed(content::RenderFrameHost* render_frame_host, mojo::PendingReceiver<blink::mojom::SubAppsService> receiver) {}
void TabbedWebAppNavigationThrottle::MaybeCreateAndAdd(content::NavigationThrottleRegistry& registry) {}
bool WebApp::IsIwaPolicyInstalledApp() const { return false; }
bool WebApp::IsKioskInstalledApp() const { return false; }
void WebApp::SetIsolationData(IsolationData isolation_data) {}
webapps::ManifestId WebApp::manifest_id() const { return {}; }
WebAppBrowserController* WebAppBrowserController::From(BrowserWindowInterface* browser) { return nullptr; }
gfx::ImageSkia WebAppBrowserController::GetFallbackHomeTabIcon() const { return {}; }
gfx::ImageSkia WebAppBrowserController::GetHomeTabIcon() const { return {}; }
void WebAppCommandManager::ScheduleCommand(std::unique_ptr<internal::CommandBase> command, const base::Location& location) {}
void WebAppCommandScheduler::ClearWebAppBrowsingData(const base::Time& begin_time, const base::Time& end_time, base::OnceClosure done, const base::Location& location) {}
void WebAppCommandScheduler::FetchInstallabilityForChromeManagement(const GURL& url, base::WeakPtr<content::WebContents> web_contents, FetchInstallabilityForChromeManagementCallback callback, const base::Location& location) {}
void WebAppCommandScheduler::GetControlledFramePartition(const IsolatedWebAppUrlInfo& url_info, const std::string& partition_name, bool in_memory, base::OnceCallback<void(std::optional<content::StoragePartitionConfig>)> callback, const base::Location& location) {}
void WebAppCommandScheduler::GetIsolatedWebAppBrowsingData(base::OnceCallback<void(base::flat_map<url::Origin, uint64_t>)> callback, const base::Location& call_location) {}
void WebAppCommandScheduler::InstallFromInfoWithParams(std::unique_ptr<WebAppInstallInfo> install_info, bool overwrite_existing_manifest_fields, webapps::WebappInstallSource install_surface, OnceInstallCallback install_callback, const WebAppInstallParams& install_params, const base::Location& location) {}
void WebAppCommandScheduler::LaunchApp(const webapps::AppId& app_id, const base::CommandLine& command_line, const base::FilePath& current_directory, const std::optional<GURL>& protocol_handler_launch_url, const std::optional<GURL>& file_launch_url, const std::vector<base::FilePath>& launch_files, LaunchWebAppCallback callback, const base::Location& location) {}
void WebAppCommandScheduler::PersistFileHandlersUserChoice(const webapps::AppId& app_id, bool allowed, base::OnceClosure callback, const base::Location& location) {}
void WebAppCommandScheduler::SynchronizeOsIntegration(const webapps::AppId& app_id, base::OnceClosure synchronize_callback, std::optional<SynchronizeOsOptions> synchronize_options, bool upgrade_to_fully_installed_if_installed, const base::Location& location) {}
void WebAppCommandScheduler::UpdateProtocolHandlerUserApproval(const webapps::AppId& app_id, const std::string& protocol_scheme, ApiApprovalState approval_state, base::OnceClosure callback, const base::Location& location) {}
WebAppFileHandlerManager::LaunchInfos WebAppFileHandlerManager::GetMatchingFileHandlerUrls(const webapps::AppId& app_id, const std::vector<base::FilePath>& launch_files) { return {}; }
SkBitmap WebAppIconManager::GetFavicon(const webapps::AppId& app_id) const { return {}; }
gfx::ImageSkia WebAppIconManager::GetFaviconImageSkia(const webapps::AppId& app_id) const { return {}; }
void WebAppIconManager::ReadAllIcons(const webapps::AppId& app_id, ReadIconBitmapsCallback callback) {}
void WebAppIconManager::ReadFavicons(const webapps::AppId& app_id, IconPurpose purpose, ReadImageSkiaCallback callback) {}
void WebAppIconManager::ReadSmallestIcon(const webapps::AppId& app_id, const std::vector<IconPurpose>& purposes, SquareSizePx min_size_in_px, ReadIconWithPurposeCallback callback) {}
void WebAppIconManager::ReadTrustedIconsWithFallbackToManifestIcons(const webapps::AppId& app_id, const SortedSizesPx& icon_sizes, IconPurpose purpose_for_fallback, ReadIconMetadataCallback callback) {}
bool WebAppPolicyManager::IsPreventCloseEnabled(const webapps::AppId& app_id) const { return false; }
void WebAppPolicyManager::MaybeOverrideManifest(content::RenderFrameHost* frame_host, blink::mojom::ManifestPtr& manifest) const {}
base::WeakPtr<WebAppProvider> WebAppProvider::AsWeakPtr() { return {}; }
WebAppProvider* WebAppProvider::GetForLocalAppsUnchecked(Profile* profile) { return nullptr; }
WebAppProvider* WebAppProvider::GetForWebApps(Profile* profile) { return nullptr; }
WebAppProvider* WebAppProvider::GetForWebContents(content::WebContents* web_contents) { return nullptr; }
WebAppProviderFactory* WebAppProviderFactory::GetInstance() { return nullptr; }
void WebAppRegistrar::AddObserver(WebAppRegistrarObserver* observer) {}
bool WebAppRegistrar::AppMatches(const webapps::AppId&, const WebAppFilter& capabilities) const { return false; }
WebAppRegistrar::AppSet::iterator WebAppRegistrar::AppSet::begin() { NOTREACHED(); }
WebAppRegistrar::AppSet::iterator WebAppRegistrar::AppSet::end() { NOTREACHED(); }
WebAppRegistrar::AppSet::~AppSet() = default;
bool WebAppRegistrar::DoesScopeContainAnyApp(const GURL& scope, const WebAppFilter& filter) const { return false; }
std::vector<webapps::AppId> WebAppRegistrar::FindAllAppsNestedInUrl(const GURL& outer_scope, const WebAppFilter& filter) const { return {}; }
base::flat_set<std::string> WebAppRegistrar::GetAllAllowedLaunchProtocols() const { return {}; }
base::flat_set<std::string> WebAppRegistrar::GetAllDisallowedLaunchProtocols() const { return {}; }
std::vector<webapps::AppId> WebAppRegistrar::GetAllSubAppIds(const webapps::AppId& parent_app_id) const { return {}; }
const WebApp* WebAppRegistrar::GetAppById(const webapps::AppId& app_id, std::optional<WebAppFilter>) const { return nullptr; }
DisplayMode WebAppRegistrar::GetAppDisplayMode(const webapps::AppId& app_id) const { return {}; }
std::vector<apps::IconInfo> WebAppRegistrar::GetAppIconInfos(const webapps::AppId& app_id) const { return {}; }
std::vector<webapps::AppId> WebAppRegistrar::GetAppIds(std::optional<WebAppFilter>) const { return {}; }
base::Time WebAppRegistrar::GetAppLastBadgingTime(const webapps::AppId& app_id) const { return {}; }
webapps::ManifestId WebAppRegistrar::GetAppManifestId(const webapps::AppId& app_id) const { return {}; }
GURL WebAppRegistrar::GetAppManifestUrl(const webapps::AppId& app_id) const { return {}; }
ValueWithPolicy<RunOnOsLoginMode> WebAppRegistrar::GetAppRunOnOsLoginMode(const webapps::AppId& app_id) const { return {}; }
GURL WebAppRegistrar::GetAppScope(const webapps::AppId& app_id) const { return {}; }
std::string WebAppRegistrar::GetAppShortName(const webapps::AppId& app_id) const { return {}; }
SortedSizesPx WebAppRegistrar::GetAppTrustedIconSizesFallbackToUntrusted(const webapps::AppId& app_id) const { return {}; }
std::optional<mojom::UserDisplayMode> WebAppRegistrar::GetAppUserDisplayMode(const webapps::AppId& app_id) const { return {}; }
WebAppRegistrar::AppSet WebAppRegistrar::GetApps(std::optional<WebAppFilter>) const { NOTREACHED(); }
WebAppRegistrar::AppSet WebAppRegistrar::GetAppsIncludingStubs() const { NOTREACHED(); }
std::optional<proto::InstallState> WebAppRegistrar::GetInstallState(const webapps::AppId& app_id) const { return {}; }
std::vector<content::StoragePartitionConfig> WebAppRegistrar::GetIsolatedWebAppStoragePartitionConfigs(const webapps::AppId& app_id) const { return {}; }
std::vector<blink::Manifest::RelatedApplication> WebAppRegistrar::GetRelatedApplications(const webapps::AppId& app_id) const { return {}; }
bool WebAppRegistrar::IsAllowedLaunchProtocol(const webapps::AppId& app_id, const std::string& protocol_scheme) const { return false; }
bool WebAppRegistrar::IsDisallowedLaunchProtocol(const webapps::AppId& app_id, const std::string& protocol_scheme) const { return false; }
bool WebAppRegistrar::IsRegisteredLaunchProtocol(const webapps::AppId& app_id, const std::string& protocol_scheme) const { return false; }
bool WebAppRegistrar::IsTabbedWindowModeEnabled(const webapps::AppId& app_id) const { return false; }
bool WebAppRegistrar::IsUrlInAppScope(const GURL& url, const webapps::AppId& app_id) const { return false; }
void WebAppRegistrar::RemoveObserver(WebAppRegistrarObserver* observer) {}
WebApp* WebAppRegistryUpdate::UpdateApp(const webapps::AppId& app_id) { return nullptr; }
ScopedRegistryUpdate WebAppSyncBridge::BeginUpdate(CommitCallback callback) { NOTREACHED(); }
void WebAppSyncBridge::SetAppLastBadgingTime(const webapps::AppId& app_id, const base::Time& time) {}
void WebAppSyncBridge::SetUserLaunchOrdinal(const webapps::AppId& app_id, syncer::StringOrdinal user_launch_ordinal) {}
void WebAppSyncBridge::SetUserPageOrdinal(const webapps::AppId& app_id, syncer::StringOrdinal user_page_ordinal) {}
void WebAppTabHelper::Create(tabs::TabInterface* tab, content::WebContents* contents) {}
const webapps::AppId* WebAppTabHelper::GetAppId(const content::WebContents* web_contents) { return nullptr; }
void WebInstallServiceImpl::CreateIfAllowed(content::RenderFrameHost* render_frame_host, mojo::PendingReceiver<blink::mojom::WebInstallService> receiver) {}
void internal::CommandBase::CompleteAndSelfDestructInternal(CommandResult result, base::OnceClosure after_destruction) {}
content::WebContents* internal::CommandBase::GetInstallingWebContents(base::PassKey<WebAppCommandManager>) { return nullptr; }
void internal::CommandBase::OnShutdown(base::PassKey<WebAppCommandManager>) const {}
WebAppCommandManager* internal::CommandBase::command_manager() const { return nullptr; }
#if !BUILDFLAG(IS_MAC)  // vimbrowser: web_app_shortcut_mac.mm defines it.
void internals::DeleteAllShortcutsForProfile(const base::FilePath& profile_path) {}
#endif
scoped_refptr<base::SequencedTaskRunner> internals::GetShortcutIOTaskRunner() { return {}; }

}  // namespace web_app

namespace web_apps {

bool ChromeContentBrowserClientIsolatedWebAppsPart::AreIsolatedWebAppsEnabled(content::BrowserContext* browser_context) { return false; }

}  // namespace web_apps

namespace webapps {

void AppBannerManagerDesktop::CreateForWebContents(content::WebContents* web_contents) {}
base::RefCountedMemory* AppHomeUI::GetFaviconResourceBytes(ui::ResourceScaleFactor scale_factor) { return nullptr; }

}  // namespace webapps

// --- reference-returning accessors: unreachable (no provider/proxy) ---
#include "base/notreached.h"

namespace apps {
apps::AppCapabilityAccessCache& AppServiceProxyBase::AppCapabilityAccessCache() {
  NOTREACHED();
}
apps::AppRegistryCache& AppServiceProxyBase::AppRegistryCache() {
  NOTREACHED();
}
apps::PreferredAppsListHandle& AppServiceProxyBase::PreferredAppsList() {
  NOTREACHED();
}
}  // namespace apps

namespace web_app {
const webapps::AppId& IsolatedWebAppUrlInfo::app_id() const {
  NOTREACHED();
}
const url::Origin& IsolatedWebAppUrlInfo::origin() const {
  NOTREACHED();
}
WebAppCommandManager& WebAppProvider::command_manager() {
  NOTREACHED();
}
WebAppIconManager& WebAppProvider::icon_manager() {
  NOTREACHED();
}
WebAppInstallManager& WebAppProvider::install_manager() {
  NOTREACHED();
}
OsIntegrationManager& WebAppProvider::os_integration_manager() {
  NOTREACHED();
}
WebAppPolicyManager& WebAppProvider::policy_manager() {
  NOTREACHED();
}
PreinstalledWebAppManager& WebAppProvider::preinstalled_web_app_manager() {
  NOTREACHED();
}
WebAppRegistrar& WebAppProvider::registrar_unsafe() {
  NOTREACHED();
}
const WebAppRegistrar& WebAppProvider::registrar_unsafe() const {
  NOTREACHED();
}
WebAppCommandScheduler& WebAppProvider::scheduler() {
  NOTREACHED();
}
WebAppSyncBridge& WebAppProvider::sync_bridge_unsafe() {
  NOTREACHED();
}
WebAppUiManager& WebAppProvider::ui_manager() {
  NOTREACHED();
}
VisitedManifestManager& WebAppProvider::visited_manifest_manager() {
  NOTREACHED();
}
const GURL& WebAppRegistrar::GetAppStartUrl(const webapps::AppId& app_id) const {
  NOTREACHED();
}
webapps::LaunchQueue& WebAppTabHelper::EnsureLaunchQueue() {
  NOTREACHED();
}
WebAppRegistrar& WithAppResources::registrar() {
  NOTREACHED();
}
WebAppSyncBridge& WithAppResources::sync_bridge() {
  NOTREACHED();
}
base::DictValue& internal::CommandBase::GetMutableDebugValue() {
  NOTREACHED();
}
}  // namespace web_app
// TODO no decl: web_app::WebAppRegistrar::FindBestAppWithUrlInScope(GURL const&, web_app::WebAppFilter const&, web_app::WebAppScopeScoreOptions) const
// TODO no decl: web_app::WebAppRegistrar::GetAllAppsControllingUrl(GURL const&, web_app::WebAppScopeScoreOptions) const

// --- value types, keys and constants (defaulted / trivial) ---
#include "chrome/browser/banners/app_banner_manager_desktop.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_helpers.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_install_info.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_tab_helper.h"  // nogncheck
#include "chrome/browser/ui/web_applications/app_browser_controller.h"  // nogncheck
#include "chrome/browser/web_applications/isolated_web_apps/signed_web_bundle_metadata.h"  // nogncheck
#include "chrome/browser/web_applications/isolated_web_apps/commands/install_isolated_web_app_command.h"  // nogncheck
#include "chrome/browser/web_applications/os_integration/web_app_shortcut.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_icon_manager.h"  // nogncheck
#include "chrome/browser/web_applications/web_app_sync_bridge.h"  // nogncheck
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

namespace web_app {
LockDescription::LockDescription(base::flat_set<webapps::AppId> app_ids, Type type)
    : app_ids_(std::move(app_ids)), type_(type) {}
LockDescription::LockDescription(LockDescription&&) = default;
LockDescription::~LockDescription() = default;
const char kCrxAppPrefix[] = "_crx_";
WEB_CONTENTS_USER_DATA_KEY_IMPL(WebAppTabHelper);
DEFINE_USER_DATA(AppBrowserController);
IconBitmaps::IconBitmaps(const IconBitmaps&) = default;
IconBitmaps& IconBitmaps::operator=(IconBitmaps&&) noexcept = default;
IconBitmaps::~IconBitmaps() = default;
ShortcutInfo::~ShortcutInfo() = default;
DialogImageInfo::~DialogImageInfo() = default;
DesktopActionInfo::~DesktopActionInfo() = default;
ShortcutLocations::ShortcutLocations() = default;
ShortcutLocations::~ShortcutLocations() = default;
IconMetadataFromDisk::IconMetadataFromDisk(IconMetadataFromDisk&&) = default;
IconMetadataFromDisk::~IconMetadataFromDisk() = default;
ScopedRegistryUpdate::~ScopedRegistryUpdate() = default;
WebAppShortcutsMenuItemInfo::WebAppShortcutsMenuItemInfo(
    const WebAppShortcutsMenuItemInfo&) = default;
WebAppShortcutsMenuItemInfo::~WebAppShortcutsMenuItemInfo() = default;
InstallIsolatedWebAppCommandSuccess::InstallIsolatedWebAppCommandSuccess(
    const InstallIsolatedWebAppCommandSuccess&) = default;
InstallIsolatedWebAppCommandSuccess::~InstallIsolatedWebAppCommandSuccess() =
    default;
SignedWebBundleMetadata& SignedWebBundleMetadata::operator=(
    const SignedWebBundleMetadata&) = default;
WebAppInstallInfo::WebAppInstallInfo(const GURL& manifest_id,
                                     const GURL& start_url) {}
WebAppInstallInfo::~WebAppInstallInfo() = default;
// TODO(vimbrowser): GetIconBitmapsForSecureSurfaces() const, and the
// CallbackCommand<>/CommandWithLock<> template members if the link still
// needs them (callers: isolated_web_apps_window_open_permission_service,
// web_app_profile_switcher).
}  // namespace web_app

namespace webapps {
WEB_CONTENTS_USER_DATA_KEY_IMPL(AppBannerManagerDesktop);
}  // namespace webapps

namespace web_app {
IconBitmaps::IconBitmaps() = default;
IconSizes::~IconSizes() = default;
IconsWithSizeAny::IconsWithSizeAny() = default;
IconsWithSizeAny::~IconsWithSizeAny() = default;
WebAppShortcutsMenuItemInfo::Icon::~Icon() = default;
DisplayOverride::~DisplayOverride() = default;
MigrationSource::~MigrationSource() = default;
std::optional<webapps::AppId> WebAppRegistrar::FindBestAppWithUrlInScope(
    const GURL& url,
    const WebAppFilter& filter,
    WebAppScopeScoreOptions scope_score_options) const {
  return std::nullopt;
}
base::flat_map<webapps::AppId, std::string>
WebAppRegistrar::GetAllAppsControllingUrl(
    const GURL& url,
    WebAppScopeScoreOptions scope_score_options) const {
  return {};
}
}  // namespace web_app

namespace apps {
ShareTarget::~ShareTarget() = default;
ShareTarget::Params::~Params() = default;
ShareTarget::Files::~Files() = default;
}  // namespace apps

#if BUILDFLAG(IS_MAC)
// vimbrowser: macOS app shims (web app and Chrome App shims), the
// apps-folder/auto-login helpers and the notification permission UI still
// name these. Web apps are never enabled, so they are unreachable.

namespace web_app {
apps::LaunchContainer ConvertDisplayModeToAppLaunchContainer(
    DisplayMode display_mode) {
  return apps::LaunchContainer::kLaunchContainerTab;
}
void LaunchExtensionOrWebApp(
    Profile* profile,
    apps::AppLaunchParams params,
    base::OnceCallback<void(content::WebContents*)> callback) {
  std::move(callback).Run(nullptr);
}
DisplayMode WebAppRegistrar::GetAppEffectiveDisplayMode(
    const webapps::AppId& app_id) const {
  return DisplayMode::kBrowser;
}
std::vector<WebAppShortcutsMenuItemInfo>
WebAppRegistrar::GetAppShortcutsMenuItemInfos(
    const webapps::AppId& app_id) const {
  return {};
}
std::unique_ptr<ShortcutInfo> ShortcutInfoForExtensionAndProfile(
    const extensions::Extension* app,
    Profile* profile) {
  return nullptr;
}
void CreateShortcuts(ShortcutCreationReason reason,
                     const ShortcutLocations& locations,
                     Profile* profile,
                     const extensions::Extension* app,
                     CreateShortcutsCallback callback) {
  std::move(callback).Run(false);
}
std::optional<webapps::AppId>
WebAppTabHelper::GetAppIdForNotificationAttribution(
    content::WebContents* web_contents) {
  return std::nullopt;
}
scoped_refptr<OsIntegrationTestOverride> OsIntegrationTestOverride::Get() {
  return nullptr;
}
namespace internals {
base::FilePath GetShortcutDataDir(const ShortcutInfo& shortcut_info) {
  return {};
}
void PostAsyncShortcutIOTask(
    base::OnceCallback<void(std::unique_ptr<ShortcutInfo>)> task,
    std::unique_ptr<ShortcutInfo> shortcut_info,
    const base::Location& location) {}
}  // namespace internals
}  // namespace web_app
#endif  // BUILDFLAG(IS_MAC)
