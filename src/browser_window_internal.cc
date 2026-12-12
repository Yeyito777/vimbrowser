#include "browser_window_internal.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <limits>
#include <sstream>
#include <unordered_set>
#include <utility>

#include "config.h"
#include "include/base/cef_callback.h"
#include "include/cef_app.h"
#include "include/cef_browser.h"
#include "include/cef_color_ids.h"
#include "include/cef_cookie.h"
#include "include/cef_devtools_message_observer.h"
#include "include/cef_navigation_entry.h"
#include "include/cef_parser.h"
#include "include/cef_process_message.h"
#include "include/cef_request.h"
#include "include/cef_response.h"
#include "include/cef_string_visitor.h"
#include "include/cef_urlrequest.h"
#include "include/cef_values.h"
#include "include/views/cef_button.h"
#include "include/wrapper/cef_closure_task.h"
#include "ipc_server.h"
#include "shortcuts.h"
#include "theme.h"

namespace vimbrowser {

size_t IndexAfterVectorMove(size_t index, size_t from, size_t to) {
  if (index == from) {
    return to;
  }
  if (from < to) {
    return (index > from && index <= to) ? index - 1 : index;
  }
  return (index >= to && index < from) ? index + 1 : index;
}

bool InIdRange(int id, int base, int count) {
  return id >= base && id < base + count;
}

void StyleTextfield(CefRefPtr<CefTextfield> field, cef_color_t text,
                    cef_color_t background,
                    const CefString &font) {
  if (!field) {
    return;
  }
  field->SetReadOnly(true);
  field->SetFocusable(false);
  field->SetFontList(font);
  field->SetBackgroundColor(background);
  field->SetTextColor(text);
  field->SetSelectionTextColor(theme::kText);
  field->SetSelectionBackgroundColor(theme::kSelectionBg);
}

void StyleCommandField(CefRefPtr<CefTextfield> field) {
  if (!field) {
    return;
  }
  // The command line is a real focused native textfield. We intercept modeled
  // input in BrowserWindow, while the textfield owns native editing and all
  // text/caret/selection painting. This keeps the insertion caret in Chromium's
  // renderer instead of using an overlay that can drift or fail to erase.
  field->SetReadOnly(false);
  field->SetFocusable(true);
  field->SetFontList("monospace, 13px");
  field->SetBackgroundColor(theme::kTransparent);
  // Chromium colors the insertion caret from the default text color. Keep that
  // cyan, then apply per-range colors for the actual glyphs below.
  field->SetTextColor(theme::kVimNormal);
  field->SetSelectionTextColor(theme::kAppBg);
  field->SetSelectionBackgroundColor(theme::kVimNormal);
}

const std::vector<CompletionItem> &CommandList() {
  static const std::vector<CompletionItem> commands = {
      {":open", "open URL/search in current tab"},
      {":tab-focus", "focus tab by number/title/url"},
      {":folder-create", "create a folder in the current sidebar folder"},
      {":folder-move", "move selected sidebar items to a folder"},
      {":folder-rename", "rename the selected sidebar folder"},
      {":mspdf", "download the current MuseScore score as a PDF"},
      {":test", "open deterministic internal test fixtures"},
      {":shader", "toggle native page color shader"},
      {":showmode", "toggle top-right vim mode display"},
      {":showfps", "toggle current page fps display"},
      {":showstatusline", "toggle bottom statusline display"},
      {":noh", "clear page search highlights"},
  };
  return commands;
}

const std::vector<CompletionItem> &OnOffArgList() {
  static const std::vector<CompletionItem> args = {
      {"off", "turn off"},
      {"on", "turn on"},
  };
  return args;
}

const std::vector<CompletionItem> &OpenArgList() {
  static const std::vector<CompletionItem> args = {
      {"-t", "open in a new tab"},
      {"tab", "open in a new tab"},
  };
  return args;
}

const std::vector<CompletionItem> &TestArgList() {
  static const std::vector<CompletionItem> args = {
      {"permission-modal", "show a mock media permission prompt"},
  };
  return args;
}

bool CommandTakesArguments(const std::string &command) {
  return command == ":open" || command == ":tab-focus" ||
         command == ":folder-create" || command == ":folder-move" ||
         command == ":folder-rename" || command == ":shader" ||
         command == ":showmode" || command == ":showfps" ||
         command == ":showstatusline" || command == ":test";
}

bool IsRawKeyDown(const CefKeyEvent &event) {
  return event.type == KEYEVENT_RAWKEYDOWN;
}

bool IsCharEvent(const CefKeyEvent &event) {
  return event.type == KEYEVENT_CHAR;
}

bool IsPrintableAscii(char16_t c) { return c >= 0x20 && c <= 0x7e; }

namespace {

bool IsModifierKeyEvent(const CefKeyEvent &event) {
  // A modifier's own key-down event does not necessarily include that modifier
  // in |event.modifiers|. In particular, Super_L arrives as VKEY_LWIN (0x5B),
  // whose numeric value happens to equal ASCII '['. Without identifying the
  // physical modifier first, PlainKeyChar() treats a standalone Super press as
  // the sidebar's previous-audible-tab binding.
  switch (event.windows_key_code) {
  case 0x10: // VKEY_SHIFT
  case 0x11: // VKEY_CONTROL
  case 0x12: // VKEY_MENU (Alt)
  case 0x5B: // VKEY_LWIN / VKEY_COMMAND
  case 0x5C: // VKEY_RWIN
  case 0xA0: // VKEY_LSHIFT
  case 0xA1: // VKEY_RSHIFT
  case 0xA2: // VKEY_LCONTROL
  case 0xA3: // VKEY_RCONTROL
  case 0xA4: // VKEY_LMENU
  case 0xA5: // VKEY_RMENU
    return true;
  default:
    return false;
  }
}

} // namespace

bool IsPlain(const CefKeyEvent &event) {
  return !IsModifierKeyEvent(event) &&
         !(event.modifiers & EVENTFLAG_CONTROL_DOWN) &&
         !(event.modifiers & EVENTFLAG_ALT_DOWN) &&
         !(event.modifiers & EVENTFLAG_COMMAND_DOWN) &&
         !(event.modifiers & EVENTFLAG_ALTGR_DOWN);
}

bool HasOnlyControlModifier(const CefKeyEvent &event) {
  return (event.modifiers & EVENTFLAG_CONTROL_DOWN) &&
         !(event.modifiers & EVENTFLAG_SHIFT_DOWN) &&
         !(event.modifiers & EVENTFLAG_ALT_DOWN) &&
         !(event.modifiers & EVENTFLAG_COMMAND_DOWN);
}

bool IsSpaceKey(const CefKeyEvent &event) {
  return event.windows_key_code == 0x20 || event.character == 0x20 ||
         event.unmodified_character == 0x20;
}

bool IsPlainPrintableKey(const CefKeyEvent &event) {
  const char16_t c =
      event.character ? event.character : event.unmodified_character;
  return IsPlain(event) && IsPrintableAscii(c);
}

bool IsPlainLetterKey(const CefKeyEvent &event, char key) {
  if (!IsPlain(event)) {
    return false;
  }
  const char lower =
      static_cast<char>(std::tolower(static_cast<unsigned char>(key)));
  const char upper =
      static_cast<char>(std::toupper(static_cast<unsigned char>(key)));
  const char16_t c =
      event.character ? event.character : event.unmodified_character;
  return event.windows_key_code == upper || event.windows_key_code == lower ||
         c == upper || c == lower;
}

char LowerAsciiChar(char c) {
  return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

char PlainKeyChar(const CefKeyEvent &event) {
  if (!IsPlain(event)) {
    return 0;
  }
  const char16_t c =
      event.character ? event.character : event.unmodified_character;
  if (IsPrintableAscii(c)) {
    return static_cast<char>(c);
  }
  if (event.windows_key_code >= 'A' && event.windows_key_code <= 'Z') {
    const bool shift = event.modifiers & EVENTFLAG_SHIFT_DOWN;
    return static_cast<char>(shift ? event.windows_key_code
                                   : std::tolower(event.windows_key_code));
  }
  if (event.modifiers & EVENTFLAG_SHIFT_DOWN) {
    switch (event.windows_key_code) {
    case '1':
      return '!';
    case '2':
      return '@';
    case '3':
      return '#';
    case '4':
      return '$';
    case '5':
      return '%';
    case '6':
      return '^';
    case '7':
      return '&';
    case '8':
      return '*';
    case '9':
      return '(';
    case '0':
      return ')';
    case '-':
      return '_';
    case '=':
      return '+';
    case '[':
      return '{';
    case ']':
      return '}';
    case '\\':
      return '|';
    case ';':
      return ':';
    case '\'':
      return '"';
    case ',':
      return '<';
    case '.':
      return '>';
    case '/':
      return '?';
    case '`':
      return '~';
    }
  }
  if (event.windows_key_code >= 0x20 && event.windows_key_code <= 0x7e) {
    return static_cast<char>(event.windows_key_code);
  }
  return 0;
}

bool IsEnterKey(const CefKeyEvent &event) {
  if (event.windows_key_code == 0x0D || event.character == '\r' ||
      event.character == '\n' || event.unmodified_character == '\r' ||
      event.unmodified_character == '\n') {
    return true;
  }
#if defined(__APPLE__)
  return event.native_key_code == 36 || event.native_key_code == 76;
#else
  return event.native_key_code == 36;
#endif
}

bool IsEscapeKey(const CefKeyEvent &event) {
  if (event.windows_key_code == 0x1B || event.character == 0x1B ||
      event.unmodified_character == 0x1B) {
    return true;
  }
#if defined(__APPLE__)
  return event.native_key_code == 53;
#else
  return event.native_key_code == 9;
#endif
}

bool IsBackspaceKey(const CefKeyEvent &event) {
  return event.windows_key_code == 0x08 || event.windows_key_code == 0xFF08 ||
         event.native_key_code == 22 ||
#if defined(__APPLE__)
         event.native_key_code == 51 ||
#endif
         event.character == 0x08 || event.unmodified_character == 0x08;
}

bool IsTabKey(const CefKeyEvent &event) {
  return event.windows_key_code == 0x09 || event.native_key_code == 23 ||
#if defined(__APPLE__)
         event.native_key_code == 48 ||
#endif
         event.character == '\t' || event.unmodified_character == '\t';
}

bool IsDeleteKey(const CefKeyEvent &event) {
  if (event.windows_key_code == 0x2E || event.windows_key_code == 0xFFFF) {
    return true;
  }
#if defined(__APPLE__)
  return event.native_key_code == 117;
#else
  return event.native_key_code == 119;
#endif
}

bool IsNavigationEditingKey(const CefKeyEvent &event) {
  switch (event.windows_key_code) {
  case 0x23: // End
  case 0x24: // Home
  case 0x25: // Left
  case 0x26: // Up
  case 0x27: // Right
  case 0x28: // Down
    return true;
  default:
    break;
  }
#if defined(__APPLE__)
  switch (event.native_key_code) {
  case 115: // Home
  case 116: // Page Up
  case 119: // End
  case 121: // Page Down
  case 123: // Left
  case 124: // Right
  case 125: // Down
  case 126: // Up
    return true;
  default:
    break;
  }
#endif
  return false;
}

bool IsCtrlKey(const CefKeyEvent &event, char key) {
  if (!(event.modifiers & EVENTFLAG_CONTROL_DOWN)) {
    return false;
  }
  return event.windows_key_code == key ||
         event.windows_key_code == key + ('a' - 'A') ||
         event.character == key || event.character == key + ('a' - 'A') ||
         event.unmodified_character == key ||
         event.unmodified_character == key + ('a' - 'A');
}

bool IsCtrlSemicolonKey(const CefKeyEvent &event) {
  if (!HasOnlyControlModifier(event)) {
    return false;
  }
  // Chromium reports ';' as VKEY_OEM_1 (0xBA) on common XKB layouts, while
  // CEF character fields preserve the literal ASCII semicolon on some paths.
  return event.windows_key_code == ';' || event.windows_key_code == 0xBA ||
         event.character == ';' || event.unmodified_character == ';' ||
         event.native_key_code == NativeKeyCodeForSyntheticKey(';', ';');
}

int NativeKeyCodeForSyntheticKey(int windows_key_code,
                                 char16_t unmodified_character) {
#if defined(__APPLE__)
  switch (windows_key_code) {
  case 0x08:
    return 51; // Delete / Backspace.
  case 0x09:
    return 48; // Tab.
  case 0x0D:
    return 36; // Return.
  case 0x1B:
    return 53; // Escape.
  case 0x20:
    return 49; // Space.
  case 0x23:
    return 119; // End.
  case 0x24:
    return 115; // Home.
  case 0x25:
    return 123; // Left.
  case 0x26:
    return 126; // Up.
  case 0x27:
    return 124; // Right.
  case 0x28:
    return 125; // Down.
  case 0x2E:
    return 117; // Forward Delete.
  default:
    break;
  }
  char16_t key = unmodified_character;
  if (key >= 'A' && key <= 'Z') {
    key += 'a' - 'A';
  }
  switch (key) {
  case 'a': return 0;
  case 's': return 1;
  case 'd': return 2;
  case 'f': return 3;
  case 'h': return 4;
  case 'g': return 5;
  case 'z': return 6;
  case 'x': return 7;
  case 'c': return 8;
  case 'v': return 9;
  case 'b': return 11;
  case 'q': return 12;
  case 'w': return 13;
  case 'e': return 14;
  case 'r': return 15;
  case 'y': return 16;
  case 't': return 17;
  case '1': return 18;
  case '2': return 19;
  case '3': return 20;
  case '4': return 21;
  case '6': return 22;
  case '5': return 23;
  case '=': return 24;
  case '9': return 25;
  case '7': return 26;
  case '-': return 27;
  case '8': return 28;
  case '0': return 29;
  case ']': return 30;
  case 'o': return 31;
  case 'u': return 32;
  case '[': return 33;
  case 'i': return 34;
  case 'p': return 35;
  case 'l': return 37;
  case 'j': return 38;
  case '\'': return 39;
  case 'k': return 40;
  case ';': return 41;
  case '\\': return 42;
  case ',': return 43;
  case '/': return 44;
  case 'n': return 45;
  case 'm': return 46;
  case '.': return 47;
  case '`': return 50;
  default: return 0;
  }
#else
  switch (windows_key_code) {
  case 0x08:
    return 22; // Backspace.
  case 0x09:
    return 23; // Tab.
  case 0x0D:
    return 36; // Return.
  case 0x1B:
    return 9; // Escape.
  case 0x20:
    return 65; // Space.
  case 0x23:
    return 115; // End.
  case 0x24:
    return 110; // Home.
  case 0x25:
    return 113; // Left.
  case 0x26:
    return 111; // Up.
  case 0x27:
    return 114; // Right.
  case 0x28:
    return 116; // Down.
  case 0x2E:
    return 119; // Delete.
  default:
    break;
  }
  char16_t key = unmodified_character;
  if (key >= 'A' && key <= 'Z') {
    key += 'a' - 'A';
  }
  switch (key) {
  case '1': return 10;
  case '2': return 11;
  case '3': return 12;
  case '4': return 13;
  case '5': return 14;
  case '6': return 15;
  case '7': return 16;
  case '8': return 17;
  case '9': return 18;
  case '0': return 19;
  case '-': return 20;
  case '=': return 21;
  case 'q': return 24;
  case 'w': return 25;
  case 'e': return 26;
  case 'r': return 27;
  case 't': return 28;
  case 'y': return 29;
  case 'u': return 30;
  case 'i': return 31;
  case 'o': return 32;
  case 'p': return 33;
  case '[': return 34;
  case ']': return 35;
  case 'a': return 38;
  case 's': return 39;
  case 'd': return 40;
  case 'f': return 41;
  case 'g': return 42;
  case 'h': return 43;
  case 'j': return 44;
  case 'k': return 45;
  case 'l': return 46;
  case ';': return 47;
  case '\'': return 48;
  case '`': return 49;
  case '\\': return 51;
  case 'z': return 52;
  case 'x': return 53;
  case 'c': return 54;
  case 'v': return 55;
  case 'b': return 56;
  case 'n': return 57;
  case 'm': return 58;
  case ',': return 59;
  case '.': return 60;
  case '/': return 61;
  default: return 0;
  }
#endif
}

bool IsCommonCtrlEditingKey(const CefKeyEvent &event) {
  return IsCtrlKey(event, 'a') || IsCtrlKey(event, 'c') ||
         IsCtrlKey(event, 'v') || IsCtrlKey(event, 'x') ||
         IsCtrlKey(event, 'y') || IsCtrlKey(event, 'z');
}

char NativeEditingShortcutKey(const CefKeyEvent &event) {
#if defined(__APPLE__)
  const bool primary = event.modifiers & EVENTFLAG_COMMAND_DOWN;
  const uint32_t conflicting_modifiers =
      EVENTFLAG_CONTROL_DOWN | EVENTFLAG_ALT_DOWN | EVENTFLAG_ALTGR_DOWN;
#else
  const bool primary = event.modifiers & EVENTFLAG_CONTROL_DOWN;
  const uint32_t conflicting_modifiers =
      EVENTFLAG_COMMAND_DOWN | EVENTFLAG_ALT_DOWN | EVENTFLAG_ALTGR_DOWN;
#endif
  if (!primary || (event.modifiers & conflicting_modifiers)) {
    return '\0';
  }

  auto matches = [&event](char key) {
    const char lower =
        static_cast<char>(std::tolower(static_cast<unsigned char>(key)));
    const char upper =
        static_cast<char>(std::toupper(static_cast<unsigned char>(key)));
    return event.windows_key_code == lower ||
           event.windows_key_code == upper || event.character == lower ||
           event.character == upper || event.unmodified_character == lower ||
           event.unmodified_character == upper;
  };

  const bool shift = event.modifiers & EVENTFLAG_SHIFT_DOWN;
  if (shift) {
    if (matches('v')) {
      return 'v';
    }
    if (matches('z')) {
      return 'z';
    }
    return '\0';
  }
  for (const char key : {'a', 'c', 'v', 'x', 'y', 'z'}) {
    if (matches(key)) {
      return key;
    }
  }
  return '\0';
}

bool ShouldForwardFocusedEditableKey(const CefKeyEvent &event,
                                     bool focus_on_editable_field) {
  if (!focus_on_editable_field) {
    return false;
  }
  if (event.modifiers & (EVENTFLAG_ALT_DOWN | EVENTFLAG_COMMAND_DOWN)) {
    return false;
  }
  return IsPlainPrintableKey(event) || IsBackspaceKey(event) ||
         IsDeleteKey(event) || IsEnterKey(event) || IsTabKey(event) ||
         IsNavigationEditingKey(event) || IsCommonCtrlEditingKey(event);
}

std::string Trim(std::string value) {
  auto is_space = [](unsigned char c) { return std::isspace(c); };
  value.erase(value.begin(),
              std::find_if(value.begin(), value.end(),
                           [&](char c) { return !is_space(c); }));
  value.erase(std::find_if(value.rbegin(), value.rend(),
                           [&](char c) { return !is_space(c); })
                  .base(),
              value.end());
  return value;
}

std::string ToLowerAscii(std::string value) {
  std::transform(
      value.begin(), value.end(), value.begin(),
      [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return value;
}

std::vector<std::string> SplitArgs(const std::string &value) {
  std::vector<std::string> args;
  size_t pos = 0;
  while (pos < value.size()) {
    while (pos < value.size() &&
           std::isspace(static_cast<unsigned char>(value[pos]))) {
      ++pos;
    }
    if (pos >= value.size()) {
      break;
    }
    const size_t start = pos;
    while (pos < value.size() &&
           !std::isspace(static_cast<unsigned char>(value[pos]))) {
      ++pos;
    }
    args.push_back(value.substr(start, pos - start));
  }
  return args;
}

std::string JoinArgs(const std::vector<std::string> &args, size_t start) {
  std::string result;
  for (size_t i = start; i < args.size(); ++i) {
    if (!result.empty()) {
      result.push_back(' ');
    }
    result += args[i];
  }
  return result;
}

bool ParseUint64Arg(const std::string &text, uint64_t *out) {
  if (!out || text.empty()) {
    return false;
  }
  char *end = nullptr;
  errno = 0;
  const unsigned long long value = std::strtoull(text.c_str(), &end, 10);
  if (end == text.c_str() || *end != '\0' || errno != 0) {
    return false;
  }
  *out = static_cast<uint64_t>(value);
  return true;
}

bool ParseLongArg(const std::string &text, long *out) {
  if (!out || text.empty()) {
    return false;
  }
  char *end = nullptr;
  errno = 0;
  const long value = std::strtol(text.c_str(), &end, 10);
  if (end == text.c_str() || *end != '\0' || errno != 0) {
    return false;
  }
  *out = value;
  return true;
}

bool ParseDoubleArg(const std::string &text, double *out) {
  if (!out || text.empty()) {
    return false;
  }
  char *end = nullptr;
  errno = 0;
  const double value = std::strtod(text.c_str(), &end);
  if (end == text.c_str() || *end != '\0' || errno != 0) {
    return false;
  }
  *out = value;
  return true;
}

bool StartsWithCaseInsensitive(const std::string &value,
                               const std::string &prefix) {
  if (value.size() < prefix.size()) {
    return false;
  }
  for (size_t i = 0; i < prefix.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(value[i])) !=
        std::tolower(static_cast<unsigned char>(prefix[i]))) {
      return false;
    }
  }
  return true;
}

bool ContainsCaseInsensitive(const std::string &value,
                             const std::string &needle) {
  if (needle.empty()) {
    return true;
  }
  return ToLowerAscii(value).find(ToLowerAscii(needle)) != std::string::npos;
}

std::string Ellipsize(std::string value, size_t max_size) {
  if (value.size() <= max_size) {
    return value;
  }
  if (max_size <= 3) {
    value.resize(max_size);
    return value;
  }
  value.resize(max_size - 3);
  value += "...";
  return value;
}

const std::string &CompletionInsertText(const CompletionItem &item) {
  return item.insert_text.empty() ? item.name : item.insert_text;
}

bool IsWhitespaceOnly(const std::string &value) {
  return std::all_of(value.begin(), value.end(),
                     [](unsigned char c) { return std::isspace(c); });
}

bool IsOpenTabArg(const std::string &value) {
  const std::string lower = ToLowerAscii(value);
  return lower == "tab" || lower == "-t";
}

bool ArgsContainOpenTabArg(const std::string &value) {
  for (std::string arg : SplitArgs(value)) {
    if (IsOpenTabArg(arg)) {
      return true;
    }
  }
  return false;
}

bool ParseSearchEngineInvocation(const std::string &text,
                                 std::string *engine_out,
                                 std::string *query_out) {
  size_t engine_start = 0;
  while (engine_start < text.size() &&
         std::isspace(static_cast<unsigned char>(text[engine_start]))) {
    ++engine_start;
  }
  if (engine_start >= text.size()) {
    return false;
  }

  size_t engine_end = engine_start;
  while (engine_end < text.size() &&
         !std::isspace(static_cast<unsigned char>(text[engine_end]))) {
    ++engine_end;
  }

  const std::string engine =
      ToLowerAscii(text.substr(engine_start, engine_end - engine_start));
  if (!FindSearchEngine(engine)) {
    return false;
  }

  if (engine_out) {
    *engine_out = engine;
  }
  if (query_out) {
    *query_out = Trim(text.substr(engine_end));
  }
  return true;
}

OpenAutocompleteContext
AnalyzeOpenAutocompleteArgs(const std::string &after_command) {
  OpenAutocompleteContext context;
  const size_t arg_start = after_command.find_last_of(" \t");
  context.arg_prefix = arg_start == std::string::npos
                           ? after_command
                           : after_command.substr(arg_start + 1);
  context.arg_prefix_start = arg_start == std::string::npos ? 0 : arg_start + 1;
  const std::string completed_args =
      arg_start == std::string::npos ? ""
                                     : after_command.substr(0, arg_start + 1);
  context.already_has_tab_arg = ArgsContainOpenTabArg(completed_args);
  context.completing_new_arg =
      IsWhitespaceOnly(after_command) ||
      (!after_command.empty() &&
       std::isspace(static_cast<unsigned char>(after_command.back())));

  size_t token_start = 0;
  while (token_start < after_command.size() &&
         std::isspace(static_cast<unsigned char>(after_command[token_start]))) {
    ++token_start;
  }
  if (token_start >= after_command.size()) {
    return context;
  }
  size_t token_end = token_start;
  while (token_end < after_command.size() &&
         !std::isspace(static_cast<unsigned char>(after_command[token_end]))) {
    ++token_end;
  }

  const std::string first_token =
      after_command.substr(token_start, token_end - token_start);
  if (IsOpenTabArg(first_token)) {
    context.already_has_tab_arg = true;
    token_start = token_end;
    while (
        token_start < after_command.size() &&
        std::isspace(static_cast<unsigned char>(after_command[token_start]))) {
      ++token_start;
    }
    if (token_start >= after_command.size()) {
      return context;
    }
    token_end = token_start;
    while (
        token_end < after_command.size() &&
        !std::isspace(static_cast<unsigned char>(after_command[token_end]))) {
      ++token_end;
    }
  }

  const std::string engine =
      ToLowerAscii(after_command.substr(token_start, token_end - token_start));
  if (!FindSearchEngine(engine)) {
    return context;
  }

  context.search_engine = engine;
  if (context.arg_prefix_start == token_start && !context.completing_new_arg) {
    context.search_engine_token_is_current = true;
    return context;
  }

  size_t query_start = token_end;
  while (query_start < after_command.size() &&
         std::isspace(static_cast<unsigned char>(after_command[query_start]))) {
    ++query_start;
  }
  context.search_prefix_start = query_start;
  context.search_prefix = after_command.substr(query_start);
  return context;
}

bool IsTokenBoundary(const std::string &value, size_t pos) {
  return pos >= value.size() ||
         std::isspace(static_cast<unsigned char>(value[pos]));
}

int TextColumns(const std::string &value) {
  return static_cast<int>(value.size());
}

std::string ShellRead(const char *command) {
  std::string output;
  FILE *pipe = popen(command, "r");
  if (!pipe) {
    return output;
  }
  char buffer[4096];
  while (fgets(buffer, sizeof(buffer), pipe)) {
    output += buffer;
  }
  pclose(pipe);
  return output;
}

bool ShellWrite(const char *command, const std::string &text) {
  FILE *pipe = popen(command, "w");
  if (!pipe) {
    return false;
  }
  if (!text.empty()) {
    fwrite(text.data(), 1, text.size(), pipe);
  }
  return pclose(pipe) == 0;
}

std::string ReadClipboardText() {
#if defined(__APPLE__)
  return ShellRead("pbpaste | head -c 1048576");
#else
  return ShellRead("(xclip -selection clipboard -o 2>/dev/null || "
                   "xsel -b -o 2>/dev/null || "
                   "wl-paste -n 2>/dev/null) | head -c 1048576");
#endif
}

std::string JsonEscape(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 8);
  for (unsigned char c : text) {
    switch (c) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\b':
      out += "\\b";
      break;
    case '\f':
      out += "\\f";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    case '\t':
      out += "\\t";
      break;
    default:
      if (c < 0x20) {
        constexpr char kHex[] = "0123456789abcdef";
        out += "\\u00";
        out.push_back(kHex[(c >> 4) & 0xf]);
        out.push_back(kHex[c & 0xf]);
      } else {
        out.push_back(static_cast<char>(c));
      }
    }
  }
  return out;
}

