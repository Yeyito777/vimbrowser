#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "browser_client.h"
#include "config.h"
#include "include/views/cef_browser_view.h"

namespace vimbrowser {

struct Tab : SavedTab {
  explicit Tab(SavedTab saved) : SavedTab(std::move(saved)) {}
  Tab(Tab&&) noexcept = default;
  Tab& operator=(Tab&&) noexcept = default;

  CefRefPtr<BrowserClient> client;
  CefRefPtr<CefBrowserView> view;
  // Trusted automation can create user-gesture popups too. Keep them in the
  // background until this tab is explicitly activated again by the user/IPC.
  bool automation_popup_background = false;
  // A page chose the address that is still to be loaded.
  bool url_from_page = false;
  // Transient IPC activity only: never persisted or granted to restored tabs.
  std::chrono::steady_clock::time_point activity_deadline{};
  bool activity_applied = false;
  bool audible = false;
  bool focused_editable_node = false;
  std::string focused_editable_purpose = "text";
  std::string title;
  bool is_loading = false;
  bool can_go_back = false;
  bool can_go_forward = false;
  // The renderer of the page died and nothing has replaced it yet.
  bool crashed = false;
  // The last reload, until a page takes over.
  struct Reload {
    std::chrono::steady_clock::time_point sent;
    bool ignore_cache;
  };
  std::optional<Reload> reload;
  bool has_scroll_target = false;
  int scroll_target_x = 0;
  int scroll_target_y = 0;
  bool scroll_target_is_page = true;
  bool scroll_target_is_pdf_viewport = false;
};

}  // namespace vimbrowser
