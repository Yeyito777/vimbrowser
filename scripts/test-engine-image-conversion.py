#!/usr/bin/env python3
"""Compare WebGL's pixel conversions with an earlier revision, without a build.

  scripts/test-engine-image-conversion.py [--control REV] [--speed] [--sanitize]

Compiles the conversion routines of both revisions of webgl_image_conversion.cc
alone and runs every source format, destination format and alpha operation
through them, with sub-rectangles, padding, flipped rows and several layers.
Both must refuse the same combinations and write the same bytes. Pixels are
ones a page can hand over: no NaN, and no colour above its alpha where it is
divided by alpha, since casting those is undefined and depends on the compiler.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
GRAPHICS = "backend/chromium/third_party/blink/renderer/platform/graphics/"
CLANG = ROOT / "backend/chromium/third_party/llvm-build/Release+Asserts/bin/clang++"
# The last revision that wrote out every combination of formats.
CONTROL = "afb96822f1"

PRELUDE = """
#include <array>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#define ALWAYS_INLINE inline __attribute__((always_inline))
#define NOTREACHED() (Refuse())
#define DCHECK(x) ((void)0)
#define STACK_ALLOCATED() static_assert(true)
#define STATIC_ONLY(x) x() = delete
#define UNSAFE_TODO(...) __VA_ARGS__
#define UNSAFE_BUFFERS(...) __VA_ARGS__
#if defined(__x86_64__)
#define ARCH_CPU_X86_FAMILY 1
#elif defined(__aarch64__)
#define ARCH_CPU_ARM64 1
#endif
#define ARCH_CPU_LITTLE_ENDIAN 1
[[noreturn]] void Refuse();
template<class T,class U> T reinterpret_cast_ptr(U*p){return reinterpret_cast<T>(p);}
namespace gfx{struct Rect{int x_,y_,w,h;int x()const{return x_;}int y()const{return y_;}int width()const{return w;}int height()const{return h;}};}
"""


def between(text, start, end):
    first = text.index(start) + len(start)
    return text[first:text.index(end, first)]


def unit(name, read):
    header = read("gpu/webgl_image_conversion.h")
    source = read("gpu/webgl_image_conversion.cc")
    enums = between(header, " public:\n", "  struct PLATFORM_EXPORT PixelStoreParams")
    from_dom = between(header, "  ALWAYS_INLINE static bool", "\n  }\n")
    simd = "".join(re.sub(r'#include "[^"]*"\n', "", read(path)) for path in
                   ("cpu/x86/webgl_image_conversion_sse.h", "cpu/arm/webgl_image_conversion_neon.h"))
    helpers = between(source, "namespace blink {\n\nnamespace {\n", "}  // namespace\n")
    routines = between(source, "  return result;\n}\n\nnamespace {\n", "}  // anonymous namespace\n")
    return f"""{PRELUDE}{simd}
namespace blink {{
class WebGLImageConversion {{
 public:
{enums}  ALWAYS_INLINE static bool{from_dom}
  }}
}};
namespace {{
{helpers}{routines}
}}  // namespace
}}  // namespace blink
bool Run_{name}(int from, int to, int op, gfx::Rect rect, int depth, int image_height,
                const void* source, void* destination, int stride, int offset, int to_stride) {{
  using W = blink::WebGLImageConversion;
  blink::FormatConverter converter(rect, depth, image_height, source, destination,
                                   stride, offset, to_stride);
  converter.Convert(static_cast<W::DataFormat>(from), static_cast<W::DataFormat>(to),
                    static_cast<W::AlphaOp>(op));
  return converter.Success();
}}
unsigned Bytes_{name}(int format) {{
  return blink::TexelBytesForFormat(static_cast<blink::WebGLImageConversion::DataFormat>(format));
}}
int Formats_{name}() {{ return blink::WebGLImageConversion::kDataFormatNumFormats; }}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--control", default=CONTROL)
    parser.add_argument("--speed", action="store_true", help="also time common conversions")
    parser.add_argument("--sanitize", action="store_true", help="build with AddressSanitizer")
    args = parser.parse_args()
    clang = os.environ.get("CXX") or (str(CLANG) if CLANG.exists() else shutil.which("clang++"))
    flags = ["-std=c++20", "-w"] + (["-O1", "-fsanitize=address"] if args.sanitize else ["-O2"])

    def old(path):
        return subprocess.run(["git", "show", f"{args.control}:{GRAPHICS}{path}"], cwd=ROOT,
                              check=True, capture_output=True, text=True).stdout

    with tempfile.TemporaryDirectory() as directory:
        directory = Path(directory)
        (directory / "Old.cc").write_text(unit("Old", old))
        (directory / "New.cc").write_text(unit("New", lambda path: (ROOT / GRAPHICS / path).read_text()))
        shutil.copy(ROOT / "scripts/test-engine-image-conversion.cc", directory / "Main.cc")
        names = ["Old", "New", "Main"]
        jobs = [subprocess.Popen([clang, *flags, "-c", f"{name}.cc"], cwd=directory) for name in names]
        if any([job.wait() for job in jobs]):
            raise SystemExit("The conversion routines do not compile alone")
        subprocess.run([clang, *flags, *(f"{name}.o" for name in names), "-o", "test"],
                       cwd=directory, check=True)
        result = subprocess.run([directory / "test", *(["speed"] if args.speed else [])],
                                env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})
        raise SystemExit(result.returncode)


if __name__ == "__main__":
    main()
