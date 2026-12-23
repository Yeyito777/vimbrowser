#!/usr/bin/env python3
"""Check how the PDF loader handles announced, missing and wrong lengths.

Compiles the real pdf/loader/document_loader.cc against small stand-ins for its
base and Blink headers, so it needs only a C++20 compiler ($CXX, default c++)
and no Chromium build. The allocator stand-in records sizes and can fail.
"""
import os
from pathlib import Path
import subprocess
import tempfile

PDF = Path(__file__).resolve().parents[1] / "backend/chromium/pdf"

STUBS = {
    "base/check.h": "#include <cassert>\n#define DCHECK(x) assert(x)\n",
    "base/compiler_specific.h": "#define UNSAFE_BUFFERS(...) __VA_ARGS__\n",
    "base/containers/span.h": """#include <span>
namespace base { template <class T> using span = std::span<T>; }
""",
    "base/memory/raw_ptr.h": "template <class T> using raw_ptr = T*;\n",
    "base/numerics/safe_conversions.h": """#include <cassert>
#include <limits>
#include <utility>
namespace base {
template <class T, class F> T checked_cast(F v) {
  assert(std::in_range<T>(v));
  return static_cast<T>(v);
}
template <class T, class F> T saturated_cast(F v) {
  return std::in_range<T>(v) ? static_cast<T>(v) : std::numeric_limits<T>::max();
}
}
""",
    "base/process/memory.h": """#include <cstddef>
namespace base {
bool UncheckedMalloc(size_t size, void** result);
void UncheckedFree(void* p);
struct UncheckedFreeDeleter { void operator()(void* p) const { UncheckedFree(p); } };
}
""",
    "base/strings/string_util.h": """#include <algorithm>
#include <string_view>
namespace base {
enum class CompareCase { INSENSITIVE_ASCII };
inline bool Same(std::string_view a, std::string_view b) {
  return std::ranges::equal(a, b, {}, [](unsigned char c) { return std::tolower(c); },
                            [](unsigned char c) { return std::tolower(c); });
}
inline bool StartsWith(std::string_view s, std::string_view p, CompareCase) {
  return s.size() >= p.size() && Same(s.substr(0, p.size()), p);
}
inline bool EndsWith(std::string_view s, std::string_view p, CompareCase) {
  return s.size() >= p.size() && Same(s.substr(s.size() - p.size()), p);
}
}
""",
    "pdf/loader/url_loader.h": """#include <cstdint>
#include <string>
#include "base/containers/span.h"
namespace chrome_pdf {
struct UrlResponse {
  int status_code = 200;
  std::string content_type = "application/pdf";
  std::string content_disposition;
  size_t content_length = 0;
  bool content_encoded = false;
};
class UrlLoader {
 public:
  class BodyClient {
   public:
    virtual ~BodyClient() = default;
    virtual void OnBodyData(base::span<const uint8_t> data) = 0;
    virtual void OnBodyEnd() = 0;
  };
  explicit UrlLoader(UrlResponse r) : response_(std::move(r)) { ++live; }
  ~UrlLoader() { --live; }
  const UrlResponse& response() const { return response_; }
  void ReadBody(BodyClient* c) { client = c; }
  BodyClient* client = nullptr;
  static inline int live = 0;
 private:
  UrlResponse response_;
};
}
""",
}