void AppendJsonEscaped(std::string &out, std::string_view text) {
  const char *chunk_start = text.data();
  const char *const end = text.data() + text.size();
  for (const char *current = chunk_start; current != end; ++current) {
    const unsigned char c = static_cast<unsigned char>(*current);
    if (c != '\\' && c != '"' && c >= 0x20) {
      continue;
    }

    out.append(chunk_start, static_cast<size_t>(current - chunk_start));
    switch (c) {
    case '\\':
      out += "\\\\";
      break;
    case '"':
      out += "\\\"";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    case '\t':
      out += "\\t";
      break;
    default:
      if (c < 0x20) {
        static constexpr char kHex[] = "0123456789abcdef";
        out += "\\u00";
        out.push_back(kHex[(c >> 4) & 0xf]);
        out.push_back(kHex[c & 0xf]);
      } else {
        out.push_back(static_cast<char>(c));
      }
      break;
    }
    chunk_start = current + 1;
  }
  out.append(chunk_start, static_cast<size_t>(end - chunk_start));
}

void AppendJsonString(std::string &out, std::string_view text) {
  out.push_back('"');
  AppendJsonEscaped(out, text);
  out.push_back('"');
}

void AppendJsonNumber(std::string &out, double value) {
  char buffer[64];
  auto [ptr, ec] = std::to_chars(std::begin(buffer), std::end(buffer), value);
  if (ec == std::errc()) {
    out.append(buffer, ptr);
  } else {
    out += "0";
  }
}

