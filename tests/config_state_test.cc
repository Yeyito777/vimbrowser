#include "config.h"

#include <csignal>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace {

void Expect(bool condition, const std::string& message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

std::vector<uint64_t> Ids(const vimbrowser::AppState& state) {
  std::vector<uint64_t> ids;
  for (const auto& tab : state.tabs) {
    ids.push_back(tab.id);
  }
  return ids;
}

void TestPersistentTabIdRoundTrip(const std::filesystem::path& state_path) {
  vimbrowser::AppState written;
  // Deliberately nonsequential after closing and reordering tabs.
  written.tabs = {{"https://three.example/", 30, 3, 300, true, ""},
                  {"https://one.example/", 10, 1, 100, false, "fixture-a"},
                  {"https://two.example/", 20, 2, 200, true, "fixture-b"}};
  written.open_history = {"foo", "bar"};
  written.search_history["gh"] = {"test"};
  written.media_permission_grants["https://one.example"] = 1;
  written.media_permission_denials["https://two.example"] = 2;
  written.shader_enabled = false;
  written.show_fps_indicator = true;
  written.active_index = 1;
  // The allocator can be higher than every live tab after higher-id tabs close.
  written.next_tab_id = 91;

  vimbrowser::WriteAppState(state_path.string(), written);
  const vimbrowser::AppState read =
      vimbrowser::ReadAppState(state_path.string());

  Expect(read.tabs == written.tabs, "tab records changed during state round trip");
  Expect(read.open_history == written.open_history &&
         read.search_history == written.search_history &&
         read.media_permission_grants == written.media_permission_grants &&
         read.media_permission_denials == written.media_permission_denials,
         "history or permissions changed during state round trip");
  Expect(read.active_index == written.active_index,
         "active tab changed during state round trip");
  Expect(read.next_tab_id == written.next_tab_id,
         "persistent tab allocator changed during state round trip");
}

void TestConfigRestoresIdsAndAllocatesExplicitUrls(
    const std::filesystem::path& state_path,
    const std::filesystem::path& cache_path) {
  std::vector<std::string> arguments = {
      "vimbrowser-config-state-test", "--cache-path", cache_path.string(),
      "--vimbrowser-state-path", state_path.string(),
      "https://new.example/"};
  std::vector<char*> argv;
  argv.reserve(arguments.size());
  for (std::string& argument : arguments) {
    argv.push_back(argument.data());
  }

  const vimbrowser::Config config =
      vimbrowser::ParseConfig(static_cast<int>(argv.size()), argv.data());
  const auto session = vimbrowser::LoadSession(config);
  const auto& state = session.state;
  Expect(state.tabs.size() == 4 && state.active_index == 3,
         "explicit URL was not appended and selected");
  Expect(Ids(state) == std::vector<uint64_t>{30, 10, 20, 0},
         "config did not preserve restored IDs and reserve a fresh one");
  Expect(state.tabs[0].context.empty() && state.tabs[1].context == "fixture-a" &&
         state.tabs[2].context == "fixture-b" &&
         state.tabs[3] == vimbrowser::SavedTab{"https://new.example/"},
         "config lost context identity or assigned the URL to the wrong context");
  Expect(state.next_tab_id == 91 && !state.shader_enabled && state.show_fps_indicator,
         "config lost settings or allocator");
  Expect(state.open_history.size() == 2 && state.search_history.size() == 1 &&
         state.media_permission_grants.size() == 1 &&
         state.media_permission_denials.size() == 1,
         "window lost non-tab state");
  auto override = config;
  override.shader_enabled = true;
  override.explicit_initial_urls.clear();
  const auto resumed = vimbrowser::LoadSession(override);
  Expect(resumed.state.shader_enabled && resumed.state.active_index == 1,
         "explicit shader override or saved selection lost");
}

void TestFreshProfile(const std::filesystem::path& state_path) {
  vimbrowser::Config config;
  config.state_path = state_path.string();
  auto state = vimbrowser::LoadSession(config).state;
  Expect(state.tabs.size() == 1 && state.tabs.front().url == "https://example.com" &&
         state.active_index == 0, "unexpected default session");
  config.explicit_initial_urls = {"https://first.example/", "https://second.example/"};
  state = vimbrowser::LoadSession(config).state;
  Expect(state.tabs.size() == 2 && state.active_index == 0 &&
         state.tabs.front().url == config.explicit_initial_urls.front(),
         "fresh profile should select first argument");
}

void TestLegacyStateMigration(const std::filesystem::path& state_path) {
  {
    std::ofstream file(state_path, std::ios::trunc);
    file << "active=1\n"
         << "tab=https://legacy-one.example/\n"
         << "tab=https://legacy-two.example/\n";
  }

  const vimbrowser::AppState read =
      vimbrowser::ReadAppState(state_path.string());
  Expect(Ids(read) == std::vector<uint64_t>{0, 0},
              "legacy tabs should request fresh persistent IDs");
  Expect(read.next_tab_id == 1,
         "legacy state should start the persistent allocator at one");
}

void TestMalformedIdsAreRepaired(const std::filesystem::path& state_path) {
  {
    std::ofstream file(state_path, std::ios::trunc);
    file << "next_tab_id=2\n"
         << "tab=https://first.example/\n"
         << "tab_id=9\n"
         << "tab=https://duplicate.example/\n"
         << "tab_id=9\n"
         << "tab=https://third.example/\n"
         << "tab_id=3\n";
  }

  const vimbrowser::AppState read =
      vimbrowser::ReadAppState(state_path.string());
  Expect(Ids(read) == std::vector<uint64_t>{9, 0, 3},
              "duplicate tab ID was not rejected deterministically");
  Expect(read.next_tab_id == 10,
         "stale allocator was not advanced beyond restored IDs");
}

void TestAllocatorExhaustionSentinel(const std::filesystem::path& state_path) {
  {
    std::ofstream file(state_path, std::ios::trunc);
    file << "next_tab_id=1\n"
         << "tab=https://last.example/\n"
         << "tab_id=" << std::numeric_limits<uint64_t>::max() << '\n';
  }

  const vimbrowser::AppState read =
      vimbrowser::ReadAppState(state_path.string());
  Expect(read.next_tab_id == 0,
         "uint64_t exhaustion must use the zero allocator sentinel");
}

void TestMoreThan200MixedContexts(const std::filesystem::path& path) {
  vimbrowser::AppState written;
  for (uint64_t i = 0; i < 223; ++i) {
    written.tabs.push_back({"https://fixture.invalid/" + std::to_string(i),
                            400 + i, 0, i * 1024 + 1, i % 2 == 0,
                            i % 10 == 0 ? "fixture-isolated" : ""});
  }
  written.active_index = 222;
  written.next_tab_id = 700;
  vimbrowser::WriteAppState(path.string(), written);
  const auto read = vimbrowser::ReadAppState(path.string());
  Expect(read.tabs == written.tabs && read.active_index == 222 &&
         read.next_tab_id == 700,
         "223 mixed-context tabs failed exact round trip");
  std::ofstream file(path, std::ios::trunc);
  file << "tab=https://safe.invalid/\ntab_id=1\ncontext_tab=../unsafe\t2\t0\t0\toff\thttps://isolated.invalid/\n";
  file.close();
  const auto invalid = vimbrowser::ReadAppState(path.string());
  Expect(invalid.tabs.size() == 1 && invalid.tabs[0].context.empty(),
         "malformed context record must not fall back to global context");
}

void TestLargeSessionRecords(const std::filesystem::path& path) {
  constexpr uint64_t last = std::numeric_limits<uint64_t>::max();
  vimbrowser::AppState state;
  const std::string escaped = "a\tb\nc\rd\\e\\";
  const std::string large = std::string(70000, 'x') + escaped +
                            std::string(70000, 'y');
  state.tabs = {{"data:text/plain," + large, last, 1, last, true, "work"},
                {"https://second.example/", 2}};
  state.next_tab_id = 0;
  state.sidebar_folders.push_back({1, 0, last, escaped, true});
  for (size_t i = 0; i < vimbrowser::kMaxOpenHistoryEntries + 3; ++i) {
    state.open_history.push_back(escaped + std::to_string(i));
  }
  state.search_history["gh"] = state.open_history;
  Expect(vimbrowser::WriteAppState(path.string(), state), "save large records");
  std::ifstream file(path);
  const std::string bytes{std::istreambuf_iterator<char>(file), {}};
  Expect(bytes.find("folder=1\t0\t18446744073709551615\ta\\tb\\nc\\rd\\\\e\\\\\n"
                    "folder_pinned=1\n") != std::string::npos,
         "folder escaping or numeric representation changed");
  const auto restored = vimbrowser::ReadAppState(path.string());
  Expect(restored.tabs == state.tabs && restored.next_tab_id == 0,
         "tab split across output buffers did not round trip");
  Expect(restored.sidebar_folders.size() == 1 &&
             restored.sidebar_folders[0].name == escaped &&
             restored.sidebar_folders[0].pinned,
         "escaped folder did not round trip");
  const auto& history = restored.open_history;
  Expect(history.size() == vimbrowser::kMaxOpenHistoryEntries &&
             history.front() == state.open_history[3] &&
             history.back() == state.open_history.back() &&
             restored.search_history.at("gh") == history,
         "session must keep the most recent entries in order");
}

void TestFailedWritePreservesPreviousSession(const std::filesystem::path& path) {
  vimbrowser::AppState original;
  original.tabs.push_back({.url = "https://saved.example", .id = 1});
  original.next_tab_id = 2;
  Expect(vimbrowser::WriteAppState(path.string(), original), "initial save");

  // Force a short write in the child only, including on a root-owned CI box.
  const pid_t child = fork();
  Expect(child >= 0, "fork");
  if (child == 0) {
    std::signal(SIGXFSZ, SIG_IGN);
    const rlimit limit{16, 16};
    if (setrlimit(RLIMIT_FSIZE, &limit) != 0) _exit(2);
    original.tabs[0].url = "https://new.example/" + std::string(70000, 'x');
    _exit(vimbrowser::WriteAppState(path.string(), original) ? 1 : 0);
  }
  int status = 0;
  Expect(waitpid(child, &status, 0) == child && WIFEXITED(status) &&
             WEXITSTATUS(status) == 0,
         "short write must be reported");
  Expect(vimbrowser::ReadAppState(path.string()).tabs == original.tabs,
         "short write must preserve last saved session");
  for (const auto& file : std::filesystem::directory_iterator(path.parent_path())) {
    Expect(!file.path().filename().string().starts_with("state.tmp."),
           "failed temporary file left behind");
  }

  // POSIX rename cannot replace a directory with a file. A fallback must
  // never unlink the destination, even if that destination happens to be empty.
  const auto directory = path.parent_path() / "directory";
  std::filesystem::create_directory(directory);
  Expect(!vimbrowser::WriteAppState(directory.string(), original) &&
             std::filesystem::is_directory(directory),
         "rename error must preserve the destination");
}

void TestTransientTabMapping(const std::filesystem::path& path) {
  vimbrowser::AppState state;
  state.tabs = {{.url = "https://one.example", .id = 1}, {},
                {.url = "https://two.example", .id = 3, .context = "work"}, {}};
  state.active_index = 3;
  state.next_tab_id = 5;
  Expect(vimbrowser::WriteAppState(path.string(), state), "write transient tabs");
  const auto loaded = vimbrowser::ReadAppState(path.string());
  Expect(loaded.tabs.size() == 2 && loaded.active_index == 1 &&
             loaded.tabs[1].id == 3 && loaded.tabs[1].context == "work",
         "active index must follow the saved tab order");
}

void TestSidebarRecords(const std::filesystem::path& path) {
  vimbrowser::AppState state;
  state.sidebar_folders = {{1, 0, 5, "Open", true, true}, {2, 1, 6, "Closed"}};
  state.tabs = {{.url = "https://one.example", .id = 1, .starred = true},
                {.url = "https://two.example", .id = 2},
                {.url = "https://three.example", .id = 3, .context = "work",
                 .starred = true}};
  state.next_tab_id = 4;
  const auto lines = [&] {
    std::ifstream file(path);
    return std::string{std::istreambuf_iterator<char>(file), {}};
  };
  Expect(vimbrowser::WriteAppState(path.string(), state), "write sidebar state");
  Expect(lines().find("sidebar_") == std::string::npos ||
             (lines().find("sidebar_folders=") == std::string::npos &&
              lines().find("sidebar_marks=") == std::string::npos),
         "the default view must not add records");
  auto loaded = vimbrowser::ReadAppState(path.string());
  Expect(loaded.tabs == state.tabs, "stars must stay with their tabs");
  Expect(loaded.sidebar_folders.size() == 2 &&
             loaded.sidebar_folders[0].expanded &&
             loaded.sidebar_folders[0].pinned &&
             !loaded.sidebar_folders[1].expanded,
         "open folders must round trip");
  Expect(loaded.sidebar_tree && loaded.sidebar_marks.empty(), "default view");

  state.sidebar_tree = false;
  state.sidebar_marks = "before";
  Expect(vimbrowser::WriteAppState(path.string(), state), "write sidebar view");
  loaded = vimbrowser::ReadAppState(path.string());
  Expect(!loaded.sidebar_tree && loaded.sidebar_marks == "before",
         "sidebar view must round trip");

  // A session written before folders could open in place.
  std::ofstream(path, std::ios::trunc)
      << "folder=1\t0\t5\tOld\nfolder_pinned=1\nfolder_open=7\n"
      << "tab=https://one.example\ntab_id=1\ntab_folder=1\n";
  loaded = vimbrowser::ReadAppState(path.string());
  Expect(loaded.sidebar_tree && loaded.sidebar_folders.size() == 1 &&
             !loaded.sidebar_folders[0].expanded && !loaded.tabs[0].starred,
         "older sessions start with closed folders");
}

}  // namespace

int main() {
  const std::filesystem::path root =
      std::filesystem::temp_directory_path() /
      ("vimbrowser-config-state-test-" + std::to_string(getpid()));
  const std::filesystem::path state_path = root / "state";
  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  std::filesystem::create_directories(root);

  try {
    TestFreshProfile(state_path);
    TestPersistentTabIdRoundTrip(state_path);
    TestConfigRestoresIdsAndAllocatesExplicitUrls(state_path, root / "cache");
    TestLegacyStateMigration(state_path);
    TestMalformedIdsAreRepaired(state_path);
    TestAllocatorExhaustionSentinel(state_path);
    TestMoreThan200MixedContexts(state_path);
    TestTransientTabMapping(state_path);
    TestLargeSessionRecords(state_path);
    TestSidebarRecords(state_path);
    TestFailedWritePreservesPreviousSession(state_path);
  } catch (const std::exception& error) {
    std::cerr << "vimbrowser config state test failed: " << error.what()
              << '\n';
    std::filesystem::remove_all(root, ec);
    return 1;
  }

  std::filesystem::remove_all(root, ec);
  return 0;
}
