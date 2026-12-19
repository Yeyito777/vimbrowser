// Copyright 2026 The vimbrowser Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "cef/libcef/browser/devtools/devtools_frontend.h"

#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/command_line.h"
#include "base/json/json_reader.h"
#include "base/no_destructor.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "cef/libcef/browser/alloy/alloy_browser_host_impl.h"
#include "cef/libcef/browser/browser_host_base.h"
#include "cef/libcef/browser/browser_info.h"
#include "cef/libcef/browser/browser_platform_delegate.h"
#include "cef/libcef/browser/thread_util.h"
#include "chrome/browser/certificate_viewer.h"
#include "chrome/browser/devtools/devtools_eye_dropper.h"
#include "chrome/browser/devtools/devtools_ui_bindings.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/ui/webui/devtools/devtools_ui.h"
#include "chrome/common/chrome_switches.h"
#include "components/infobars/content/content_infobar_manager.h"
#include "components/search_engines/util.h"
#include "content/public/browser/child_process_host.h"
#include "content/public/browser/child_process_security_policy.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/web_contents.h"
#include "net/cert/x509_certificate.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/page_transition_types.h"
#include "url/url_constants.h"

namespace {

constexpr char kFrontendURL[] = "devtools://devtools/bundled/devtools_app.html";

std::set<CefDevToolsFrontend*>& Frontends() {
  static base::NoDestructor<std::set<CefDevToolsFrontend*>> frontends;
  return *frontends;
}

// Based on DevToolsWindow::GetDevToolsURL (default frontend, tab target, not
// dockable: the client positions the frontend) and DecorateFrontendURL.
GURL GetFrontendURL() {
  std::string url = std::string(kFrontendURL) +
                    "?remoteBase=" + DevToolsUI::GetRemoteBaseURL().spec() +
                    "&targetType=tab";
  auto* command_line = base::CommandLine::ForCurrentProcess();
  if (command_line->HasSwitch(switches::kUnsafelyDisableDevToolsSelfXssWarnings)) {
    url += "&disableSelfXssWarnings=true";
  }
  GURL sanitized = DevToolsUIBindings::SanitizeFrontendURL(GURL(url));
  url = sanitized.spec();
  if (command_line->HasSwitch(switches::kDevToolsFlags)) {
    url += "&" + command_line->GetSwitchValueASCII(switches::kDevToolsFlags);
  }
  if (command_line->HasSwitch(switches::kCustomDevtoolsFrontend)) {
    url += "&debugFrontend=true";
  }
  return GURL(url);
}

// Owned by the frontend's DevToolsUIBindings, which outlives neither the
// frontend WebContents nor (via the weak pointer) CefDevToolsFrontend.
class BindingsDelegate : public DevToolsUIBindings::Delegate {
 public:
  explicit BindingsDelegate(base::WeakPtr<CefDevToolsFrontend> frontend)
      : frontend_(std::move(frontend)) {}

  BindingsDelegate(const BindingsDelegate&) = delete;
  BindingsDelegate& operator=(const BindingsDelegate&) = delete;

  // The bindings (and this delegate) go away with the devtools:// WebUI, e.g.
  // when the frontend reloads.
  ~BindingsDelegate() override {
    if (frontend_) {
      frontend_->OnBindingsDestroyed();
    }
  }