void AppendJsonBool(std::string &out, bool value) {
  if (value) {
    out.append("true", 4);
  } else {
    out.append("false", 5);
  }
}

void SetTabUrl(Tab &tab, std::string url) {
  tab.url = std::move(url);
  tab.url_json.clear();
  AppendJsonString(tab.url_json, tab.url);
}

void SetTabId(Tab &tab, uint64_t id) {
  tab.id = id;
  tab.id_json.clear();
  AppendJsonNumber(tab.id_json, tab.id);
}

bool IsValidRequestContextName(std::string_view name) {
  // Context names are also suffixes of profile directories below the CEF cache
  // root. Keep the accepted grammar deliberately smaller than a generic path.
  const auto is_lower = [](char c) { return c >= 'a' && c <= 'z'; };
  const auto is_digit = [](char c) { return c >= '0' && c <= '9'; };
  if (name.empty() || name.size() > 48 ||
      (!is_lower(name.front()) && !is_digit(name.front()))) {
    return false;
  }
  return std::all_of(name.begin(), name.end(), [&](char c) {
    return is_lower(c) || is_digit(c) || c == '-' || c == '_';
  });
}

std::string IpcSocketPathForStatePath(const std::string &state_path) {
  std::filesystem::path dir = std::filesystem::path(state_path).parent_path();
  if (dir.empty()) {
    dir = "/tmp/vimbrowser";
  }
  return (dir / "ipc.sock").string();
}

