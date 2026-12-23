#pragma once

#include <charconv>
#include <string>
#include <string_view>

namespace vimbrowser {

// JsonEscape and AppendJsonEscaped supply the contents of a string literal.
// AppendJsonString also supplies the quotes. The input must not alias out.
std::string JsonEscape(std::string_view text);
void AppendJsonEscaped(std::string &out, std::string_view text);
void AppendJsonString(std::string &out, std::string_view text);

template <typename Integer>
void AppendJsonNumber(std::string &out, Integer value) {
  char buffer[32];
  auto [ptr, ec] = std::to_chars(buffer, buffer + sizeof(buffer), value);
  if (ec == std::errc()) {
    out.append(buffer, ptr);
  }
}

void AppendJsonNumber(std::string &out, double value, int precision = -1);

inline void AppendJsonBool(std::string &out, bool value) {
  if (value)
    out += "true";
  else
    out += "false";
}

} // namespace vimbrowser
