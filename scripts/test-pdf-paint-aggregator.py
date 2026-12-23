#!/usr/bin/env python3
"""Check that scrolls and invalidations combined into one paint lose nothing.

Compiles the real pdf/paint_aggregator.cc against small stand-ins for its gfx,
base and Skia headers, so it needs only a C++20 compiler ($CXX, default c++)
and no Chromium build. Pass another pdf directory to check that one instead.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

PDF = Path(__file__).resolve().parents[1] / "backend/chromium/pdf"
if len(sys.argv) > 1:
    PDF = Path(sys.argv[1]).resolve()

STUBS = {
    "base/check.h": "#include <cassert>\n#define DCHECK(x) assert(x)\n",
    "third_party/skia/include/core/SkColor.h":
        "#include <cstdint>\nusing SkColor = uint32_t;\n",
    "ui/gfx/geometry/point.h": "",
    "ui/gfx/geometry/vector2d.h": """namespace gfx {
class Vector2d {
 public:
  constexpr Vector2d() = default;
  constexpr Vector2d(int x, int y) : x_(x), y_(y) {}
  int x() const { return x_; }
  int y() const { return y_; }
  bool IsZero() const { return !x_ && !y_; }
  void operator+=(const Vector2d& o) { x_ += o.x_; y_ += o.y_; }
 private:
  int x_ = 0, y_ = 0;
};
}
""",
    "ui/gfx/geometry/rect.h": """#include <algorithm>
#include "ui/gfx/geometry/vector2d.h"
namespace gfx {
class Rect {
 public:
  Rect() = default;
  Rect(int x, int y, int w, int h)
      : x_(x), y_(y), w_(std::max(w, 0)), h_(std::max(h, 0)) {}
  int x() const { return x_; }
  int y() const { return y_; }
  int width() const { return w_; }
  int height() const { return h_; }
  int right() const { return x_ + w_; }
  int bottom() const { return y_ + h_; }
  void set_x(int x) { x_ = x; }
  void set_y(int y) { y_ = y; }
  void set_width(int w) { w_ = std::max(w, 0); }
  void set_height(int h) { h_ = std::max(h, 0); }
  bool IsEmpty() const { return !w_ || !h_; }
  bool operator==(const Rect&) const = default;
  bool Contains(const Rect& r) const {
    return r.x() >= x() && r.right() <= right() && r.y() >= y() && r.bottom() <= bottom();
  }
  bool Intersects(const Rect& r) const {
    return !IsEmpty() && !r.IsEmpty() && r.x() < right() && r.right() > x() &&
           r.y() < bottom() && r.bottom() > y();
  }
  void Intersect(const Rect& r) {
    if (!Intersects(r)) { *this = Rect(); return; }
    const int left = std::max(x(), r.x()), top = std::max(y(), r.y());
    *this = Rect(left, top, std::min(right(), r.right()) - left,
                 std::min(bottom(), r.bottom()) - top);
  }
  void Union(const Rect& r) {
    if (r.IsEmpty()) return;
    if (IsEmpty()) { *this = r; return; }
    const int left = std::min(x(), r.x()), top = std::min(y(), r.y());
    *this = Rect(left, top, std::max(right(), r.right()) - left,
                 std::max(bottom(), r.bottom()) - top);
  }
  void Subtract(const Rect& r) {
    if (!Intersects(r)) return;
    if (r.Contains(*this)) { *this = Rect(); return; }
    int left = x(), top = y(), end = right(), low = bottom();
    if (r.y() <= y() && r.bottom() >= bottom()) {
      if (r.x() <= x()) left = r.right();
      else if (r.right() >= right()) end = r.x();
    } else if (r.x() <= x() && r.right() >= right()) {
      if (r.y() <= y()) top = r.bottom();
      else if (r.bottom() >= bottom()) low = r.y();
    }
    *this = Rect(left, top, end - left, low - top);
  }
  bool SharesEdgeWith(const Rect& r) const {
    return (y() == r.y() && height() == r.height() &&
            (x() == r.right() || right() == r.x())) ||
           (x() == r.x() && width() == r.width() &&
            (y() == r.bottom() || bottom() == r.y()));
  }
 private:
  int x_ = 0, y_ = 0, w_ = 0, h_ = 0;
};
inline Rect operator+(const Rect& r, const Vector2d& v) {
  return Rect(r.x() + v.x(), r.y() + v.y(), r.width(), r.height());
}
inline Rect IntersectRects(Rect a, const Rect& b) { a.Intersect(b); return a; }
inline Rect UnionRects(Rect a, const Rect& b) { a.Union(b); return a; }
inline Rect SubtractRects(Rect a, const Rect& b) { a.Subtract(b); return a; }
}
""",
}

TEST = r"""
#include <array>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <utility>
#include <vector>
#include "pdf/paint_aggregator.h"