std::string IpcVersionJson() {
  static const std::string kJson = [] {
    std::string out;
    out.reserve(96);
    out += "{\"protocol\":";
    AppendJsonString(out, kIpcProtocolName);
    out += ",\"version\":";
    AppendJsonNumber(out, kIpcProtocolVersion);
    // Additive behaviour flags clients may probe. pointer-scheduled-moves:
    // pointer-gesture keeps each move's delay instead of waiting for the
    // move's acknowledgement (one rendered frame).
    out += ",\"features\":[\"pointer-scheduled-moves\"]";
    out.push_back('}');
    return out;
  }();
  return kJson;
}

struct IpcCommandInfo {
  const char *name;
  const char *usage;
  const char *description;
  const char *response;
};

const std::vector<IpcCommandInfo> &IpcCommandList() {
  static const std::vector<IpcCommandInfo> commands = {
      {"version", "version", "protocol metadata", "json"},
      {"protocol", "protocol", "protocol metadata alias", "json"},
      {"status", "status", "active tab and app state", "json"},
      {"json", "json", "status alias", "json"},
      {"tabs", "tabs", "list all tabs with stable tab ids", "json"},
      {"commands", "commands", "machine-readable command metadata", "json"},
      {"folders", "folders", "list durable nested sidebar folders", "json"},
      {"folder-create", "folder-create <parent-folderid|0> <name>",
       "create a sidebar folder", "json"},
      {"folder-rename", "folder-rename <folderid> <name>",
       "rename a sidebar folder", "json"},
      {"folder-delete", "folder-delete <folderid> <recursive|unwrap>",
       "delete or unwrap a sidebar folder", "json"},
      {"folder-move", "folder-move <folderid> <parent-folderid|0> [--force]",
       "move a folder without reloading contained tabs", "json"},
      {"folder-pin", "folder-pin <folderid> [on|off]",
       "toggle or set a folder's pinned sidebar state", "json"},
      {"tab-folder", "tab-folder <tabid> <folderid|0> [--force]",
       "move a tab into a sidebar folder", "json"},
      {"tab-pin", "tab-pin <tabid> [on|off]",
       "toggle or set a tab's pinned sidebar state", "json"},
      {"sidebar", "sidebar",
       "inspect sidebar visibility, focus, selection, search, and displayed "
       "rows",
       "json"},
      {"sidebar-folder", "sidebar-folder <folderid|0>",
       "open a folder in the sidebar", "json"},
      {"sidebar-visibility", "sidebar-visibility <on|off|toggle>",
       "set or toggle sidebar visibility", "json"},
      {"sidebar-focus", "sidebar-focus [sidebar|web]",
       "focus the sidebar or web view", "json"},
      {"sidebar-select", "sidebar-select <tab|folder|parent> [id]",
       "select a sidebar item without activating it", "json"},
      {"sidebar-activate", "sidebar-activate",
       "activate the selected tab or enter the selected folder", "json"},
      {"sidebar-search",
       "sidebar-search <forward|backward> <query> | next "
       "[same|opposite|forward|backward] | clear",
       "set, navigate, or clear the global sidebar filter", "json"},
      {"tab-focus", "tab-focus <tabid>", "focus a tab by stable id", "json"},
      {"tab-delete", "tab-delete <tabid>",
       "delete a tab by stable id and destroy its backend", "json"},
      {"tab-order", "tab-order <tabid> <index>", "move tab to zero-based index",
       "json"},
      {"open-tab", "open-tab <url-or-query>",
       "open url/query in a new background tab", "json"},
      {"open-focus-tab", "open-focus-tab <url-or-query>",
       "explicitly open and focus a new tab", "json"},
      {"open-focus-context-tab",
       "open-focus-context-tab <context-name> <url-or-query>",
       "explicitly open and focus a named context tab", "json"},
      {"open-background-tab", "open-background-tab <url-or-query>",
       "open url/query in a new background tab", "json"},
      {"open-context-tab", "open-context-tab <context-name> <url-or-query>",
       "open a background tab in a named persistent isolated request context",
       "json"},
      {"open-background-context-tab",
       "open-background-context-tab <context-name> <url-or-query>",
       "open a background tab in a named persistent isolated request context",
       "json"},
      {"open-background-context-tab-brief",
       "open-background-context-tab-brief <context-name> <url-or-query>",
       "open an isolated background tab and return only that exact created tab", "json"},
      {"open-tab-in-folder",
       "open-tab-in-folder <folderid|0> <url-or-query>",
       "create a background tab directly in an existing folder", "json"},
      {"open-background-tab-in-folder",
       "open-background-tab-in-folder <folderid|0> <url-or-query>",
       "create a background tab directly in an existing folder", "json"},
      {"open-focus-tab-in-folder",
       "open-focus-tab-in-folder <folderid|0> <url-or-query>",
       "explicitly create and focus a tab in an existing folder", "json"},
      {"open-context-tab-in-folder",
       "open-context-tab-in-folder <folderid|0> <context-name> <url-or-query>",
       "create an isolated background tab directly in an existing folder", "json"},
      {"open-background-context-tab-in-folder",
       "open-background-context-tab-in-folder <folderid|0> <context-name> <url-or-query>",
       "create an isolated background tab directly in an existing folder", "json"},
      {"open-focus-context-tab-in-folder",
       "open-focus-context-tab-in-folder <folderid|0> <context-name> <url-or-query>",
       "explicitly create and focus an isolated tab in an existing folder", "json"},
      {"diagnose-tab", "diagnose-tab <tabid>",
       "metadata-only target/build diagnostic; does not wake/focus or prove renderer readiness", "json"},
      {"open", "open <tabid> <url-or-query>",
       "load url/query in an existing tab", "json"},
      {"reload", "reload [tabid]", "reload a tab", "json"},
      {"reload-ignore-cache", "reload-ignore-cache [tabid]",
       "hard reload a tab", "json"},
      {"back", "back [tabid]", "navigate tab back", "json"},
      {"forward", "forward [tabid]", "navigate tab forward", "json"},
      {"stop", "stop [tabid]", "stop tab loading", "json"},
      {"zoom", "zoom [tabid] <in|out|reset|level>", "run native tab zoom",
       "json"},
      {"scroll", "scroll <dy> [count]", "scroll active page", "json"},
      {"scroll-tab", "scroll-tab <tabid> <dy> [count]", "scroll a tab by stable id", "json"},
      {"frame-tree", "frame-tree <tabid>", "list the current main/child frame tree with opaque frame ids", "json"},
      {"inspect-controls", "inspect-controls <tabid> <base64-v1-json-query>", "inspect controls in one exact frame and mint short-lived exact-node handles", "json"},
      {"activate-control", "activate-control <tabid> <exact-node-handle>", "trusted-activate one inspected visible control with transient user activation", "json"},
      {"input-region", "input-region <tabid> <base64-v1-json>", "mint a 15 s one-shot handle for the element and frame under one viewport point of an exact frame", "json"},
      {"pointer-gesture", "pointer-gesture <tabid> <base64-v1-json>", "trusted mouse click/drag at viewport points bounded to an input-region handle's element (or frame)", "json"},
      {"key-input", "key-input <tabid> <base64-v1-json>", "trusted key events into an input-region handle's focused frame", "json"},
      {"key", "key <[ctrl+][shift+][alt+][cmd+]key>", "send a synthetic key through the active browser", "json"},
      {"html", "html <tabid>", "return current document HTML via native CEF frame source", "text/html"},
      {"text", "text <tabid>", "return current document text via native CEF frame text", "text/plain"},
      {"frame-html", "frame-html <tabid> <frameid>", "return HTML for one exact current child frame", "text/html"},
      {"frame-text", "frame-text <tabid> <frameid>", "return text for one exact current child frame", "text/plain"},
      {"tab-activity", "tab-activity <tabid> <0..300000 milliseconds>", "lease page visibility/rendering without native focus; 0 releases; page IPC renews 60s", "text"},
      {"screenshot", "screenshot <tabid>", "capture a tab as a PNG without changing focus", "image/png;base64"},
      {"js", "js <tabid> <javascript>", "evaluate JavaScript in the tab renderer", "json"},
      {"frame-js", "frame-js <tabid> <frameid> <javascript>", "evaluate JavaScript in one exact current child frame", "json"},
      {"js-base64", "js-base64 <tabid> <base64-utf8-javascript>", "evaluate exact base64-encoded UTF-8 JavaScript in the tab renderer", "json"},
      {"frame-js-base64", "frame-js-base64 <tabid> <frameid> <base64-utf8-javascript>", "evaluate exact base64-encoded UTF-8 JavaScript in one current child frame", "json"},
      {"js-file", "js-file <tabid> <path>", "evaluate JavaScript loaded from a file", "json"},
      {"upload-file", "upload-file <tabid> <base64-v1-json-payload>", "assign files to an input or atomically native-activate an exact chooser control", "json"},
      {"upload-file-status", "upload-file-status <tabid>", "inspect next-file-chooser upload state without exposing paths", "json"},
      {"upload-file-cancel", "upload-file-cancel <tabid>", "cancel an armed next-file-chooser upload", "json"},
      {"cookies", "cookies <tabid> [url]", "list cookies visible to the tab URL or an explicit URL using the backend cookie manager", "json"},
      {"cookies-url", "cookies-url <url>", "list cookies visible to an explicit URL using the global backend cookie manager", "json"},
      {"cookie-delete", "cookie-delete <tabid> <name>", "delete a cookie visible to the tab URL", "json"},
      {"cookie-set", "cookie-set <tabid> <name> <value> [domain] [path]", "set a cookie for the tab URL", "json"},
      {"network",
       "network <tabid> capture status|on [url-prefix]|off | wait <url-prefix> "
       "[timeout-ms] [after-request-id] | list|clear | detail|body|replay "
       "<requestid>",
       "control exact-tab capture, wait for, inspect, replay, or clear native "
       "requests",
       "json/body"},
      {"network-execute-base64",
       "network-execute-base64 <tabid> <base64-json-payload>",
       "execute a same-origin request derived from a captured template in the "
       "exact tab request context",
       "json"},
      {"fps", "fps", "active tab fps sample", "text/plain"},
      {"refresh", "refresh", "active tab compositor refresh rate",
       "text/plain"},
      {"url", "url", "active tab url", "text/plain"},
      {"showfps", "showfps [on|off]", "toggle/set fps overlay", "json"},
      {"showstatusline", "showstatusline [on|off]",
       "toggle/set bottom statusline", "json"},
      {"shader", "shader [on|off]", "toggle/set shader", "json"},
      {"tab", "tab <1-based-index>", "legacy focus by index", "json"},
      {"tab-close", "tab-close [tabid]",
       "legacy close active tab, or close tabid when provided", "json"},
      {"help", "help", "text command summary", "text/plain"},
  };
  return commands;
}

