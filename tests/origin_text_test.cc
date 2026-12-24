#include "origin_text.h"

#include <cassert>

int main() {
  using vimbrowser::OriginText;
  assert(OriginText("https://example.com/", 76) == "https://example.com");
  assert(OriginText("http://127.0.0.1:8080/", 76) == "http://127.0.0.1:8080");
  assert(OriginText("file:///", 76) == "file:");

  const std::string filler = std::string(60, 'a') + "." + std::string(60, 'b');
  const std::string spoof =
      "https://accounts.google.com." + filler + ".evil.example:8443/";
  const std::string shown = OriginText(spoof, 76);
  assert(shown.size() == 76 && shown.starts_with("https://..."));
  assert(shown.ends_with("b.evil.example:8443"));
  assert(shown.find("google") == std::string::npos);
  // Sites that differ only at the end stay different.
  assert(shown != OriginText("https://accounts.google.com." + filler +
                                 ".good.example:8443/", 76));
  assert(shown != OriginText("https://accounts.google.com." + filler +
                                 ".evil.example:8444/", 76));

  // Exactly fitting text is not marked as shortened.
  const std::string fits = "https://" + std::string(64, 'a') + ".com";
  assert(fits.size() == 76 && OriginText(fits + "/", 76) == fits);
  assert(OriginText(fits + "m/", 76).starts_with("https://..."));
  assert(OriginText("https://example.com", 5) == "e.com");
}
