#include "browser_window.h"
#include "a26_keyboard.h"
#include "browser_font_settings.h"
#include "browser_window_internal.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>

#include "browser_client.h"
#include "config.h"
#include "include/base/cef_callback.h"
#include "include/cef_app.h"
#include "include/cef_browser.h"
#include "include/cef_request_context_handler.h"
#include "include/internal/vimbrowser_private_api.h"
#include "include/views/cef_browser_view.h"
#include "include/wrapper/cef_closure_task.h"
#include "theme.h"

namespace vimbrowser {
namespace {

class NamedRequestContextHandler final : public CefRequestContextHandler {
 public:
  NamedRequestContextHandler(base::WeakPtr<BrowserWindow> owner,
                             std::string context_name)
      : owner_(std::move(owner)), context_name_(std::move(context_name)) {}

  void OnRequestContextInitialized(
      CefRefPtr<CefRequestContext> request_context) override {
    if (owner_) {
      owner_->OnNamedRequestContextInitialized(context_name_, request_context);
    }
  }

 private:
  base::WeakPtr<BrowserWindow> owner_;
  const std::string context_name_;

  IMPLEMENT_REFCOUNTING(NamedRequestContextHandler);
  DISALLOW_COPY_AND_ASSIGN(NamedRequestContextHandler);
};

}  // namespace

void BrowserWindow::AddTab(std::string url,
                           bool activate,
                           std::string context_name,
                           bool from_page) {
  InsertTab({.url = std::move(url), .folder_id = NewTabFolderId(),
             .context = std::move(context_name)}, tabs_.size(), activate,
            /*defer_load=*/false, from_page);
}

std::optional<size_t> BrowserWindow::NewTabInsertionAnchorIndex() const {
  // The sidebar cursor stays drawn while the page has focus, so new tabs follow
  // it whenever it is on screen rather than the active tab.
  if ((sidebar_visible_ || focus_area_ == FocusArea::kTabSidebar) &&
      sidebar_selected_item_.type == SidebarItemType::kTab) {
    if (const std::optional<size_t> selected =
            tabs_.Find(sidebar_selected_item_.id)) {
      return selected;
    }
  }
  if (tabs_.active_index() < tabs_.size()) {
    return tabs_.active_index();
  }
  return std::nullopt;
}

void BrowserWindow::AddTabAfterSelection(std::string url, bool activate,
                                         bool from_page) {
  // Below a folder under the cursor: inside it when it is open.
  if (sidebar_tree_ && ActiveSidebarSearchQuery().empty() &&
      (sidebar_visible_ || focus_area_ == FocusArea::kTabSidebar) &&
      sidebar_selected_item_.type == SidebarItemType::kFolder) {
    const SidebarFolder* folder = FindSidebarFolder(sidebar_selected_item_.id);
    if (folder && !tabs_.empty()) {
      const uint64_t destination = SidebarDestinationFolder();
      uint64_t order = 0;
      if (!folder->expanded && !folder->pinned) {
        order = SidebarSortOrderAfterItem(sidebar_selected_item_);
      } else {
        order = SidebarSortOrderAtTop(destination);
      }
      InsertTab({.url = std::move(url), .folder_id = destination,
                 .sidebar_sort_order = order,
                 .context = tabs_[tabs_.active_index()].context},
                tabs_.active_index() + 1, activate, /*defer_load=*/false,
                from_page);
      return;
    }
  }
  const std::optional<size_t> anchor = NewTabInsertionAnchorIndex();
  const size_t insert_index = anchor ? *anchor + 1 : tabs_.size();
  const uint64_t folder_id =
      anchor ? tabs_[*anchor].folder_id : NewTabFolderId();
  uint64_t sort_order = 0;
  std::string context_name;
  if (anchor) {
    sort_order = SidebarSortOrderAfterItem(
        {SidebarItemType::kTab, tabs_[*anchor].id});
    context_name = tabs_[*anchor].context;
  }
  InsertTab({.url = std::move(url), .folder_id = folder_id,
             .sidebar_sort_order = sort_order, .context = std::move(context_name)},
            insert_index, activate, /*defer_load=*/false, from_page);
}

Tab BrowserWindow::MakeTab(SavedTab saved) const {
  if (!SidebarFolderExists(saved.folder_id)) {
    saved.folder_id = 0;
  }
  if (!saved.sidebar_sort_order) {
    saved.sidebar_sort_order = NextSidebarSortOrder(saved.folder_id);
  }
  return Tab(std::move(saved));
}

void BrowserWindow::InsertTab(SavedTab saved, size_t index, bool activate,
                              bool defer_load, bool from_page) {
  last_tab_close_placeholder_ = false;
  const size_t insert_index = std::min(index, tabs_.size());
  Tab tab = MakeTab(std::move(saved));
  tab.url_from_page = from_page;
  tabs_.Insert(insert_index, std::move(tab));
  if (!defer_load || activate) {
    EnsureTabBrowser(insert_index);
  }

  if (activate && !bulk_tab_update_) {
    tabs_.Select(insert_index);
    RevealTabInSidebar(tabs_.active_index());
    if (RefreshSidebar()) {
      Layout();
    }
    ScheduleStateSave();
    ScheduleActiveBrowserSync();
    UpdateStatusBar();
    return;
  }

  if (!bulk_tab_update_) {
    RefreshSidebar();
    Layout();
  }

  if (activate) {
    ActivateTab(insert_index);
  } else if (!bulk_tab_update_) {
    SaveState();
  }
}

bool BrowserWindow::AddContextTab(std::string context_name,
                                  std::string url,
                                  bool activate,
                                  std::string* error) {
  if (!RequestContextForName(context_name, error)) {
    return false;
  }
  AddTab(std::move(url), activate, std::move(context_name));
  return true;
}

CefRefPtr<CefRequestContext> BrowserWindow::RequestContextForName(
    const std::string& context_name,
    std::string* error) {
  if (context_name.empty()) {
    return CefRequestContext::GetGlobalContext();
  }
  if (!IsValidRequestContextName(context_name)) {
    if (error) {
      *error = "ERR invalid context name (use 1-48 lowercase letters, digits, '-' or '_'; first character must be alphanumeric)\n";
    }
    return nullptr;
  }
  if (const auto existing = request_contexts_.find(context_name);
      existing != request_contexts_.end()) {
    return existing->second.context;
  }
  if (root_cache_path_.empty()) {
    if (error) {
      *error = "ERR CEF root cache path is not configured\n";
    }
    return nullptr;
  }

  // Chrome-runtime CEF requires every disk-backed request context to be an
  // immediate child of root_cache_path (ChromeBrowserContext rejects deeper
  // profile paths). Keep the deterministic name grouped with a contexts- prefix.
  const std::filesystem::path context_path =
      std::filesystem::path(root_cache_path_) / ("contexts-" + context_name);
  // A named context must own its final directory. The cache root may be
  // relocated, but CEF could otherwise canonicalize two names to one store.
  std::error_code ec;
  if (std::filesystem::is_symlink(std::filesystem::symlink_status(context_path, ec))) {
    if (error) *error = "ERR named context directory cannot be a symlink\n";
    return nullptr;
  }
  if (!ec || ec == std::errc::no_such_file_or_directory) {
    std::filesystem::create_directories(context_path, ec);
  }
  if (ec || !std::filesystem::is_directory(
                std::filesystem::symlink_status(context_path, ec))) {
    if (error) {
      *error = "ERR failed to create context cache directory\n";
    }
    return nullptr;
  }

  CefRequestContextSettings settings;
  CefString(&settings.cache_path) = context_path.string();
  settings.persist_session_cookies = true;
  CefRefPtr<CefRequestContext> context =
      CefRequestContext::CreateContext(
          settings, new NamedRequestContextHandler(weak_factory_.GetWeakPtr(),
                                                    context_name));
  if (!context) {
    if (error) {
      *error = "ERR failed to create request context\n";
    }
    return nullptr;
  }
  request_contexts_[context_name].context = context;
  return context;
}

void BrowserWindow::OnNamedRequestContextInitialized(
    std::string context_name,
    CefRefPtr<CefRequestContext> request_context) {
  if (!request_context || !IsValidRequestContextName(context_name)) {
    return;
  }
  auto& entry = request_contexts_[context_name];
  entry.context = request_context;
  entry.ready = true;

  // Only create surfaces for explicitly requested tabs. Capturing ids here
  // tolerates reorders, closes and new tabs in the same context.
  auto waiting = std::move(entry.waiting);
  for (uint64_t id : waiting) {
    const auto index = tabs_.Find(id);
    if (index && tabs_[*index].context == context_name &&
        EnsureTabBrowser(*index) && tabs_.active_id() == id) {
      ScheduleActiveBrowserSync();
    }
  }
}

bool BrowserWindow::EnsureTabBrowser(size_t index) {
  if (!content_inner_panel_ || index >= tabs_.size()) {
    return false;
  }
  Tab& tab = tabs_[index];
  if (tab.view) return true;

  CefRefPtr<CefRequestContext> request_context;
  if (!tab.context.empty()) {
    std::string error;
    request_context = RequestContextForName(tab.context, &error);
    if (!request_context) {
      std::cerr << "vimbrowser: " << error;
      return false;
    }
    auto& entry = request_contexts_.at(tab.context);
    if (!entry.ready) {
      entry.waiting.insert(tab.id);
      return false;
    }
  }

  // A dormant tab owns only its saved state. Don't allocate a client or
  // navigate a placeholder document while a named profile is initializing.
  CefBrowserSettings browser_settings;
  browser_settings.background_color = theme::kAppBg;
  browser_settings.tab_to_links = STATE_ENABLED;
  ApplyBrowserFontSettings(browser_settings);
  tab.client = new BrowserClient(this);
  tab.client->tab_id_ = tab.id;
  tab.view = CefBrowserView::CreateBrowserView(tab.client, tab.url,
                                               browser_settings,
                                               request_context, this);
  if (!tab.view) {
    tab.client = nullptr;
    return false;
  }
  tab.view->SetPreferAccelerators(true);
  tab.view->SetVisible(false);
  content_inner_panel_->AddChildView(tab.view);
  return true;
}

bool BrowserWindow::SetTabActivity(uint64_t tab_id, int duration_ms,
                                   bool extend_only) {
  const auto index = tabs_.Find(tab_id);
  if (!index || duration_ms < 0 || duration_ms > 300000) {
    return false;
  }
  Tab& tab = tabs_[*index];
  const auto deadline = duration_ms == 0
                            ? ActivityTime{}
                            : std::chrono::steady_clock::now() +
                                  std::chrono::milliseconds(duration_ms);
  if (!extend_only || !duration_ms || deadline > tab.activity_deadline) {
    if (tab.activity_deadline != ActivityTime{}) {
      activity_expirations_.erase({tab.activity_deadline, tab_id});
    }
    tab.activity_deadline = deadline;
    if (duration_ms) {
      activity_expirations_.emplace(deadline, tab_id);
      ScheduleActivityExpiry();
    }
  }
  if (duration_ms) {
    // Only the explicitly addressed tab may leave lazy/dormant state.
    EnsureTabBrowser(*index);
  }
  ApplyTabActivity(tab_id);
  return true;
}

void BrowserWindow::ApplyTabActivity(uint64_t tab_id) {
  const auto index = tabs_.Find(tab_id);
  if (!index) return;
  Tab& tab = tabs_[*index];
  const bool enabled = tab.activity_deadline > std::chrono::steady_clock::now();
  if (enabled == tab.activity_applied || !tab.client ||
      !tab.client->browser()) return;

  if (tab.view && content_inner_panel_) {
    // Views skips hidden children during layout/native widget sizing. Attach a
    // leased surface behind the currently displayed page so it has a real
    // viewport for layout, hit-testing and screenshots. Never RequestFocus.
    if (enabled || *index != tabs_.visible_index()) tab.view->SetVisible(enabled);
    if (tabs_.visible_index() < tabs_.size() && tabs_[tabs_.visible_index()].view) {
      content_inner_panel_->ReorderChildView(tabs_[tabs_.visible_index()].view, -1);
    }
    content_inner_panel_->Layout();
  }
  if (vimbrowser_set_tab_activity(tab.client->browser()->GetIdentifier(),
                                  enabled)) {
    tab.activity_applied = enabled;
  }
}

void BrowserWindow::ScheduleActivityExpiry() {
  if (activity_expirations_.empty() || window_close_pending_) return;
  const auto earliest = activity_expirations_.begin()->first;
  // A renewal can use the already queued wake. Only an earlier deadline
  // needs another task. A weak receiver never prolongs window lifetime.
  if (activity_wakeup_ && *activity_wakeup_ <= earliest) return;
  activity_wakeup_ = earliest;
  const auto delay = std::chrono::ceil<std::chrono::milliseconds>(
      earliest - std::chrono::steady_clock::now());
  CefPostDelayedTask(TID_UI,
      base::BindOnce(&BrowserWindow::ExpireTabActivity,
                     weak_factory_.GetWeakPtr(), earliest),
      std::max<int64_t>(0, delay.count()));
}

void BrowserWindow::ExpireTabActivity(ActivityTime wakeup) {
  if (activity_wakeup_ != wakeup || window_close_pending_) return;
  activity_wakeup_.reset();
  const auto now = std::chrono::steady_clock::now();
  while (!activity_expirations_.empty() &&
         activity_expirations_.begin()->first <= now) {
    const auto [deadline, id] = *activity_expirations_.begin();
    activity_expirations_.erase(activity_expirations_.begin());
    const auto index = tabs_.Find(id);
    if (index && tabs_[*index].activity_deadline == deadline) {
      tabs_[*index].activity_deadline = {};
      ApplyTabActivity(id);
    }
  }
  ScheduleActivityExpiry();
}

void BrowserWindow::InsertPopupTab(CefRefPtr<CefBrowserView> popup_browser_view,
                                   CefRefPtr<BrowserClient> popup_client,
                                   std::string url,
                                   size_t index,
                                   bool activate,
                                   uint64_t folder_id,
                                   uint64_t sidebar_sort_order,
                                   std::string context_name) {
  if (!popup_browser_view || !popup_client) {
    return;
  }

  last_tab_close_placeholder_ = false;

  Tab tab = MakeTab({.url = std::move(url), .folder_id = folder_id,
                     .sidebar_sort_order = sidebar_sort_order,
                     .context = std::move(context_name)});
  tab.client = popup_client;
  tab.audible = popup_client->is_currently_audible();
  tab.view = popup_browser_view;
  tab.view->SetPreferAccelerators(true);
  tab.view->SetVisible(false);

  const size_t insert_index = std::min(index, tabs_.size());
  tabs_.Insert(insert_index, std::move(tab));
  popup_client->tab_id_ = tabs_[insert_index].id;
  content_inner_panel_->AddChildView(popup_browser_view);
  RefreshSidebar();
  Layout();

  if (activate) {
    ActivateTab(insert_index);
  } else {
    SaveState();
  }
}

void BrowserWindow::ActivateTab(size_t index) {
  if (tabs_.empty() || index >= tabs_.size()) {
    return;
  }
  tabs_[index].automation_popup_background = false;

  if (tabs_.active_index() == index) {
    if (!bulk_tab_update_) {
      RevealTabInSidebar(index);
    }
    if (tabs_.visible_index() != index || !tabs_[index].view) {
      ScheduleActiveBrowserSync();
    }
    if (!bulk_tab_update_ && RefreshSidebar()) {
      Layout();
    }
    UpdateStatusBar();
    return;
  }

  if (a26_shell_) {
    RequestA26Keyboard(A26KeyboardPurpose::kHide);
  }
  tabs_.Select(index);
  if (!bulk_tab_update_) {
    RevealTabInSidebar(tabs_.active_index());
  }
  if (!bulk_tab_update_) {
    ScheduleStateSave();
  }
  ScheduleActiveBrowserSync();
  if (!bulk_tab_update_ && RefreshSidebar()) {
    Layout();
  }
  UpdateStatusBar();
}

void BrowserWindow::ScheduleActiveBrowserSync() {
  if (!window_ || window_close_pending_ || selection_sync_pending_) return;
  // Coalesce key repeats and structural changes into a single switch to the
  // surviving selection. Closing a different tab cannot cancel this task.
  selection_sync_pending_ = CefPostTask(
      TID_UI, base::BindOnce(&BrowserWindow::ApplyActiveBrowserSelection,
                             weak_factory_.GetWeakPtr()));
}

void BrowserWindow::ApplyActiveBrowserSelection() {
  selection_sync_pending_ = false;
  if (!window_ || window_close_pending_ || tabs_.empty()) return;

  if (tabs_.visible_index() < tabs_.size() && tabs_.visible_index() != tabs_.active_index() &&
      tabs_[tabs_.visible_index()].view) {
    tabs_[tabs_.visible_index()].view->SetVisible(
        tabs_[tabs_.visible_index()].activity_applied);
  }

  tabs_.ShowSelected();
  EnsureTabBrowser(tabs_.active_index());
  Tab& tab = tabs_[tabs_.active_index()];
  if (tab.view) {
    tab.view->SetVisible(true);
    // Hidden pages don't draw. Only a page shown by an activity lease can be
    // above this one.
    if (content_inner_panel_ &&
        std::any_of(tabs_.begin(), tabs_.end(), [&](const Tab& other) {
          return other.activity_applied && other.id != tab.id;
        })) {
      content_inner_panel_->ReorderChildView(tab.view, -1);
    }
    if (content_inner_panel_ && content_inner_panel_->GetLayout()) {
      content_inner_panel_->Layout();
    }
    // Showing a different BrowserView remaps Chromium's native page surface
    // after the previous chrome layout. Refresh the top-level layout now so the
    // sidebar separator overlay is repainted above the newly-active surface.
    Layout();
    // The BrowserView is also the native key-event target while the sidebar
    // has logical focus. Replacing the visible tab hides the old target, so
    // focus the newly-visible view to keep sidebar j/k/Enter events flowing
    // through BrowserClient without changing focus_area_ or page key routing.
    if (focus_area_ == FocusArea::kWebView ||
        focus_area_ == FocusArea::kTabSidebar) {
      FocusPage(tab);
    }
    SyncA26KeyboardForActivePage();
  }
  UpdateCrashNotice();
  UpdateFpsIndicator();
  UpdateStatusBar();
}

void BrowserWindow::ReloadTab(Tab* tab, bool ignore_cache) {
  CefRefPtr<CefBrowser> browser =
      tab && tab->client ? tab->client->browser() : nullptr;
  if (!browser) return;
  tab->reload = Tab::Reload{std::chrono::steady_clock::now(), ignore_cache};
  if (ignore_cache) {
    browser->ReloadIgnoreCache();
  } else {
    browser->Reload();
  }
}

void BrowserWindow::FocusPage(Tab& tab) {
  if (!tab.crashed) {
    if (tab.view) tab.view->RequestFocus();
    return;
  }
  // The page can no longer pass keys to the shell.
  UpdateCrashNotice();
  if (crash_notice_keys_) crash_notice_keys_->RequestFocus();
}

void BrowserWindow::FocusPageIfShown(Tab& tab) {
  if (tab.id == tabs_.active_id() && tab.id == tabs_.visible_id() &&
      mode_ == Mode::kNormal &&
      (focus_area_ == FocusArea::kWebView ||
       focus_area_ == FocusArea::kTabSidebar)) {
    FocusPage(tab);
  }
}

void BrowserWindow::OnClientPageCrashed(BrowserClient* client) {
  const auto index = IndexOfClient(client);
  if (!index || window_close_pending_) return;
  Tab& tab = tabs_[*index];
  tab.crashed = true;
  tab.focused_editable_node = false;
  tab.focused_editable_purpose = "text";
  tab.has_scroll_target = false;
  tab.scroll_target_is_pdf_viewport = false;
  if (native_context_menu_ && native_context_menu_->client == client) {
    CancelNativeContextMenu();
  }
  StopPageNativeHintsForClient(client);
  // A reload sent while the renderer was already dying is cancelled with it,
  // since the new page starts out in the same process. Send it again, once: a
  // page that crashes while loading has taken over and cleared this.
  constexpr auto kLostReload = std::chrono::seconds(5);
  if (const auto reload = std::exchange(tab.reload, std::nullopt);
      reload && std::chrono::steady_clock::now() - reload->sent < kLostReload) {
    // CEF does not navigate during this callback.
    CefPostTask(TID_UI, base::BindOnce(
        [](base::WeakPtr<BrowserWindow> self, uint64_t tab_id,
           bool ignore_cache) {
          if (!self) return;
          const auto found = self->tabs_.Find(tab_id);
          if (!found || !self->tabs_[*found].crashed) return;
          self->ReloadTab(&self->tabs_[*found], ignore_cache);
          self->tabs_[*found].reload.reset();
        }, weak_factory_.GetWeakPtr(), tab.id, reload->ignore_cache));
  }
  UpdateCrashNotice();
  FocusPageIfShown(tab);
}

void BrowserWindow::OnClientPageReplaced(BrowserClient* client) {
  const auto index = IndexOfClient(client);
  if (!index) return;
  Tab& tab = tabs_[*index];
  tab.reload.reset();
  if (!tab.crashed) return;
  tab.crashed = false;
  UpdateCrashNotice();
  FocusPageIfShown(tab);
}

void BrowserWindow::UpdateCrashNotice() {
  if (!crash_notice_overlay_ || !content_panel_ || !content_inner_panel_) return;
  const size_t shown = tabs_.visible_index();
  const bool crashed = shown < tabs_.size() && shown == tabs_.active_index() &&
                       tabs_[shown].crashed;
  const bool visible = crash_notice_visible_;
  // macOS puts an overlay on top when it appears, so do not cover an open
  // command line. Closing that comes back here.
  const bool show = crashed && (visible || mode_ == Mode::kNormal);
  if (show) {
    const CefRect outer = content_panel_->GetBounds();
    const CefRect inner = content_inner_panel_->GetBounds();
    crash_notice_overlay_->SetBounds(CefRect(outer.x + inner.x, 0, inner.width,
                                             inner.height));
    if (crash_notice_panel_->GetLayout()) crash_notice_panel_->Layout();
  }
  if (show == visible) return;
  crash_notice_visible_ = show;
  crash_notice_overlay_->SetVisible(show);
  if (!show) return;
  const auto raise = [](const CefRefPtr<CefOverlayController>& overlay,
                        bool shown) {
    if (!overlay || !shown) return;
    overlay->SetVisible(false);
    overlay->SetVisible(true);
  };
  raise(mode_indicator_overlay_, show_mode_indicator_);
  raise(fps_indicator_overlay_, show_fps_indicator_);
}

void BrowserWindow::ScheduleStateSave() {
  if (!window_ || window_close_pending_) return;
  state_dirty_ = true;
  if (state_save_pending_) return;
  // Bound the write rate during rapid navigation, without postponing the
  // save indefinitely or queuing a callback per keystroke.
  state_save_pending_ = CefPostDelayedTask(
      TID_UI, base::BindOnce(&BrowserWindow::FlushScheduledState,
                             weak_factory_.GetWeakPtr()),
      kTabStateSaveDelayMs);
}

void BrowserWindow::FlushScheduledState() {
  state_save_pending_ = false;
  if (window_ && !window_close_pending_ && state_dirty_) SaveState();
}

void BrowserWindow::ActivateRelative(int delta) {
  if (tabs_.empty()) {
    return;
  }
  const int count = static_cast<int>(tabs_.size());
  int next = static_cast<int>(tabs_.active_index()) + delta;
  next = (next % count + count) % count;
  ActivateTab(static_cast<size_t>(next));
}

bool BrowserWindow::ActivateRelativeAudible(int delta) {
  if (tabs_.empty() || delta == 0) {
    return false;
  }

  const size_t count = tabs_.size();
  const int direction = delta > 0 ? 1 : -1;
  for (size_t step = 1; step <= count; ++step) {
    const size_t offset = step % count;
    const size_t index = direction > 0
                             ? (tabs_.active_index() + offset) % count
                             : (tabs_.active_index() + count - offset) % count;
    if (tabs_[index].audible) {
      ActivateTab(index);
      return true;
    }
  }
  return false;
}

void BrowserWindow::ActivateFirstTab() {
  ActivateTab(0);
}

void BrowserWindow::ActivateLastTab() {
  if (!tabs_.empty()) {
    ActivateTab(tabs_.size() - 1);
  }
}

void BrowserWindow::ScheduleActivePageBlur() {
  CefRefPtr<CefBrowser> browser = ActiveBrowser();
  if (!browser) {
    return;
  }
  CefRefPtr<BrowserWindow> self = this;
  CefPostDelayedTask(TID_UI,
                     base::BindOnce(&BrowserWindow::BlurPageFocus, self,
                                    browser),
                     25);
}

void BrowserWindow::BlurPageFocus(CefRefPtr<CefBrowser> browser) {
  if (!browser || !browser->GetMainFrame()) {
    return;
  }
  browser->GetMainFrame()->ExecuteJavaScript(
      kBlurActiveElementScript, browser->GetMainFrame()->GetURL(), 0);
}

void BrowserWindow::ForwardKeyToActivePage(const CefKeyEvent& event) {
  if (CefRefPtr<CefBrowser> browser = ActiveBrowser()) {
    forwarding_key_to_page_ = true;
    browser->GetHost()->SendKeyEvent(event);
    if (IsEscapeKey(event)) {
      ScheduleActivePageBlur();
    }
    CefRefPtr<BrowserWindow> self = this;
    CefPostDelayedTask(TID_UI,
                       base::BindOnce(&BrowserWindow::ClearForwardingKeyGuard,
                                      self),
                       50);
  }
}

void BrowserWindow::ClearForwardingKeyGuard() {
  forwarding_key_to_page_ = false;
}

void BrowserWindow::ClearForwardingDevToolsKeyGuard() {
  forwarding_key_to_devtools_ = false;
}

void BrowserWindow::MoveActiveTab(int delta) {
  if (tabs_.size() < 2) {
    return;
  }
  const int count = static_cast<int>(tabs_.size());
  const int current = static_cast<int>(tabs_.active_index());
  const int next = (current + delta + count) % count;
  const size_t old_active_index = tabs_.active_index();
  const size_t new_active_index = static_cast<size_t>(next);
  if (tabs_[old_active_index].folder_id == tabs_[new_active_index].folder_id) {
    std::swap(tabs_[old_active_index].sidebar_sort_order,
              tabs_[new_active_index].sidebar_sort_order);
  }
  tabs_.Swap(old_active_index, new_active_index);
  SaveState();
  if (RefreshSidebar()) {
    Layout();
  }
  UpdateStatusBar();
}

bool BrowserWindow::MoveTabToIndex(size_t from, size_t to) {
  if (tabs_.empty() || from >= tabs_.size()) {
    return false;
  }
  to = std::min(to, tabs_.size() - 1);
  if (from == to) {
    return true;
  }

  // Only siblings in the crossed range exchange sidebar positions.
  const uint64_t folder_id = tabs_[from].folder_id;
  const size_t first = std::min(from, to), last = std::max(from, to);
  std::vector<uint64_t> orders;
  for (size_t i = first; i <= last; ++i) {
    if (tabs_[i].folder_id == folder_id) {
      orders.push_back(tabs_[i].sidebar_sort_order);
    }
  }
  tabs_.Move(from, to);
  std::sort(orders.begin(), orders.end());
  size_t next = 0;
  for (size_t i = first; i <= last; ++i) {
    if (tabs_[i].folder_id == folder_id) {
      tabs_[i].sidebar_sort_order = orders[next++];
    }
  }

  SaveState();
  if (RefreshSidebar()) {
    Layout();
  }
  UpdateStatusBar();
  return true;
}

void BrowserWindow::CloneActiveTab() {
  const std::string url = ActiveTabUrl();
  if (!url.empty()) {
    const std::string context = ActiveTab() ? ActiveTab()->context : std::string();
    AddTab(url, true, context);
  }
}

void BrowserWindow::CloseActiveTab(CloseFocus focus_after_close) {
  CloseTabAtIndex(tabs_.active_index(), focus_after_close);
}

void BrowserWindow::CloseTabAtIndex(size_t closing, CloseFocus focus_after_close) {
  if (tabs_.empty() || closing >= tabs_.size()) {
    return;
  }

  const bool closing_active = closing == tabs_.active_index();
  const bool closing_sidebar_selection =
      sidebar_selected_item_.type == SidebarItemType::kTab &&
      sidebar_selected_item_.id == tabs_[closing].id;
  if ((sidebar_visual_anchor_.type == SidebarItemType::kTab &&
       sidebar_visual_anchor_.id == tabs_[closing].id) ||
      closing_sidebar_selection) {
    sidebar_visual_anchor_ = {};
  }
  size_t closing_sidebar_entry = 0;
  if (closing_sidebar_selection) {
    size_t entry = 0;
    for (const SidebarDisplayRow& row : BuildSidebarDisplayRows()) {
      if (row.kind != SidebarRowKind::kEntry) {
        continue;
      }
      if (row.item == sidebar_selected_item_) {
        closing_sidebar_entry = entry;
        break;
      }
      ++entry;
    }
  }
  if (!tabs_[closing].url.empty() && tabs_[closing].context.empty()) {
    ClosingGroup().tabs.push_back({tabs_[closing], closing, closing_active});
  }

  Tab closing_tab = tabs_.Take(closing, focus_after_close == CloseFocus::kNextTab);
  CloseTabBackend(closing_tab);
  if (tabs_.empty()) {
    AddTab("about:blank", true);
    last_tab_close_placeholder_ = true;
    UpdateFpsIndicator();
    SaveState();
    RefreshSidebar();
    Layout();
    return;
  }

  if (closing_active) {
    RevealTabInSidebar(tabs_.active_index());
    if (tabs_.size() > kSidebarMaxRenderedRows && sidebar_spacer_) {
      tabs_.Hide();
      ScheduleActiveBrowserSync();
    } else {
      EnsureTabBrowser(tabs_.active_index());
      if (tabs_[tabs_.active_index()].view) {
        tabs_[tabs_.active_index()].view->SetVisible(true);
        content_inner_panel_->ReorderChildView(tabs_[tabs_.active_index()].view, -1);
      }
      tabs_.ShowSelected();
    }
  } else {
    if (closing_sidebar_selection) {
      std::vector<SidebarItemRef> remaining_items;
      sidebar_selected_item_ = {};
      for (const SidebarDisplayRow& row : BuildSidebarDisplayRows()) {
        if (row.kind == SidebarRowKind::kEntry) {
          remaining_items.push_back(row.item);
        }
      }
      if (!remaining_items.empty()) {
        const size_t target = closing_sidebar_entry > 0
                                  ? closing_sidebar_entry - 1
                                  : 0;
        sidebar_selected_item_ =
            remaining_items[std::min(target, remaining_items.size() - 1)];
      }
    }
  }
  UpdateFpsIndicator();
  UpdateStatusBar();
  // The visible BrowserView receives native keys even when the sidebar has
  // logical focus. Closing it removes that target; restore it just as
  // ApplyActiveBrowserSelection does, without changing the logical focus area.
  if (closing_active &&
      (focus_area_ == FocusArea::kWebView ||
       focus_area_ == FocusArea::kTabSidebar) &&
      tabs_[tabs_.active_index()].view) {
    FocusPage(tabs_[tabs_.active_index()]);
  }
  SaveState();
  if (closing_active && tabs_.size() > kSidebarMaxRenderedRows &&
      sidebar_spacer_) {
    const bool sidebar_hierarchy_changed = RefreshSidebar();
    if (sidebar_hierarchy_changed) {
      Layout();
    }
    if (content_inner_panel_ && content_inner_panel_->GetLayout()) {
      content_inner_panel_->Layout();
    }
    last_tab_close_placeholder_ = false;
    UpdateStatusBar();
    return;
  }
  if (!closing_active && tabs_.size() > kSidebarMaxRenderedRows &&
      sidebar_spacer_) {
    const bool sidebar_hierarchy_changed = RefreshSidebar();
    if (sidebar_hierarchy_changed) {
      Layout();
    }
    last_tab_close_placeholder_ = false;
    UpdateStatusBar();
    return;
  }
  const bool sidebar_hierarchy_changed = RefreshSidebar();
  if (closing_active || sidebar_hierarchy_changed) {
    Layout();
  }
  last_tab_close_placeholder_ = false;
  UpdateStatusBar();
}

void BrowserWindow::CloseTabBackend(Tab& tab) {
  if (tab.activity_deadline != ActivityTime{}) {
    activity_expirations_.erase({tab.activity_deadline, tab.id});
  }
  CancelPageCommand(tab.id);
  if (auto it = request_contexts_.find(tab.context); it != request_contexts_.end()) {
    it->second.waiting.erase(tab.id);
  }
  if (tab.id != 0 && tab.id == devtools_opener_tab_id_) {
    CloseDevTools();
  }
  if (tab.view) {
    tab.view->SetVisible(false);
    if (content_inner_panel_) {
      content_inner_panel_->RemoveChildView(tab.view);
    }
  }
  if (tab.client) {
    // A detached client reports nothing more, not even its close.
    CancelMediaPermissionRequestsForClient(tab.client.get());
    tab.client->DetachOwner();
  }
  tab.view = nullptr;
  tab.client = nullptr;
}

void BrowserWindow::CloseTabsInDeletedSidebarFolders(
    const std::unordered_set<uint64_t>& folder_ids) {
  if (folder_ids.empty() || tabs_.empty()) {
    return;
  }

  const uint64_t old_active_id = tabs_.active_id();
  bulk_tab_update_ = true;
  auto removed = tabs_.TakeIf([&](const Tab& tab) {
    return folder_ids.contains(tab.folder_id);
  });
  // Preserve undo order and the original index for each removed tab.
  for (auto it = removed.rbegin(); it != removed.rend(); ++it) {
    Tab& tab = it->tab;
    if (!tab.url.empty() && tab.context.empty()) {
      ClosingGroup().tabs.push_back({tab, it->index, tab.id == old_active_id});
    }
    CloseTabBackend(tab);
  }

  if (tabs_.empty()) {
    InsertTab({.url = "about:blank", .folder_id = current_sidebar_folder_id_},
              0, true);
    last_tab_close_placeholder_ = true;
  } else if (tabs_.active_id() != old_active_id ||
             tabs_.visible_index() != tabs_.active_index()) {
    ScheduleActiveBrowserSync();
  }
  bulk_tab_update_ = false;
  UpdateFpsIndicator();
  UpdateStatusBar();
}

void BrowserWindow::QuitBrowser() {
  if (window_close_pending_) {
    return;
  }
  if (window_) {
    window_->Close();
  } else {
    CefQuitMessageLoop();
  }
}

BrowserWindow::ClosedGroup& BrowserWindow::ClosingGroup() {
  if (!closing_together_ || closed_groups_.empty()) {
    closed_groups_.emplace_back();
    reopened_groups_.clear();
  }
  return closed_groups_.back();
}

void BrowserWindow::UndoCloseTab() {
  if (closed_groups_.empty()) {
    std::cerr << "vimbrowser: undo-close-tab ignored; stack empty" << std::endl;
    return;
  }
  ClosedGroup group = std::move(closed_groups_.back());
  closed_groups_.pop_back();
  std::vector<SidebarItemRef> reopened;
  std::unordered_set<uint64_t> folder_ids;
  for (const SidebarFolder& folder : group.folders) folder_ids.insert(folder.id);
  for (SidebarFolder& folder : group.folders) {
    if (FindSidebarFolder(folder.id)) continue;
    if (!folder_ids.contains(folder.parent_id)) {
      if (!SidebarFolderExists(folder.parent_id)) folder.parent_id = 0;
      reopened.push_back({SidebarItemType::kFolder, folder.id});
    }
    persisted_.sidebar_folders.push_back(std::move(folder));
  }

  // The last one closed comes back first, so every index is right again.
  std::reverse(group.tabs.begin(), group.tabs.end());
  const bool single = group.tabs.size() == 1 && group.folders.empty();
  uint64_t activate = 0;
  bulk_tab_update_ = !single;
  for (ClosedTab& closed : group.tabs) {
    SavedTab& tab = closed.tab;
    tab.id = 0;
    const bool in_group = folder_ids.contains(tab.folder_id);
    uint64_t id = 0;
    if (last_tab_close_placeholder_ && tabs_.size() == 1 && tabs_[0].client &&
        tabs_[0].client->browser()) {
      // The empty page that stood in for the last closed tab.
      last_tab_close_placeholder_ = false;
      if (!SidebarFolderExists(tab.folder_id)) tab.folder_id = 0;
      if (!tab.sidebar_sort_order) {
        tab.sidebar_sort_order = NextSidebarSortOrder(tab.folder_id);
      }
      Tab& placeholder = tabs_[0];
      id = tab.id = placeholder.id;
      static_cast<SavedTab&>(placeholder) = tab;
      placeholder.client->browser()->GetMainFrame()->LoadURL(tab.url);
      activate = id;
    } else {
      const size_t index = std::min(closed.index, tabs_.size());
      InsertTab(std::move(tab), index, single, /*defer_load=*/!single);
      id = tabs_[index].id;
      if (closed.active) activate = id;
    }
    if (!in_group) reopened.push_back({SidebarItemType::kTab, id});
  }
  bulk_tab_update_ = false;

  sidebar_search_highlights_visible_ = false;
  sidebar_visual_anchor_ = {};
  if (const auto index = tabs_.Find(activate)) ActivateTab(*index);
  if (!reopened.empty() && !single) {
    sidebar_selected_item_ = reopened.front();
    current_sidebar_folder_id_ = SidebarItemFolder(sidebar_selected_item_);
  } else if (single) {
    RevealTabInSidebar(tabs_.active_index());
  }
  reopened_groups_.push_back(std::move(reopened));
  SaveState();
  RefreshSidebar();
  Layout();
  UpdateStatusBar();
}

void BrowserWindow::RedoCloseTab() {
  if (reopened_groups_.empty()) return;
  std::vector<SidebarItemRef> items = std::move(reopened_groups_.back());
  reopened_groups_.pop_back();
  std::erase_if(items, [&](const SidebarItemRef& item) {
    return item.type == SidebarItemType::kFolder ? !FindSidebarFolder(item.id)
                                                 : !tabs_.Find(item.id);
  });
  if (!items.empty()) CloseSidebarItems(items);
}

CefRefPtr<CefBrowser> BrowserWindow::BrowserForTabId(uint64_t tab_id,
                                                     std::string* error,
                                                     size_t* index_out) const {
  std::optional<size_t> index = tabs_.Find(tab_id);
  if (!index) {
    if (error) {
      *error = "ERR no such tabid\n";
    }
    return nullptr;
  }
  if (index_out) {
    *index_out = *index;
  }
  const Tab& tab = tabs_[*index];
  CefRefPtr<CefBrowser> browser = tab.client ? tab.client->browser() : nullptr;
  if (!browser) {
    if (error) {
      *error = "ERR tab has no browser\n";
    }
    return nullptr;
  }
  return browser;
}


}  // namespace vimbrowser