std::string IpcCommandsJson() {
  static const std::string kJson = [] {
    std::string out;
    out.reserve(4096);
    out += "{\"commands\":[";
    const auto &commands = IpcCommandList();
    for (size_t i = 0; i < commands.size(); ++i) {
      if (i) {
        out.push_back(',');
      }
      out += "{\"name\":";
      AppendJsonString(out, commands[i].name);
      out += ",\"usage\":";
      AppendJsonString(out, commands[i].usage);
      out += ",\"description\":";
      AppendJsonString(out, commands[i].description);
      out += ",\"response\":";
      AppendJsonString(out, commands[i].response);
      out.push_back('}');
    }
    out += "]}";
    return out;
  }();
  return kJson;
}

std::string ReadRegularFileToString(const std::string &path, size_t max_bytes,
                                    std::string *error) {
  auto fail = [error](std::string message) {
    if (error) {
      *error = "ERR " + std::move(message) + "\n";
    }
    return std::string();
  };

  // O_NONBLOCK is essential here. A js-file caller can otherwise pass a FIFO,
  // terminal, or device (including /dev/stdin, which names the browser's own
  // stdin) and wedge whichever thread opens or reads it indefinitely.
  const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
  if (fd < 0) {
    return fail("failed to open js-file");
  }

  struct stat info = {};
  if (fstat(fd, &info) != 0) {
    close(fd);
    return fail("failed to inspect js-file");
  }
  if (!S_ISREG(info.st_mode)) {
    close(fd);
    return fail("js-file path is not a regular file");
  }
  if (info.st_size < 0 || static_cast<uint64_t>(info.st_size) > max_bytes) {
    close(fd);
    return fail("js-file exceeds the size limit");
  }

  std::string contents;
  contents.reserve(static_cast<size_t>(info.st_size));
  char buffer[64 * 1024];
  for (;;) {
    const ssize_t count = read(fd, buffer, sizeof(buffer));
    if (count < 0) {
      if (errno == EINTR) {
        continue;
      }
      close(fd);
      return fail(errno == EAGAIN || errno == EWOULDBLOCK
                      ? "js-file read would block"
                      : "failed to read js-file");
    }
    if (count == 0) {
      break;
    }
    if (static_cast<size_t>(count) > max_bytes - contents.size()) {
      close(fd);
      return fail("js-file exceeds the size limit");
    }
    contents.append(buffer, static_cast<size_t>(count));
  }
  close(fd);
  return contents;
}

