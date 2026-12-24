#!/usr/bin/env python3
"""Check that libcef exports exactly the CEF functions the shell uses.

usage: check-cef-exports.py LIBCEF PROGRAM... [--loader libcef_dll_dylib.cc]

LIBCEF is libcef.so or the macOS framework binary, PROGRAM the shell and its
helpers. A program uses a function when it imports it (Linux), or when it holds
its name for dlsym: vimbrowser_control_backend_build, and on macOS every entry
of the table in libcef_dll_dylib.cc. The macOS loader stops at the first entry
the framework lacks, so pass the wrapper's copy of that file there.
"""
import argparse
import pathlib
import re
import shutil
import subprocess
import sys

NAME = re.compile(r"(?:cef|vimbrowser)_[a-z0-9_]+")
# Certificate code stays as it is, used or not.
KEPT = {"cef_is_cert_status_error"}


def symbols(path, *options):
    tool = shutil.which("nm") or shutil.which("llvm-nm")
    if not tool:
        sys.exit("error: nm not found")
    out = subprocess.run([tool, *options, str(path)], check=True,
                         stdout=subprocess.PIPE, text=True).stdout
    words = (line.split()[-1].split("@")[0] for line in out.splitlines() if line)
    if sys.platform == "darwin":
        words = (word.removeprefix("_") for word in words)
    return {word for word in words if NAME.fullmatch(word)}


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("library", type=pathlib.Path)
    parser.add_argument("programs", type=pathlib.Path, nargs="+")
    parser.add_argument("--loader", type=pathlib.Path)
    args = parser.parse_args()

    mac = sys.platform == "darwin"
    exported = symbols(args.library, *(["-gU"] if mac else ["-D", "--defined-only"]))
    if not exported:
        sys.exit(f"error: no CEF functions exported by {args.library}")

    used = set()
    for program in args.programs:
        if not mac:
            used |= symbols(program, "-D", "--undefined-only")
        data = program.read_bytes()
        used |= {name for name in exported if f"\0{name}\0".encode() in data}
    if args.loader:
        table = set(re.findall(r"^INIT_ENTRY\((\w+)\);", args.loader.read_text(), re.M))
        if not table:
            sys.exit(f"error: no loader table in {args.loader}")
        used |= table

    missing = sorted(used - exported)
    unused = sorted(exported - used - KEPT)
    for name in missing:
        print(f"missing from libcef: {name}")
    for name in unused:
        print(f"exported but unused: {name}")
    if missing or unused:
        return 1
    print(f"[+] libcef exports the {len(exported)} functions the shell uses.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
