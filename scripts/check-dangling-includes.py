#!/usr/bin/env python3
"""Find #includes in a target's compile closure that nothing can satisfy.

Removing a GN generator rule (proto descriptors, mojom, buildflags, grit, ...)
while a surviving source still includes its output is invisible to incremental
builds: the stale generated header is still in the old out dir. Only a clean
build fails, hours in. This check finds that class of bug in about a minute,
without compiling:

  scripts/check-dangling-includes.py out/Debloat_GN_x64 [--target libcef]

For every C/C++ compile command `ninja -t commands TARGET` would run, scan the
source's quoted #includes (recursively through first-party headers) and report
paths that are neither a file in the checkout (relative to the source dir or
any -I/-isystem dir) nor an output of any ninja edge. Includes inside
platform/feature conditionals that are off are reported too, so treat output as
candidates: a hit is real if the include is reachable under the current config.
Exit status is 1 when candidates are found.
"""

from __future__ import annotations

import argparse
import os
import re
import shlex
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
CHROMIUM = REPO / "backend" / "chromium"
NINJA = CHROMIUM / "third_party" / "ninja" / "ninja"
INCLUDE_RE = re.compile(rb'^\s*#\s*(?:include|import)\s+"([^"]+)"', re.M)
# Only generated-looking names are reported by default; missing hand-written
# headers are almost always behind an inactive platform #if.
GENERATED_HINT = re.compile(
    r"(\.descriptor\.h|\.pb(zero)?\.h|\.pb\.h|mojom[^/]*\.h|buildflags\.h|"
    r"_jni\.h|^grit/|/grit/|\.gen\.h|_generated|\.inc$|\.ipp\.h|features\.h$|"
    r"switches\.h$|_strings\.h$|resources\.h$)"
)


def ninja(out_dir: Path, *args: str) -> str:
    return subprocess.run(
        [str(NINJA), "-C", str(out_dir), *args],
        check=True, capture_output=True, text=True, errors="replace",
    ).stdout


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out_dir")
    ap.add_argument("--target", default="libcef")
    ap.add_argument("--dump-closure", metavar="FILE",
                    help="also write every resolved source/header path (relative to backend/chromium)")
    ap.add_argument("--all-includes", action="store_true",
                    help="report every unresolved include, not only generated-looking ones")
    a = ap.parse_args()

    out_dir = Path(a.out_dir)
    if not out_dir.is_absolute():
        out_dir = CHROMIUM / out_dir

    outputs = set()
    for line in ninja(out_dir, "-t", "targets", "all").splitlines():
        name = line.rsplit(":", 1)[0].strip()
        if name:
            outputs.add(os.path.normpath(str(out_dir / name)))

    work = []  # (source path, include dirs)
    for cmd in ninja(out_dir, "-t", "commands", a.target).splitlines():
        if " -c " not in cmd or "clang" not in cmd.split(" -c ")[0]:
            continue
        try:
            argv = shlex.split(cmd)
        except ValueError:
            continue
        dirs, src = [], None
        for i, arg in enumerate(argv):
            for flag in ("-I", "-isystem", "-iquote"):
                if arg == flag and i + 1 < len(argv):
                    dirs.append(argv[i + 1])
                elif arg.startswith(flag) and len(arg) > len(flag):
                    dirs.append(arg[len(flag):])
            if arg == "-c" and i + 1 < len(argv):
                src = argv[i + 1]
        if src:
            work.append((os.path.normpath(str(out_dir / src)),
                         [os.path.normpath(str(out_dir / d)) for d in dirs]))

    def exists(p: str) -> bool:
        return p in outputs or os.path.isfile(p)

    seen: set[tuple[str, tuple[str, ...]]] = set()
    closure: set[str] = set()
    hits: dict[str, set[str]] = {}
    for src, dirs in work:
        stack = [src]
        key_dirs = tuple(dirs)
        while stack:
            path = stack.pop()
            if (path, key_dirs) in seen:
                continue
            seen.add((path, key_dirs))
            try:
                data = Path(path).read_bytes()
            except OSError:
                continue
            for m in INCLUDE_RE.finditer(data):
                inc = m.group(1).decode(errors="replace")
                cands = [os.path.normpath(os.path.join(os.path.dirname(path), inc))]
                cands += [os.path.normpath(os.path.join(d, inc)) for d in dirs]
                found = next((c for c in cands if exists(c)), None)
                if found:
                    closure.add(found)
                    # Recurse only into first-party, on-disk headers.
                    if os.path.isfile(found) and "/third_party/" not in found[len(str(CHROMIUM)):]:
                        stack.append(found)
                    continue
                if a.all_includes or GENERATED_HINT.search(inc):
                    hits.setdefault(inc, set()).add(os.path.relpath(path, CHROMIUM))

    if a.dump_closure:
        root = str(CHROMIUM) + "/"
        Path(a.dump_closure).write_text("".join(
            p[len(root):] + "\n" for p in sorted(closure | {s for s, _ in work}) if p.startswith(root)))
    for inc in sorted(hits):
        users = sorted(hits[inc])
        print(f"{inc}\n    included by {users[0]}" + (f" (+{len(users) - 1} more)" if len(users) > 1 else ""))
    print(f"\n{len(hits)} unresolved include(s) across {len(work)} compile commands", file=sys.stderr)
    return 1 if hits else 0


if __name__ == "__main__":
    sys.exit(main())
