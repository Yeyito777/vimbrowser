#pragma once

#include <cstddef>
#include <string>
#include <utility>

namespace vimbrowser {

// An origin for a permission prompt, in at most |max| characters. A long one
// loses the start of its host: whoever owns the end can put any other site's
// name in front of it.
inline std::string OriginText(std::string origin, size_t max) {
  while (origin.size() > 1 && origin.back() == '/') {
    origin.pop_back();
  }
  if (origin.size() <= max) {
    return origin;
  }
  const size_t scheme = origin.find("://");
  std::string start =
      (scheme == std::string::npos ? "" : origin.substr(0, scheme + 3)) + "...";
  if (start.size() >= max) {
    start.clear();
  }
  return start + origin.substr(origin.size() - (max - start.size()));
}

}  // namespace vimbrowser
