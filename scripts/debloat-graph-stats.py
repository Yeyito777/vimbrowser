#!/usr/bin/env python3
"""Summarize the compile work needed to build a target from a GN out dir.

Runs `ninja -t commands TARGET` (no compilation happens) and classifies every
command that building TARGET from scratch would run. This is a cheap,
machine-independent proxy for clean-build cost that works on hosts too small to
actually build Chromium:

  scripts/debloat-graph-stats.py out/Baseline_GN_x64 [--target libcef]
      [--json stats.json] [--compare other-stats.json] [--top 40]

Out dirs are resolved relative to backend/chromium. Generate one without
building via:

  CHROMIUM_BUILD_DIR=Foo_GN_x64 VIMBROWSER_GN_ONLY=1 scripts/build-chromium-cef.sh
"""

from __future__ import annotations

import argparse
import collections
import json
import re
import shlex
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
CHROMIUM = REPO / "backend" / "chromium"
NINJA = CHROMIUM / "third_party" / "ninja" / "ninja"

CXX_EXT = (".cc", ".cpp", ".cxx", ".c", ".mm", ".m", ".S", ".s", ".asm")


def bucket(path: str) -> str:
    """Group a source path into a reporting bucket (e.g. third_party/skia)."""
    p = path
    while p.startswith("../"):
        p = p[3:]
    parts = p.split("/")
    if parts[0] == "gen":
        return "gen/" + "/".join(parts[1:3]) if len(parts) > 2 else "gen"
    if parts[0] == "third_party" and len(parts) > 2:
        if parts[1] == "blink" and len(parts) > 3:
            return "/".join(parts[:4])
        return "/".join(parts[:2])
    if parts[0] in ("chrome", "components", "content", "services", "ui") and len(parts) > 2:
        return "/".join(parts[:3]) if parts[1] == "browser" else "/".join(parts[:2])
    return parts[0]


def classify(cmd: str):
    """Return (kind, source) for one ninja command line."""
    if " -c " in cmd and re.search(r"(^|/)clang(\+\+)?(\s|$)", cmd.split(" -c ")[0]):
        m = re.search(r" -c (\S+)", cmd)
        src = m.group(1) if m else ""
        if " -x c++-header " in cmd or " -x c-header " in cmd:
            return "pch", src
        if src.endswith(CXX_EXT):
            return "cxx", src
    if re.search(r"(^|/|\s)rustc(\s|$)", cmd) or "rustc_wrapper.py" in cmd:
        m = re.search(r"--crate-name[ =](\S+)", cmd)
        return "rust", m.group(1) if m else ""
    if re.search(r"(-fuse-ld=lld|ld\.lld|solink|\.so\b.*-Wl,)", cmd) and " -o " in cmd and " -c " not in cmd:
        return "link", ""
    if re.search(r"\b(llvm-)?ar\b", cmd.split()[0] if cmd.split() else ""):
        return "archive", ""
    if "python3" in cmd or ".py" in cmd:
        return "python-action", ""
    if cmd.startswith(("ln ", "cp ", "touch ", "rm ")) or "stamp" in cmd:
        return "copy/stamp", ""
    return "other", ""


def collect(out_dir: Path, target: str) -> dict:
    cmds = subprocess.run(
        [str(NINJA), "-C", str(out_dir), "-t", "commands", target],
        check=True, capture_output=True, text=True, errors="replace",
    ).stdout.splitlines()
    kinds = collections.Counter()
    cxx_buckets = collections.Counter()
    rust_crates = []
    for cmd in cmds:
        kind, src = classify(cmd)
        kinds[kind] += 1
        if kind == "cxx":
            cxx_buckets[bucket(src)] += 1
        elif kind == "rust":
            rust_crates.append(src)
    args = (out_dir / "args.gn").read_text() if (out_dir / "args.gn").exists() else ""
    return {
        "out_dir": str(out_dir),
        "target": target,
        "total_commands": len(cmds),
        "kinds": dict(kinds),
        "cxx_by_bucket": dict(cxx_buckets),
        "rust_crates": len(rust_crates),
        "args_gn": args,
    }


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out_dir")
    ap.add_argument("--target", default="libcef")
    ap.add_argument("--json")
    ap.add_argument("--compare", help="previous --json output to diff against")
    ap.add_argument("--top", type=int, default=30)
    a = ap.parse_args()

    out_dir = Path(a.out_dir)
    if not out_dir.is_absolute():
        out_dir = CHROMIUM / out_dir
    stats = collect(out_dir, a.target)
    if a.json:
        Path(a.json).write_text(json.dumps(stats, indent=1, sort_keys=True))

    base = json.loads(Path(a.compare).read_text()) if a.compare else None

    def delta(new, old):
        if base is None:
            return ""
        d = new - old
        pct = f" ({100.0 * d / old:+.1f}%)" if old else ""
        return f"  [{d:+d}{pct}]"

    print(f"{a.target} in {out_dir}")
    print(f"  total commands: {stats['total_commands']}"
          + delta(stats["total_commands"], base["total_commands"] if base else 0))
    for k in sorted(stats["kinds"], key=lambda k: -stats["kinds"][k]):
        old = base["kinds"].get(k, 0) if base else 0
        print(f"  {k:14s} {stats['kinds'][k]:7d}" + delta(stats["kinds"][k], old))
    print(f"  rust crates    {stats['rust_crates']:7d}"
          + delta(stats["rust_crates"], base["rust_crates"] if base else 0))

    print(f"\nTop {a.top} C/C++ compile buckets:")
    for b, n in collections.Counter(stats["cxx_by_bucket"]).most_common(a.top):
        old = base["cxx_by_bucket"].get(b, 0) if base else 0
        print(f"  {n:6d}  {b}" + delta(n, old))
    if base:
        changed = {
            b: stats["cxx_by_bucket"].get(b, 0) - base["cxx_by_bucket"].get(b, 0)
            for b in set(stats["cxx_by_bucket"]) | set(base["cxx_by_bucket"])
        }
        print(f"\nLargest C/C++ bucket changes vs {a.compare}:")
        for b, d in sorted(changed.items(), key=lambda kv: kv[1])[: a.top]:
            if d:
                print(f"  {d:+6d}  {b}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