std::string HeadersJson(const CefResponse::HeaderMap &headers) {
  std::ostringstream out;
  out << "[";
  size_t index = 0;
  for (const auto &[name, value] : headers) {
    if (index++) {
      out << ",";
    }
    out << "{\"name\":\"" << JsonEscape(name.ToString()) << "\",\"value\":\""
        << JsonEscape(value.ToString()) << "\"}";
  }
  out << "]";
  return out.str();
}

std::string SameSiteName(cef_cookie_same_site_t same_site) {
  switch (same_site) {
  case CEF_COOKIE_SAME_SITE_UNSPECIFIED:
    return "unspecified";
  case CEF_COOKIE_SAME_SITE_NO_RESTRICTION:
    return "none";
  case CEF_COOKIE_SAME_SITE_LAX_MODE:
    return "lax";
  case CEF_COOKIE_SAME_SITE_STRICT_MODE:
    return "strict";
  default:
    return "unknown";
  }
}

std::string CookieJson(const CefCookie &cookie) {
  std::ostringstream out;
  out << "{"
      << "\"name\":\"" << JsonEscape(CefString(&cookie.name).ToString())
      << "\","
      << "\"value\":\"" << JsonEscape(CefString(&cookie.value).ToString())
      << "\","
      << "\"domain\":\"" << JsonEscape(CefString(&cookie.domain).ToString())
      << "\","
      << "\"path\":\"" << JsonEscape(CefString(&cookie.path).ToString())
      << "\","
      << "\"secure\":" << (cookie.secure ? "true" : "false") << ","
      << "\"httponly\":" << (cookie.httponly ? "true" : "false") << ","
      << "\"same_site\":\"" << SameSiteName(cookie.same_site) << "\","
      << "\"creation\":" << cookie.creation.val << ","
      << "\"last_access\":" << cookie.last_access.val << ","
      << "\"has_expires\":" << (cookie.has_expires ? "true" : "false") << ","
      << "\"expires\":" << cookie.expires.val << "}";
  return out.str();
}

void WriteClipboardText(const std::string &text) {
#if defined(__APPLE__)
  ShellWrite("pbcopy", text);
#else
  if (ShellWrite("xclip -selection clipboard -i 2>/dev/null", text)) {
    return;
  }
  if (ShellWrite("xsel -b -i 2>/dev/null", text)) {
    return;
  }
  ShellWrite("wl-copy 2>/dev/null", text);
#endif
}

} // namespace vimbrowser
