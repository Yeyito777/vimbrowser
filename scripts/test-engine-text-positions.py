#!/usr/bin/env python3
"""Compare Blink's compact text positions with a full table of every character.

python3 scripts/test-engine-text-positions.py [--bench]

Compiles test-engine-text-positions.cc with glyph_position_index.h alone. It has
its own small versions of Blink's types, so this needs no Chromium build.
--bench also prints how long measuring and breaking text takes both ways.
"""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
HEADER = HERE.parent / ("backend/chromium/third_party/blink/renderer/platform/fonts/"
                        "shaping/glyph_position_index.h")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--compiler", default=shutil.which("clang++") or "g++")
    parser.add_argument("--bench", action="store_true")
    options = parser.parse_args()
    # The test has the few types that the header takes from other headers.
    header = re.sub(r'^#include ".*\n', "", HEADER.read_text(), flags=re.M)
    with tempfile.TemporaryDirectory() as directory:
        (Path(directory) / HEADER.name).write_text(header)
        for name, flags in (("checked", ["-O1", "-fsanitize=address,undefined",
                                         "-fno-sanitize-recover=all"]),
                            ("bench", ["-O2", "-DNDEBUG"])):
            if name == "bench" and not options.bench:
                continue
            binary = Path(directory) / name
            subprocess.run([options.compiler, "-std=c++20", "-Wall", "-Wextra", "-Werror",
                            *flags, f"-I{directory}", HERE / "test-engine-text-positions.cc",
                            "-o", binary], check=True, timeout=120)
            subprocess.run([binary, name], check=True, timeout=60)


if __name__ == "__main__":
    main()
