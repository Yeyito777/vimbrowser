#!/usr/bin/env python3
"""Compare the vector loops of Blink's strings with the Highway ones before.

python3 scripts/test-engine-character-vectors.py [--bench]

Compiles test-engine-character-vectors.cc with character_vectors.h alone and the
checkout's Highway headers, so this needs no Chromium build. --bench also prints
the time per call both ways.
"""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
CHROMIUM = HERE.parent / "backend/chromium"
HEADER = CHROMIUM / ("third_party/blink/renderer/platform/wtf/text/"
                     "character_vectors.h")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--compiler", default=shutil.which("clang++") or "clang++")
    parser.add_argument("--bench", action="store_true")
    options = parser.parse_args()
    # The test has the few names that the header takes from other headers.
    header = re.sub(r'^#include ".*\n', "", HEADER.read_text(), flags=re.M)
    with tempfile.TemporaryDirectory() as directory:
        (Path(directory) / HEADER.name).write_text(header)
        # Highway asks for its largest baseline; Chromium's is SSE3 on x64.
        machine = subprocess.run([options.compiler, "-dumpmachine"], check=True,
                                 capture_output=True, text=True).stdout
        target = ["-msse3"] if machine.startswith("x86_64") else []
        for name, flags in (("test", ["-O1", "-fsanitize=address,undefined",
                                      "-fno-sanitize-recover=all"]),
                            ("bench", ["-O2", "-fno-slp-vectorize", "-DNDEBUG"])):
            if name == "bench" and not options.bench:
                continue
            binary = Path(directory) / name
            subprocess.run([options.compiler, "-std=c++20", "-Wall", "-Wextra", "-Werror",
                            *target, *flags, f"-I{directory}",
                            "-isystem", CHROMIUM / "third_party/highway/src",
                            HERE / "test-engine-character-vectors.cc", "-o", binary],
                           check=True, timeout=120)
            subprocess.run([binary, name], check=True, timeout=60)


if __name__ == "__main__":
    main()
