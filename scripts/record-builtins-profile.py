#!/usr/bin/env python3
"""Record the profile of the V8 builtins that differ from Chrome's.

  git clone https://github.com/WebKit/JetStream
  python3 scripts/record-builtins-profile.py --work W --jetstream JetStream

W is a working directory that scripts/v8-conformance.py has set up. Run it
after a change to a builtin, on Linux x64. It builds d8 twice, runs
JetStream in the one with counters (about five minutes) and rewrites
backend/chromium/v8/tools/builtins-pgo/changed-builtins.profile with the
entries of every builtin that Chrome's profile no longer fits. Then it checks
that no builtin is rejected any more. x64 and arm64 share the profile.
docs/engine.md says what the profile is for.
"""

from __future__ import annotations

import argparse
import importlib.util
import re
import subprocess
import sys
import tempfile
from pathlib import Path

SCRIPTS = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location(
    "fetch", SCRIPTS / "fetch-builtins-profile.py")
fetch = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fetch)

# What BUILD.gn passes for x64, because some of it changes a builtin's hash.
MKSNAPSHOT = """--turbo_instruction_scheduling --turbo-always-optimize-spills
--target_os=linux --target_arch=x64 --predictable --no-use-ic
--turbo-elide-frames --embedded_variant Default --random-seed 314159265
--no-native-code-counters --concurrent-builtin-generation
--warn-about-builtin-profile-data""".split()


def rejected(build: Path, profile: str) -> set[str]:
    """Builtins whose code is not the one that the profile was made from."""
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        (folder / "profile").write_text(profile)
        log = subprocess.run(
            [build / "mksnapshot", *MKSNAPSHOT,
             "--embedded_src", folder / "embedded.S",
             "--startup_blob", folder / "snapshot_blob.bin",
             f"--turbo-profiling-input={folder / 'profile'}"],
            cwd=build, check=True, text=True, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT).stdout
    return set(re.findall(r"Rejected profile data for (\S+)", log))


def main() -> int:
    parser = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--work", type=Path, required=True,
                        help="working directory of v8-conformance.py")
    parser.add_argument("--jobs", default="8")
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--jetstream", type=Path)
    source.add_argument("--log", type=Path,
                        help="use this recording instead of making one")
    args = parser.parse_args()

    conformance = [sys.executable, SCRIPTS / "v8-conformance.py", "--work",
                   args.work, "--jobs", args.jobs, "build", "--side", "ours",
                   "--config"]
    out = args.work.resolve() / "ours/v8/out"
    subprocess.run([*conformance, "release"], check=True)
    with tempfile.TemporaryDirectory() as folder:
        log = args.log
        if not log:
            log = Path(folder) / "builtins.log"
            subprocess.run([*conformance, "profiling"], check=True)
            subprocess.run([out / "profiling/d8",
                            f"--turbo-profiling-output={log}", "cli.js"],
                           cwd=args.jetstream, check=True)
        hints = Path(folder) / "hints"
        subprocess.run([sys.executable, fetch.TOOLS_DIR / "get_hints.py", log,
                        hints], check=True)
        recorded = hints.read_text().splitlines(keepends=True)

    chrome = fetch.download(fetch.v8_version()).decode()
    changed = rejected(out / "release", chrome)
    entries = [line for line in recorded if fetch.builtin(line) in changed]
    unused = changed - {fetch.builtin(line) for line in entries}
    # JetStream never runs these. They only lose Chrome's entries.
    ours = "".join(
        entries + [f"{fetch.NO_DATA},{name}\n" for name in sorted(unused)])
    fetch.OURS.write_text(ours)
    print(f"{len(changed)} builtins differ from Chrome's, "
          f"{len(unused)} of them without entries")
    left = rejected(out / "release", fetch.merge(chrome, ours))
    if left:
        print("still rejected: " + ", ".join(sorted(left)), file=sys.stderr)
    return bool(left)


if __name__ == "__main__":
    raise SystemExit(main())