 private:
  content::WebContents* GetInspectedWebContents() override {
    return frontend_ ? frontend_->inspected_contents() : nullptr;
  }
  void ActivateWindow() override {
    if (frontend_) {
      frontend_->Focus();
    }
  }
  void CloseWindow() override {
    if (frontend_) {
      frontend_->Close();
    }
  }
  // Nested inspection ("Inspect" on another target from the frontend) and the
  // Node frontend need a second frontend window; vimbrowser hosts one.
  void Inspect(scoped_refptr<content::DevToolsAgentHost> host) override {}
  void SetInspectedPageBounds(const gfx::Rect& rect) override {}
  void InspectElementCompleted() override {}
  void SetIsDocked(bool is_docked) override {}
  void OpenInNewTab(const std::string& url) override {
    if (frontend_) {
      frontend_->OpenInNewTab(url);
    }
  }
  void OpenSearchResultsInNewTab(const std::string& query) override {
    if (frontend_) {
      frontend_->OpenSearchResultsInNewTab(query);
    }
  }
  void SetWhitelistedShortcuts(const std::string& message) override {}
  void SetEyeDropperActive(bool active) override {
    if (frontend_) {
      frontend_->SetEyeDropperActive(active);
    }
  }
  void OpenNodeFrontend() override {}
  void InspectedContentsClosing() override {
    if (frontend_) {
      frontend_->OnInspectedContentsClosing();
    }
  }
  void OnLoadCompleted() override {
    if (frontend_) {
      frontend_->OnLoadCompleted();
    }
  }
  void ReadyForTest() override {}
  void ConnectionReady() override {}
  void SetOpenNewWindowForPopups(bool value) override {}
  infobars::ContentInfoBarManager* GetInfoBarManager() override {
    content::WebContents* inspected =
        frontend_ ? frontend_->inspected_contents() : nullptr;
    return inspected
               ? infobars::ContentInfoBarManager::FromWebContents(inspected)
               : nullptr;
  }
  void RenderProcessGone(bool crashed) override {
    if (frontend_) {
      frontend_->Close();
    }
  }
  void ShowCertificateViewer(const std::string& cert_chain) override {
    if (frontend_) {
      frontend_->ShowCertificateViewer(cert_chain);
    }
  }
  int GetDockStateForLogging() override { return 0; }
  int GetOpenedByForLogging() override { return 0; }
  int GetClosedByForLogging() override { return 0; }

  base::WeakPtr<CefDevToolsFrontend> frontend_;
};

}  // namespace

// static
CefDevToolsFrontend* CefDevToolsFrontend::Show(
    CefBrowserHostBase* inspected_browser,
    const CefWindowInfo& window_info,
    CefRefPtr<CefClient> client,
    const CefBrowserSettings& settings,
    const CefPoint& inspect_element_at,
    base::OnceClosure destroyed_callback) {
  CEF_REQUIRE_UIT();
  content::WebContents* inspected_contents = inspected_browser->GetWebContents();
  if (!inspected_contents || !inspected_browser->IsAlloyStyle()) {
    return nullptr;
  }

  CefBrowserSettings new_settings = settings;
  if (CefColorGetA(new_settings.background_color) != SK_AlphaOPAQUE) {
    new_settings.background_color = SK_ColorWHITE;
  }

  CefBrowserCreateParams create_params;
  create_params.MaybeSetWindowInfo(window_info, /*allow_alloy_style=*/true,
                                   /*allow_chrome_style=*/false);
  create_params.popup_with_views_hosted_opener =
      inspected_browser->platform_delegate() &&
      inspected_browser->platform_delegate()->IsViewsHosted();
  create_params.popup_with_alloy_style_opener = true;
  create_params.opener = inspected_browser;
  create_params.is_devtools_popup = true;
  create_params.client = client;
  create_params.settings = new_settings;
  create_params.request_context = inspected_browser->GetRequestContext();
  create_params.extra_info = inspected_browser->browser_info()->extra_info();

  CefRefPtr<AlloyBrowserHostImpl> frontend_browser =
      AlloyBrowserHostImpl::Create(create_params);
  if (!frontend_browser || !frontend_browser->GetWebContents()) {
    return nullptr;
  }

  auto* frontend = new CefDevToolsFrontend(frontend_browser.get(),
                                           inspected_contents,
                                           inspect_element_at,
                                           std::move(destroyed_callback));

  // As DevToolsWindow::Create: the devtools:// WebUI (which owns the
  // bindings) is normally created synchronously by this initial load.
  frontend_browser->GetWebContents()->GetController().LoadURL(
      GetFrontendURL(), content::Referrer(), ui::PAGE_TRANSITION_AUTO_TOPLEVEL,
      std::string());
  frontend->MaybeAttachBindings();
  return frontend;
}