TEST = r"""
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <vector>
#include "pdf/loader/document_loader.h"

size_t fail_above = SIZE_MAX, largest = 0, held = 0, peak = 0;
std::map<void*, size_t> sizes;
bool base::UncheckedMalloc(size_t size, void** result) {
  *result = size > fail_above ? nullptr : std::malloc(size);
  if (!*result) return false;
  largest = std::max(largest, size);
  peak = std::max(peak, held += sizes[*result] = size);
  return true;
}
void base::UncheckedFree(void* p) {
  if (!p) return;
  held -= sizes.at(p);
  sizes.erase(p);
  std::free(p);
}

using namespace chrome_pdf;
constexpr size_t kK = 1024, kM = 1024 * kK;
int failures = 0;
#define EXPECT(x) \
  do { if (!(x)) { ++failures; std::printf("FAIL %s:%d %s\n", name, __LINE__, #x); } } while (0)

struct Client : DocumentLoader::Client {
  void OnNewDataReceived() override { ++updates; }
  void OnDocumentComplete() override { ++completed; }
  void OnDocumentCanceled() override { ++canceled; }
  int updates = 0, completed = 0, canceled = 0;
};

uint8_t Byte(size_t i) { return (i * 31 + i / 4099) % 251 + 1; }

struct Load {
  explicit Load(UrlResponse r, const char* url = "https://a.test/x.pdf") {
    largest = peak = held;
    fail_above = SIZE_MAX;
    opened = loader.Init(std::make_unique<UrlLoader>(std::move(r)), url);
  }
  // Delivers `size` bytes the way the network does, then maybe the end.
  void Send(size_t size, bool end = true, size_t step = 60'000) {
    UrlLoader::BodyClient* body = &loader;
    std::vector<uint8_t> chunk;
    while (size && !Done()) {
      chunk.resize(std::min(size, step));
      for (uint8_t& b : chunk) b = Byte(sent++);
      size -= chunk.size();
      body->OnBodyData(chunk);
    }
    if (end && !Done()) body->OnBodyEnd();
  }
  bool Done() const { return client.completed + client.canceled; }
  // The first `real` bytes arrived intact and the rest up to `size` are zero.
  bool Holds(size_t size, size_t real) const {
    auto data = loader.data();
    if (data.size() != size || loader.GetDocumentSize() != size) return false;
    for (size_t i = 0; i < size; ++i)
      if (data[i] != (i < real ? Byte(i) : 0)) return false;
    return client.completed == 1 && !client.canceled && loader.IsDocumentComplete();
  }
  bool Failed() const {
    return client.canceled == 1 && !client.completed && loader.data().empty() &&
           !loader.IsDocumentComplete();
  }
  Client client;
  DocumentLoader loader{&client};
  size_t sent = 0;
  bool opened;
};

UrlResponse Length(size_t n) { UrlResponse r; r.content_length = n; return r; }

int main() {
  const char* name;
  name = "exact length";
  for (size_t n : {size_t{1}, 64 * kK - 1, 64 * kK, 64 * kK + 1, kM, 20 * kM + 123}) {
    Load l(Length(n));
    EXPECT(l.opened);
    l.Send(n, false);
    EXPECT(l.Holds(n, n));
    EXPECT(largest == n);
    EXPECT(peak <= n + n / 2 + 2 * kM);
  }
  name = "no allocation before data";
  { Load l(Length(2047 * kM)); EXPECT(l.opened); EXPECT(largest == 0); }
  name = "huge length, small body";
  {
    Load l(Length(2047 * kM));
    l.Send(300 * kK);
    EXPECT(l.Failed());
    EXPECT(largest <= 2 * kM);
    EXPECT(held == 0);
  }
  name = "short beyond the last block";
  { Load l(Length(200 * kK)); l.Send(100 * kK); EXPECT(l.Failed()); }
  name = "short inside the last block";
  { Load l(Length(200 * kK)); l.Send(195 * kK); EXPECT(l.Holds(200 * kK, 195 * kK)); }
  name = "body longer than announced";
  { Load l(Length(100 * kK)); l.Send(300 * kK); EXPECT(l.Holds(100 * kK, 100 * kK)); }
  name = "empty body";
  { Load l(Length(100)); l.Send(0); EXPECT(l.Failed()); }
  { Load l(UrlResponse{}); l.Send(0); EXPECT(l.Failed()); }
  name = "unknown length";
  for (size_t n : {size_t{1}, 64 * kK, 5 * kM + 7}) {
    Load l(UrlResponse{});
    EXPECT(l.loader.GetDocumentSize() == 0);
    l.Send(n);
    EXPECT(l.Holds(n, n));
    EXPECT(largest <= 2 * n + 2 * kM);
  }
  name = "encoded length is not the document length";
  {
    UrlResponse r = Length(10 * kK);
    r.content_encoded = true;
    Load l(r);
    l.Send(90 * kK);
    EXPECT(l.Holds(90 * kK, 90 * kK));
  }
  name = "out of memory";
  { Load l(UrlResponse{}); fail_above = 3 * kM; l.Send(9 * kM); EXPECT(l.Failed()); EXPECT(held == 0); }
  { Load l(Length(9 * kM)); fail_above = 3 * kM; l.Send(9 * kM); EXPECT(l.Failed()); EXPECT(held == 0); }
  name = "rejected responses";
  for (int status : {301, 400, 404, 499}) { UrlResponse r; r.status_code = status; EXPECT(!Load(r).opened); }
  { UrlResponse r; r.content_type = "text/html"; EXPECT(!Load(r).opened); }
  { UrlResponse r; r.content_type = "text/plain"; EXPECT(!Load(r).opened); }
  { UrlResponse r; r.content_disposition = "Attachment; filename=x"; EXPECT(!Load(r).opened); }
  name = "accepted responses";
  { UrlResponse r; r.content_type = "text/plain"; EXPECT(Load(r, "file:///x.pdf").opened); }
  for (const char* type : {"", "Application/PDF", "application/octet-stream"}) {
    UrlResponse r; r.content_type = type; EXPECT(Load(r).opened);
  }
  name = "nothing left behind";
  EXPECT(held == 0 && UrlLoader::live == 0);
  if (!failures) std::puts("PASS PDF loader lengths, truncation, growth and rejection");
  return failures != 0;
}
"""

with tempfile.TemporaryDirectory(prefix="vb-pdf-loader-") as temp:
    root = Path(temp)
    for name, text in STUBS.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("#pragma once\n" + text)
    # Quoted includes must resolve to the stand-ins, so copy the two real files.
    for name in ("document_loader.h", "document_loader.cc"):
        (root / "pdf/loader" / name).write_bytes((PDF / "loader" / name).read_bytes())
    (root / "test.cc").write_text(TEST)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-O1", "-g",
                    "-fsanitize=address,undefined", "-I.", "test.cc",
                    "pdf/loader/document_loader.cc", "-o", "test"], cwd=root, check=True)
    subprocess.run([root / "test"], check=True)
