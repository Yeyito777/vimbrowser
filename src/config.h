#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vimbrowser {

inline constexpr size_t kMaxOpenHistoryEntries = 1000;

struct Config {
  std::vector<std::string> explicit_initial_urls;
  std::string profile_dir;
  std::string cache_path;
  std::string state_path;
  std::string dwm_save_argv;
  int remote_debugging_port = 0;
  bool disable_gpu = false;
  bool explicit_profile_dir = false;
  std::optional<bool> shader_enabled;
  bool a26_shell = false;
};

struct SavedSidebarFolder {
  uint64_t id = 0;
  uint64_t parent_id = 0;
  uint64_t sort_order = 0;
  std::string name;
  bool pinned = false;
  bool expanded = false;
};

// Session identity and storage context travel together, including while a
// restored tab has no renderer. Zero id and sort order request allocation.
struct SavedTab {
  std::string url;
  uint64_t id = 0;
  uint64_t folder_id = 0;
  uint64_t sidebar_sort_order = 0;
  bool pinned = false;
  std::string context;
  bool starred = false;

  bool operator==(const SavedTab&) const = default;
};

// Large session data moves straight into the window. The writer borrows this
// data and the tab strip in place, including tabs that have no renderer.
struct SessionData {
  std::vector<SavedSidebarFolder> sidebar_folders;
  std::vector<std::string> open_history;
  std::map<std::string, std::vector<std::string>> search_history;
  std::map<std::string, uint32_t> media_permission_grants;
  std::map<std::string, uint32_t> media_permission_denials;
};

struct SessionOptions {
  size_t active_index = 0;
  // Zero is reserved to represent an exhausted uint64_t id namespace.
  uint64_t next_tab_id = 1;
  uint64_t sidebar_folder_id = 0;
  uint64_t next_sidebar_folder_id = 1;
  bool show_mode_indicator = true;
  bool show_fps_indicator = false;
  bool show_statusline = true;
  bool shader_enabled = true;
  // Folders open in place, or replace the list with their contents.
  bool sidebar_tree = true;
  // Empty is the default, "right".
  std::string sidebar_marks;
};

struct AppState : SessionData, SessionOptions {
  std::vector<SavedTab> tabs;
};

// Only the browser process constructs this, after acquiring its profile.
// The window consumes it exactly once when CEF is ready.
struct WindowSession {
  AppState state;
  std::string state_path;
  std::string dwm_save_argv;
  std::string root_cache_path;
  bool a26_shell = false;
};

struct SearchEngine {
  std::string name;
  std::string url_template;
};

Config ParseConfig(int argc, char* argv[]);
WindowSession LoadSession(const Config& config);
bool IsValidRequestContextName(std::string_view name);
std::string DefaultStatePath();
AppState ReadAppState(const std::string& state_path);
bool WriteSession(const std::string& path, const SessionOptions& options,
                  const SessionData& data, size_t count,
                  const std::function<const SavedTab&(size_t)>& tab_at);
bool WriteAppState(const std::string& state_path, const AppState& state);
std::string ResolveUrlOrSearch(std::string input);
const std::vector<SearchEngine>& SearchEngines();
const SearchEngine* FindSearchEngine(std::string_view name);
std::string ResolveSearchEngineUrl(std::string_view name, std::string_view query);
const std::string& ChatgptAutosendToken();
std::string DisplayUrl(std::string url);

}  // namespace vimbrowser