CefDevToolsFrontend::CefDevToolsFrontend(
    AlloyBrowserHostImpl* frontend_browser,
    content::WebContents* inspected_contents,
    const CefPoint& inspect_element_at,
    base::OnceClosure destroyed_callback)
    : content::WebContentsObserver(frontend_browser->GetWebContents()),
      frontend_browser_(frontend_browser),
      inspected_contents_(inspected_contents->GetWeakPtr()),
      agent_host_(
          content::DevToolsAgentHost::GetOrCreateForTab(inspected_contents)),
      destroyed_callback_(std::move(destroyed_callback)) {
  Frontends().insert(this);
  if (!inspect_element_at.IsEmpty()) {
    InspectElementAt(inspect_element_at.x, inspect_element_at.y);
  }
}

CefDevToolsFrontend::~CefDevToolsFrontend() {
  Frontends().erase(this);
}

// static
CefDevToolsFrontend* CefDevToolsFrontend::ForInspectedContents(
    content::WebContents* inspected) {
  if (!inspected) {
    return nullptr;
  }
  for (CefDevToolsFrontend* frontend : Frontends()) {
    if (frontend->inspected_contents() == inspected) {
      return frontend;
    }
  }
  return nullptr;
}

content::WebContents* CefDevToolsFrontend::inspected_contents() const {
  return inspected_contents_.get();
}

void CefDevToolsFrontend::InspectElementAt(int x, int y) {
  content::WebContents* inspected = inspected_contents_.get();
  if (!inspected || !agent_host_) {
    return;
  }
  // As DevToolsWindow::InspectElement: the renderer queues the request until
  // the frontend attaches; show the Elements panel once it has loaded.
  agent_host_->InspectElement(inspected->GetPrimaryMainFrame(), x, y);
  if (load_completed_ && bindings_) {
    bindings_->CallClientMethod("DevToolsAPI", "showPanel",
                                base::Value("elements"));
  } else {
    show_elements_on_load_ = true;
  }
}

void CefDevToolsFrontend::Focus() {
  frontend_browser_->SetFocus(true);
}

void CefDevToolsFrontend::Close() {
  CEF_POST_TASK(CEF_UIT,
                base::BindOnce(&AlloyBrowserHostImpl::CloseBrowser,
                               frontend_browser_, /*force_close=*/true));
}

void CefDevToolsFrontend::MaybeAttachBindings() {
  if (bindings_ || !web_contents()) {
    return;
  }
  DevToolsUIBindings* bindings =
      DevToolsUIBindings::ForWebContents(web_contents());
  if (!bindings) {
    return;
  }
  bindings_ = bindings;
  bindings_->SetDelegate(new BindingsDelegate(weak_factory_.GetWeakPtr()));
  if (agent_host_) {
    bindings_->AttachTo(agent_host_);
  }
}

void CefDevToolsFrontend::OnBindingsDestroyed() {
  bindings_ = nullptr;
  load_completed_ = false;
}

void CefDevToolsFrontend::OnLoadCompleted() {
  load_completed_ = true;
  if (bindings_) {
    // As CEF's former Alloy DevTools frontend: DevTools draws its own context
    // menus instead of going through the client's context menu handling.
    bindings_->CallClientMethod("DevToolsAPI", "setUseSoftMenu",
                                base::Value(true));
  }
  if (show_elements_on_load_ && bindings_) {
    show_elements_on_load_ = false;
    bindings_->CallClientMethod("DevToolsAPI", "showPanel",
                                base::Value("elements"));
  }
}

void CefDevToolsFrontend::OnInspectedContentsClosing() {
  agent_host_ = nullptr;
  Close();
}

void CefDevToolsFrontend::SetEyeDropperActive(bool active) {
  content::WebContents* inspected = inspected_contents_.get();
  if (!active || !inspected) {
    eye_dropper_.reset();
    return;
  }
  eye_dropper_ = std::make_unique<DevToolsEyeDropper>(
      inspected,
      base::BindRepeating(&CefDevToolsFrontend::ColorPickedInEyeDropper,
                          base::Unretained(this)));
}

