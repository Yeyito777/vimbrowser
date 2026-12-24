#!/usr/bin/env python3
"""Check that a failed CHECK stops the process as it does in official Chrome.

python3 scripts/test-engine-checks.py

Compiles test-engine-checks.cc with base's own headers, without a Chromium build.
Each failed check must be fatal, evaluate its condition once, stop at an address of
its own and raise a signal that EnableInProcessStackDumping() handles, so that
crashes still leave a stack trace.
"""
import argparse
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
CHROMIUM = HERE.parent / "backend/chromium"
ALLOCATOR = CHROMIUM / "base/allocator/partition_allocator/src"
# The generated headers that base's check headers read, and the headers that name
# their flags. Every flag is off but those of the platform.
GENERATED = {
    "base/debug/debugging_buildflags.h": ("", ["base/dcheck_is_on.h", "base/logging.h"]),
    "base/fuzzing_buildflags.h": ("", ["base/immediate_crash.h"]),
    "base/tracing_buildflags.h": ("", ["base/trace_event/base_tracing_forward.h"]),
    "partition_alloc/buildflags.h": ("PA_", [
        f"base/allocator/partition_allocator/src/partition_alloc/{name}"
        for name in ("build_config.h", "partition_alloc_base/compiler_specific.h",
                     "pointers/raw_ptr_exclusion.h")]),
}
PLATFORM = {"IS_POSIX", "IS_APPLE", "IS_MAC"} if sys.platform == "darwin" else {"IS_POSIX", "IS_LINUX"}
FAILURES = ("check", "check_op", "check_deref", "notreached", "first", "second")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--compiler", default=shutil.which("clang++") or "clang++")
    options = parser.parse_args()
    dumping = (CHROMIUM / "base/debug/stack_trace_posix.cc").read_text()
    dumping = dumping[dumping.index("bool EnableInProcessStackDumping() {"):]
    handled = {getattr(signal, name) for name in
               re.findall(r"sigaction\((SIG\w+), &action", dumping)}
    with tempfile.TemporaryDirectory() as directory:
        for name, (prefix, readers) in GENERATED.items():
            text = "".join((CHROMIUM / reader).read_text() for reader in readers)
            flags = set(re.findall(rf"\b{prefix}BUILDFLAG\((\w+)\)", text))
            if not prefix:  # build/build_config.h has these.
                flags = {flag for flag in flags if not flag.startswith("IS_")}
            path = Path(directory) / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(f'#include "{"partition_alloc" if prefix else "build"}/buildflag.h"\n'
                            + "".join(f"#define {prefix}BUILDFLAG_INTERNAL_{flag}() "
                                      f"({int(flag in PLATFORM)})\n" for flag in sorted(flags)))
        binary = Path(directory) / "checks"
        subprocess.run([options.compiler, "-std=c++20", "-O2", "-DNDEBUG", "-w",
                        "-fno-exceptions", "-fno-rtti", f"-I{directory}", f"-I{CHROMIUM}",
                        f"-I{ALLOCATOR}", f"-I{CHROMIUM / 'third_party/abseil-cpp'}",
                        HERE / "test-engine-checks.cc", "-o", binary], check=True, timeout=120)

        def run(which):
            result = subprocess.run([binary, which], capture_output=True, text=True,
                                    check=True, timeout=30)
            return result.stdout.split()

        assert run("pass") == ["2"], "a passing check stopped or ran twice"
        addresses = set()
        for which in FAILURES:
            number, address, evaluated = run(which)
            assert int(number) in handled, f"{which}: signal {number} leaves no stack trace"
            assert int(evaluated) == (which == "check"), f"{which}: evaluated {evaluated} times"
            addresses.add(address)
        assert len(addresses) == len(FAILURES), "two checks stop at one address"
        # Nothing of a plain check's condition may be left in the program.
        assert b"value != 1" not in binary.read_bytes(), "the condition text is kept"
    print(f"{len(FAILURES)} failed checks stop at their own address, with a stack trace")


if __name__ == "__main__":
    main()