using namespace chrome_pdf;
constexpr int kView = 16, kDoc = 96;
const gfx::Rect kClip(0, 0, kView, kView);
using Pixels = std::array<std::array<int, kView>, kView>;

// Paints the way PaintManager and the engine do, one integer per pixel.
struct Viewer {
  Viewer() {
    for (auto& row : doc) for (int& pixel : row) pixel = ++version;
    aggregator.InvalidateRect(kClip);
    Paint(0);
  }
  int Chance(int n) { return static_cast<int>(random() % n); }
  void Scroll(int dx, int dy) {
    dx = std::clamp(left + dx, 0, kDoc - kView) - left;
    dy = std::clamp(top + dy, 0, kDoc - kView) - top;
    left += dx;
    if (dx) aggregator.ScrollRect(kClip, gfx::Vector2d(-dx, 0));
    top += dy;
    if (dy) aggregator.ScrollRect(kClip, gfx::Vector2d(0, -dy));
  }
  void Change(const gfx::Rect& rect) {
    for (int y = rect.y(); y < rect.bottom(); ++y)
      for (int x = rect.x(); x < rect.right(); ++x) doc[top + y][left + x] = ++version;
    aggregator.InvalidateRect(rect);
  }
  // Each painted part is left unfinished with a chance of `slow` in 4.
  void Paint(int slow) {
    if (!aggregator.HasPendingUpdate()) return;
    PaintAggregator::PaintUpdate update = aggregator.GetPendingUpdate();
    std::vector<PaintReadyRect> ready;
    std::vector<gfx::Rect> pending;
    for (const gfx::Rect& dirty : update.paint_rects) {
      const gfx::Rect rect = gfx::IntersectRects(dirty, kClip);
      if (rect.IsEmpty()) continue;
      const int cut = Chance(rect.height() + 1);
      for (const gfx::Rect& part :
           {gfx::Rect(rect.x(), rect.y(), rect.width(), cut),
            gfx::Rect(rect.x(), rect.y() + cut, rect.width(), rect.height() - cut)}) {
        if (part.IsEmpty()) continue;
        if (Chance(4) < slow) { pending.push_back(part); continue; }
        for (int y = part.y(); y < part.bottom(); ++y)
          for (int x = part.x(); x < part.right(); ++x) bitmap[y][x] = doc[top + y][left + x];
        ready.push_back(PaintReadyRect{part, std::nullopt});
      }
    }
    if (ready.empty() && pending.empty()) return;
    const bool done = pending.empty();
    aggregator.SetIntermediateResults(std::move(ready), std::move(pending));
    if (!done) return;
    const std::vector<PaintReadyRect> now = aggregator.TakeReadyRects();
    aggregator.ClearPendingUpdate();
    if (update.has_scroll) {
      const Pixels old = screen;
      for (int y = 0; y < kView; ++y)
        for (int x = 0; x < kView; ++x) {
          const int from_y = y - update.scroll_delta.y(), from_x = x - update.scroll_delta.x();
          if (from_y >= 0 && from_y < kView && from_x >= 0 && from_x < kView)
            screen[y][x] = old[from_y][from_x];
        }
    }
    for (const PaintReadyRect& part : now)
      for (int y = part.rect.y(); y < part.rect.bottom(); ++y)
        for (int x = part.rect.x(); x < part.rect.right(); ++x) screen[y][x] = bitmap[y][x];
  }
  // Finishes painting and counts the stale pixels, then repaints everything.
  int Stale() {
    for (int i = 0; i < 1000 && aggregator.HasPendingUpdate(); ++i) Paint(Chance(2));
    int stale = 0;
    for (int y = 0; y < kView; ++y)
      for (int x = 0; x < kView; ++x) stale += screen[y][x] != doc[top + y][left + x];
    aggregator.InvalidateRect(kClip);
    Paint(0);
    return stale;
  }
  std::mt19937 random{1};
  int version = 0, left = 0, top = 0;
  std::vector<std::array<int, kDoc>> doc{static_cast<size_t>(kDoc)};
  Pixels bitmap{}, screen{};
  PaintAggregator aggregator;
};