void CefDevToolsFrontend::ColorPickedInEyeDropper(int r, int g, int b, int a) {
  if (!bindings_) {
    return;
  }
  base::DictValue color;
  color.Set("r", r);
  color.Set("g", g);
  color.Set("b", b);
  color.Set("a", a);
  bindings_->CallClientMethod("DevToolsAPI", "eyeDropperPickedColor",
                              base::Value(std::move(color)));
}

// Based on DevToolsWindow::OpenInNewTab. The inspected browser's client opens
// the tab (CefRequestHandler::OnOpenURLFromTab).
void CefDevToolsFrontend::OpenInNewTab(const std::string& url) {
  content::WebContents* inspected = inspected_contents_.get();
  if (!inspected) {
    return;
  }
  GURL fixed_url(url);
  int child_id = content::ChildProcessHost::kInvalidUniqueID;
  if (auto* process = inspected->GetPrimaryMainFrame()->GetProcess()) {
    child_id = process->GetDeprecatedID();
  }
  // Use about:blank instead of an empty or disallowed URL.
  if (!content::ChildProcessSecurityPolicy::GetInstance()->CanRequestURL(
          child_id, fixed_url)) {
    fixed_url = GURL(url::kAboutBlankURL);
  }
  content::OpenURLParams params(fixed_url, content::Referrer(),
                                WindowOpenDisposition::NEW_FOREGROUND_TAB,
                                ui::PAGE_TRANSITION_LINK, false);
  inspected->OpenURL(params, /*navigation_handle_callback=*/{});
}

void CefDevToolsFrontend::OpenSearchResultsInNewTab(const std::string& query) {
  content::WebContents* inspected = inspected_contents_.get();
  if (!inspected) {
    return;
  }
  TemplateURLService* url_service = TemplateURLServiceFactory::GetForProfile(
      Profile::FromBrowserContext(inspected->GetBrowserContext()));
  if (!url_service) {
    return;
  }
  OpenInNewTab(
      GetDefaultSearchURLForSearchTerms(url_service, base::UTF8ToUTF16(query))
          .spec());
}

// Based on DevToolsWindow::ShowCertificateViewer.
void CefDevToolsFrontend::ShowCertificateViewer(const std::string& cert_chain) {
  content::WebContents* inspected = inspected_contents_.get();
  if (!inspected) {
    return;
  }
  std::optional<base::Value> value =
      base::JSONReader::Read(cert_chain, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  if (!value || !value->is_list()) {
    return;
  }
  std::vector<std::string> decoded;
  for (const auto& item : value->GetList()) {
    std::string temp;
    if (!item.is_string() || !base::Base64Decode(item.GetString(), &temp)) {
      return;
    }
    decoded.push_back(std::move(temp));
  }
  std::vector<std::string_view> cert_string_piece;
  for (const auto& str : decoded) {
    cert_string_piece.push_back(str);
  }
  scoped_refptr<net::X509Certificate> cert =
      net::X509Certificate::CreateFromDERCertChain(cert_string_piece);
  if (!cert) {
    return;
  }
  ::ShowCertificateViewer(inspected, inspected->GetTopLevelNativeWindow(),
                          cert.get());
}

void CefDevToolsFrontend::ReadyToCommitNavigation(
    content::NavigationHandle* navigation_handle) {
  // Fallback for when the WebUI did not exist yet right after LoadURL, and
  // re-attachment after the frontend reloads itself (new WebUI, new bindings).
  if (!navigation_handle->IsInPrimaryMainFrame()) {
    return;
  }
  DevToolsUIBindings* bindings =
      DevToolsUIBindings::ForWebContents(web_contents());
  if (bindings && bindings != bindings_.get()) {
    OnBindingsDestroyed();
    MaybeAttachBindings();
  }
}

void CefDevToolsFrontend::WebContentsDestroyed() {
  eye_dropper_.reset();
  bindings_ = nullptr;
  if (destroyed_callback_) {
    std::move(destroyed_callback_).Run();
  }
  delete this;
}
