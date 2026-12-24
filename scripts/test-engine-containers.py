#!/usr/bin/env python3
"""Check growing, swapping and moving of Blink's Vector, Deque and HashTable.

python3 scripts/test-engine-containers.py backend/chromium/out/Release_GN_x64

Compiles test-engine-containers.cc like Blink's heap code, with temporary
outputs. Needs a generated output directory, but nothing in it has to be built.
--source checks another Chromium tree with that directory's configuration.
"""
import argparse
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
WTF = "third_party/blink/renderer/platform/wtf/"


def flags(out, source):
    """The flags of Blink's heap target without modules and plugins."""
    ninja = out / "obj/third_party/blink/renderer/platform/heap/heap.ninja"
    values = dict(re.findall(r"^(defines|include_dirs|cflags|cflags_cc) = (.*)$",
                             ninja.read_text(), re.M))
    text = " ".join(values.get(name, "") for name in
                    ("defines", "include_dirs", "cflags", "cflags_cc"))
    words = shlex.split(text.replace("$ ", " ").replace("$:", ":")
                        .replace("\\$", "$"))
    result = []
    skip_next = False
    for i, word in enumerate(words):
        if skip_next:
            skip_next = False
        elif word == "-Xclang":
            # These load plugins and modules.
            skip_next = True
        elif "module" not in word.lower() and not word.startswith(
                ("-fprofile", "-fcrash-diagnostics")):
            if source and word.startswith("-I../.."):
                word = f"-I{source}{word[len('-I../..'):]}"
            result.append(word)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("out", type=Path)
    parser.add_argument("--source", type=Path)
    options = parser.parse_args()
    out = options.out.resolve()
    chromium = out.parents[1]
    source = options.source.resolve() if options.source else None
    compiler = chromium / "third_party/llvm-build/Release+Asserts/bin/clang++"
    command = [
        compiler, *flags(out, source), "-Wno-unused-command-line-argument",
        # Failed checks crash without a message, which needs no other code.
        "-DOFFICIAL_BUILD",
    ]
    if not (out / "gen/third_party/libc++/src/include/vector").exists():
        # Only a build copies the headers of the C++ library.
        command += ["-isystem", chromium / "third_party/libc++/src/include",
                    "-isystem", chromium / "buildtools/third_party/libc++"]
    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / "containers"
        subprocess.run([
            *command, HERE / "test-engine-containers.cc",
            (source or chromium) / WTF / "atomic_operations.cc",
            "-nostdlib++", "-fuse-ld=lld", "-o", binary,
        ], cwd=out, check=True, timeout=300)
        subprocess.run([binary], check=True, timeout=60)


if __name__ == "__main__":
    main()