int main() {
  int failures = 0;
  // A change scrolls out of view and back again before it is painted.
  const std::vector<std::vector<std::pair<int, int>>> trips = {
      {{0, -20}, {0, 20}}, {{0, 20}, {0, -20}}, {{-20, 0}, {20, 0}}, {{20, 0}, {-20, 0}},
      {{0, -20}, {0, 19}, {0, 1}}, {{0, -9}, {0, -9}, {0, 18}},
      {{0, -20}, {0, 25}, {0, -5}}, {{0, -20}, {3, 0}, {0, 20}, {-3, 0}}};
  for (size_t i = 0; i < trips.size(); ++i) {
    Viewer viewer;
    viewer.Scroll(40, 40);
    viewer.Stale();
    viewer.Change(gfx::Rect(3, 4, 5, 6));
    for (auto [dx, dy] : trips[i]) viewer.Scroll(dx, dy);
    if (const int stale = viewer.Stale()) {
      ++failures;
      std::printf("FAIL trip %zu leaves %d stale pixels\n", i, stale);
    }
  }
  constexpr int kRuns = 30'000;
  int wrong = 0;
  Viewer viewer;
  for (int run = 0; run < kRuns; ++run) {
    for (int step = viewer.Chance(12) + 2; step; --step) {
      const int kind = viewer.Chance(20), amount = viewer.Chance(41) - 20;
      if (kind < 8) {
        viewer.Scroll(0, amount);
      } else if (kind < 10) {
        viewer.Scroll(amount, viewer.Chance(2) * amount);
      } else if (kind < 14) {
        const int x = viewer.Chance(kView), y = viewer.Chance(kView);
        viewer.Change(gfx::IntersectRects(
            kClip, gfx::Rect(x, y, viewer.Chance(6) + 1, viewer.Chance(6) + 1)));
      } else {
        viewer.Paint(2);
      }
    }
    wrong += viewer.Stale() != 0;
  }
  if (wrong) {
    ++failures;
    std::printf("FAIL %d of %d random runs leave stale pixels\n", wrong, kRuns);
  }
  if (!failures) std::puts("PASS PDF scrolls and invalidations combine without stale pixels");
  return failures != 0;
}
"""

with tempfile.TemporaryDirectory(prefix="vb-pdf-paint-") as temp:
    root = Path(temp)
    for name, text in STUBS.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("#pragma once\n" + text)
    # Quoted includes must resolve to the stand-ins, so copy the real files.
    for name in ("paint_aggregator.h", "paint_aggregator.cc", "paint_ready_rect.h"):
        (root / "pdf").mkdir(exist_ok=True)
        (root / "pdf" / name).write_bytes((PDF / name).read_bytes())
    (root / "test.cc").write_text(TEST)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-O1", "-g",
                    "-fsanitize=address,undefined", "-I.", "test.cc",
                    "pdf/paint_aggregator.cc", "-o", "test"], cwd=root, check=True)
    raise SystemExit(subprocess.run([root / "test"]).returncode)
