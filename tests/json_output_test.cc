#include "json_output.h"

#include <cassert>
#include <cstdint>
#include <limits>

int main() {
  using namespace vimbrowser;
  std::string input;
  for (int c = 0; c < 0x20; ++c) input += static_cast<char>(c);
  input += " \"\\Я文🦉";
  const std::string first = R"(\u0000\u0001\u0002\u0003\u0004\u0005\u0006\u0007)";
  const std::string last =
      R"(\r\u000e\u000f\u0010\u0011\u0012\u0013\u0014\u0015\u0016\u0017)"
      R"(\u0018\u0019\u001a\u001b\u001c\u001d\u001e\u001f \"\\Я文🦉)";
  assert(JsonEscape(input) == first + R"(\b\t\n\u000b\f)" + last);
  std::string out = "[";
  AppendJsonString(out, input);
  assert(out == "[\"" + first + R"(\u0008\t\n\u000b\u000c)" + last + "\"");
  out = "prefix";
  AppendJsonString(out, {});
  AppendJsonEscaped(out, {});
  assert(out == "prefix\"\"" && JsonEscape({}).empty());
  out.clear();
  std::string large(1024 * 1024, 'x');
  AppendJsonString(out, large);
  assert(out == '"' + large + '"');
  out.clear();
  AppendJsonNumber(out, std::numeric_limits<int64_t>::min());
  out += ',';
  AppendJsonNumber(out, std::numeric_limits<uint64_t>::max());
  out += ',';
  AppendJsonNumber(out, 59.9375);
  out += ',';
  AppendJsonNumber(out, 1234.56789, 6);
  out += ',';
  AppendJsonBool(out, false);
  out += ',';
  AppendJsonBool(out, true);
  assert(out == "-9223372036854775808,18446744073709551615,59.9375,1234.57,false,true");
}
