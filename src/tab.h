#pragma once

#include <chrono>
#include <cstdint>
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
  bool deferred_load = false;
  // Trusted automation can create user-gesture popups too. Keep them in the
  // background until this tab is explicitly activated again by the user/IPC.
  bool automation_popup_background = false;
  // Transient IPC activity only: never persisted or granted to restored tabs.
  std::chrono::steady_clock::time_point activity_deadline{};
  bool activity_applied = false;
  bool activity_timer_pending = false;
  uint64_t activity_timer_generation = 0;
  bool audible = false;
  bool focused_editable_node = false;
  std::string focused_editable_purpose = "text";
  std::string title;
  bool is_loading = false;
  bool can_go_back = false;
  bool can_go_forward = false;
  bool has_scroll_target = false;
  int scroll_target_x = 0;
  int scroll_target_y = 0;
  bool scroll_target_is_page = true;
  bool scroll_target_is_pdf_viewport = false;
};

}  // namespace vimbrowser
