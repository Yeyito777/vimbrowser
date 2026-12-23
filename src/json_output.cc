#include "json_output.h"

namespace vimbrowser {
namespace {

// Preserve the spelling of control characters in both the old script
// templates (short escapes) and the quoted tab metadata (Unicode escapes).
void AppendEscaped(std::string &out, std::string_view text, bool short_escapes) {
  if (text.empty()) return;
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
    case '\b':
      out += short_escapes ? "\\b" : "\\u0008";
      break;
    case '\f':
      out += short_escapes ? "\\f" : "\\u000c";
      break;
    default:
      constexpr char kHex[] = "0123456789abcdef";
      out += "\\u00";
      out += kHex[c >> 4];
      out += kHex[c & 15];
    }
    chunk_start = current + 1;
  }
  out.append(chunk_start, static_cast<size_t>(end - chunk_start));
}

} // namespace

std::string JsonEscape(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 8);
  AppendJsonEscaped(out, text);
  return out;
}

void AppendJsonEscaped(std::string &out, std::string_view text) {
  AppendEscaped(out, text, true);
}

void AppendJsonString(std::string &out, std::string_view text) {
  out.push_back('"');
  AppendEscaped(out, text, false);
  out.push_back('"');
}

void AppendJsonNumber(std::string &out, double value, int precision) {
  char buffer[64];
  auto *end = buffer + sizeof(buffer);
  auto [ptr, ec] = precision < 0
                       ? std::to_chars(buffer, end, value)
                       : std::to_chars(buffer, end, value,
                                       std::chars_format::general, precision);
  if (ec == std::errc()) {
    out.append(buffer, ptr);
  } else {
    out += "0";
  }
}

} // namespace vimbrowser
