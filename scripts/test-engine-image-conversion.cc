// Run by test-engine-image-conversion.py, which supplies both revisions.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

namespace gfx {
struct Rect {
  int x, y, width, height;
};
}  // namespace gfx

#define REVISION(name)                                                      \
  bool Run_##name(int, int, int, gfx::Rect, int, int, const void*, void*,   \
                  int, int, int);                                           \
  unsigned Bytes_##name(int);                                               \
  int Formats_##name();
REVISION(Old)
REVISION(New)

// Stands in for NOTREACHED(), which ends the process.
[[noreturn]] void Refuse() {
  throw 1;
}

namespace {

// Values of WebGLImageConversion::DataFormat, which has no gaps.
constexpr int kRGBA8 = 0, kRGBA16F = 6, kRGBA32F = 7, kRGB8 = 9, kBGRA8 = 18,
              kRGB565 = 23, kRA32F = 44;

enum Outcome { kRefused, kFailed, kConverted };

template <typename Run>
Outcome Try(Run run) {
  try {
    return run() ? kConverted : kFailed;
  } catch (int) {
    return kRefused;
  }
}

void MakeValid(std::vector<uint64_t>& pixels, int format, int bytes, int op) {
  const size_t size = pixels.size() * 8;
  if (op == 2 && bytes == 4) {
    auto* p = reinterpret_cast<uint8_t*>(pixels.data());
    for (size_t i = 0; i + 3 < size; i += 4) {
      for (int c = 0; c < 3; ++c) {
        p[i + c] %= p[i + 3] + 1;
      }
    }
  }
  if (format == kRGBA16F) {
    auto* p = reinterpret_cast<uint16_t*>(pixels.data());
    for (size_t i = 0; i < size / 2; ++i) {
      if ((p[i] & 0x7c00) == 0x7c00) {
        p[i] &= 0xbfff;
      }
    }
  }
  if (format == kRGBA32F || format == kRA32F) {
    auto* p = reinterpret_cast<uint32_t*>(pixels.data());
    for (size_t i = 0; i < size / 4; ++i) {
      p[i] = (p[i] & 0x807fffff) | ((100 + (p[i] >> 23) % 50) << 23);
    }
  }
}

void Time() {
  struct {
    int from, to, op;
    const char* name;
  } const kCommon[] = {{kBGRA8, kRGBA8, 0, "BGRA8 to RGBA8"},
                       {kBGRA8, kRGBA8, 1, "BGRA8 to RGBA8, premultiply"},
                       {kRGBA8, kRGB8, 0, "RGBA8 to RGB8"},
                       {kRGBA8, kRGBA32F, 0, "RGBA8 to RGBA32F"},
                       {kRGBA16F, kRGBA16F, 1, "RGBA16F, premultiply"},
                       {kBGRA8, kRGB565, 2, "BGRA8 to RGB565, unmultiply"}};
  std::vector<uint64_t> source(256 * 256 * 2, 0x3c003800c08040ff);
  std::vector<uint64_t> destination(source.size());
  for (const auto& c : kCommon) {
    for (int size : {256, 16, 1}) {
      double best[2] = {1e12, 1e12};
      const int runs = size == 256 ? 20 : 4000;
      for (int round = 0; round < 120; ++round) {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < runs; ++i) {
          (round % 2 ? Run_New : Run_Old)(
              c.from, c.to, c.op, {0, 0, size, size}, 1, size, source.data(),
              destination.data(), size * Bytes_Old(c.from), 0,
              size * Bytes_Old(c.to));
        }
        const double ns = std::chrono::duration<double, std::nano>(
                              std::chrono::steady_clock::now() - start)
                              .count() /
                          runs;
        best[round % 2] = std::min(best[round % 2], ns);
      }
      printf("%-28s %3d x %-3d  old %8.0f ns  new %8.0f ns\n", c.name, size,
             size, best[0], best[1]);
    }
  }
}

}  // namespace

int main(int argc, char**) {
  if (Formats_Old() != Formats_New()) {
    printf("FAIL: the revisions have different formats\n");
    return 1;
  }
  std::mt19937 random(7);
  int converted = 0, refused = 0, differences = 0;
  for (int from = 0; from < Formats_Old(); ++from) {
    for (int to = 0; to < Formats_Old(); ++to) {
      for (int op = 0; op < 3; ++op) {
        bool any = false;
        for (int variant = 0; variant < 8; ++variant) {
          const int from_bytes = Bytes_Old(from), to_bytes = Bytes_Old(to);
          const int width = 1 + random() % 37, height = 1 + random() % 5;
          const int depth = 1 + random() % 3;
          const int image_height = height + (variant & 1 ? random() % 3 : 0);
          const bool flip = variant & 4;
          const int x = variant & 2 ? 3 : 0;
          // Flipping starts at the last layer and works back.
          const int y = (variant & 2 ? 1 : 0) +
                        (flip ? (depth - 1) * image_height : 0);
          int stride = (width + x + variant % 3) * from_bytes;
          // Not a whole number of pixels, which nothing should rely on.
          if (variant == 5 && op != 2 && from_bytes > 1) {
            ++stride;
          }
          const int row = width * to_bytes;
          const int to_stride = variant % 3 == 1 ? (row + 7) / 8 * 8 : row;
          std::vector<uint64_t> source(
              (static_cast<size_t>(stride) * (y + image_height * depth + 1)) /
                  8 +
              4);
          for (auto& word : source) {
            word = static_cast<uint64_t>(random()) << 32 | random();
          }
          MakeValid(source, from, from_bytes, op);
          std::vector<uint64_t> old_pixels(
              static_cast<size_t>(to_stride) * height * depth / 8 + 20,
              0xa5a5a5a5a5a5a5a5);
          std::vector<uint64_t> new_pixels = old_pixels;
          const size_t first =
              64 + (flip ? static_cast<size_t>(to_stride) * (height * depth - 1)
                         : 0);
          const auto run = [&](auto* convert, std::vector<uint64_t>& pixels) {
            return Try([&] {
              return convert(from, to, op, {x, y, width, height}, depth,
                             image_height, source.data(),
                             reinterpret_cast<char*>(pixels.data()) + first,
                             stride, x * from_bytes,
                             flip ? -to_stride : to_stride);
            });
          };
          const Outcome old_outcome = run(Run_Old, old_pixels);
          const Outcome new_outcome = run(Run_New, new_pixels);
          any |= old_outcome == kConverted;
          if (old_outcome != new_outcome || old_pixels != new_pixels) {
            if (++differences <= 10) {
              printf("format %d to %d, alpha %d, variant %d differs\n", from,
                     to, op, variant);
            }
          }
        }
        ++(any ? converted : refused);
      }
    }
  }
  if (argc > 1) {
    Time();
  }
  printf("%s: %d conversions, %d refused combinations, %d differences\n",
         differences || !converted ? "FAIL" : "PASS", converted, refused,
         differences);
  return differences || !converted;
}
