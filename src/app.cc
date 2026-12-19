#include "app.h"

#include <string>
#include <utility>

#include "browser_window.h"
#include "include/cef_process_message.h"
#include "include/cef_values.h"

namespace vimbrowser {
namespace {

constexpr const char kFocusedEditableMessage[] =
    "__vimbrowser_focused_editable_changed__";

std::string FocusedEditablePurpose(CefRefPtr<CefDOMNode> node) {
  if (!node) {
    return {};
  }
  if (node->IsFormControlElement()) {
    switch (node->GetFormControlElementType()) {
      case DOM_FORM_CONTROL_TYPE_INPUT_PASSWORD:
        return "password";
      case DOM_FORM_CONTROL_TYPE_INPUT_SEARCH:
        return "search";
      case DOM_FORM_CONTROL_TYPE_INPUT_URL:
        return "url";
      case DOM_FORM_CONTROL_TYPE_INPUT_NUMBER:
        return "number";
      case DOM_FORM_CONTROL_TYPE_INPUT_EMAIL:
      case DOM_FORM_CONTROL_TYPE_INPUT_TELEPHONE:
      case DOM_FORM_CONTROL_TYPE_INPUT_TEXT:
      case DOM_FORM_CONTROL_TYPE_TEXT_AREA:
        return "text";
      default:
        break;
    }
  }

  // contenteditable and other renderer-recognized editable nodes do not expose
  // a reliable input purpose through CefDOMNode. Report the safe generic type.
  return node->IsEditable() ? "text" : std::string();
}

} // namespace

App::App(WindowSession session, bool disable_gpu)
    : session_(std::make_unique<WindowSession>(std::move(session))),
      disable_gpu_(disable_gpu),
      a26_shell_(session_->a26_shell) {}

void App::OnBeforeCommandLineProcessing(
    const CefString &process_type, CefRefPtr<CefCommandLine> command_line) {
  // These are public vimbrowser-level flags. Do not forward them into
  // Chromium's command line or process-singleton relaunch messages.
  command_line->RemoveSwitch("profile-dir");
  command_line->RemoveSwitch("cache-path");
  command_line->RemoveSwitch("a26-shell");

  // Keep the shell minimal and deterministic. These are Chromium switches, not
  // external UI toolkits.
  //
  // Do not use --disable-extensions here: Chromium's built-in PDF viewer is a
  // privileged component extension
  // (chrome-extension://mhjfbmdgcfjbbpaeojofohoefgiehjai). Disabling the
  // extension subsystem leaves direct PDF navigations stuck on the empty PDF
  // embedder shell. Instead only suppress component extensions that run
  // background pages; the PDF viewer component has no background page and
  // remains available for application/pdf MIME handling.
  command_line->AppendSwitch(
      "disable-component-extensions-with-background-pages");
  command_line->AppendSwitch("disable-background-networking");
  command_line->AppendSwitch("disable-sync");
  command_line->AppendSwitch("no-default-browser-check");
  command_line->AppendSwitchWithValue("disable-features",
                                      "Translate,MediaRouter");
  if (!command_line->HasSwitch("autoplay-policy")) {
    // Desktop Chromium's default is no-user-gesture-required. vimbrowser should
    // not let restored tabs or freshly loaded pages start media on their own;
    // explicit user play/click gestures still work.
    command_line->AppendSwitchWithValue("autoplay-policy",
                                        "user-gesture-required");
  }

  if (disable_gpu_) {
    command_line->AppendSwitch("disable-gpu");
  }
  if (a26_shell_) {
    command_line->AppendSwitchWithValue("ozone-platform", "x11");
    command_line->AppendSwitch("disable-dev-shm-usage");
  }
}

bool App::OnAlreadyRunningAppRelaunch(CefRefPtr<CefCommandLine>,
                                      const CefString &) {
  // A durable --profile-dir is intentionally single-writer. For now,
  // acknowledge relaunches so CEF exits the second process cleanly instead of
  // creating a default Chrome-styled window against our profile. Opening URLs
  // in the existing vimbrowser process should go through our Unix IPC protocol.
  return true;
}

void App::OnContextInitialized() {
  CefRefPtr<BrowserWindow> window(new BrowserWindow(std::move(*session_)));
  session_.reset();
  window->Create();
}

void App::OnFocusedNodeChanged(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame,
                               CefRefPtr<CefDOMNode> node) {
  // Mirror renderer-side focused-editable state into the browser process.  Page
  // shortcuts are decided before/around normal renderer key dispatch, so the
  // shell needs a durable focus signal instead of relying only on the per-key
  // CefKeyEvent flag.
  CefRefPtr<CefProcessMessage> message =
      CefProcessMessage::Create(kFocusedEditableMessage);
  const std::string purpose = FocusedEditablePurpose(node);
  message->GetArgumentList()->SetBool(0, !purpose.empty());
  // Purpose only. Never inspect or serialize the node value/contents.
  message->GetArgumentList()->SetString(1,
                                        purpose.empty() ? "text" : purpose);
  if (frame && frame->IsValid()) {
    frame->SendProcessMessage(PID_BROWSER, message);
  }
}

} // namespace vimbrowser
