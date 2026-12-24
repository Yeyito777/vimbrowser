#!/usr/bin/env python3
"""Download Google's PGO profile for the pinned Chromium branch.

The profile is what official Chrome of the same version is optimized with. Its
name comes from chrome/build/<target>.pgo.txt, which Chromium updates with every
release. After moving to another version, add the SHA-256 this script prints.
"""

from __future__ import annotations

import argparse
import gzip
import hashlib
import os
import platform
import re
import sys
import tempfile
import urllib.request
from pathlib import Path


CHROMIUM_DIR = Path(__file__).resolve().parent.parent / "backend" / "chromium"
PROFILE_DIR = CHROMIUM_DIR / "chrome" / "build" / "pgo_profiles"
URL = "https://storage.googleapis.com/chromium-optimization-profiles/pgo_profiles/"
SHA256 = {
    "chrome-linux-7727-1776705913-afb927c3a85b4065c404d420fb4b08a6a33c6e05-"
    "28a07e557442e02ad4c17b81d86bba310dfc180a.profdata":
        "dbe9e75f7d0b13363557c9b514118340af104233b44e040daf112786f424cc04",
    "chrome-mac-arm-7727-1776722136-630231d2cef192197c3e4574135f4eb98aa6077d-"
    "c5d9e0e989255877d4a628006a3cbd4d5ef58549.profdata":
        "35b37dcf87192df765192dfca7d6dab6fcd6443f66be6654f26973b04272673a",
}


def digest(path: Path) -> str:
    result = hashlib.sha256()
    with path.open("rb") as file:
        while chunk := file.read(1 << 20):
            result.update(chunk)
    return result.hexdigest()


def fetch(target: str) -> Path:
    name = (CHROMIUM_DIR / "chrome" / "build" / f"{target}.pgo.txt").read_text().strip()
    if not re.fullmatch(rf"chrome-{re.escape(target)}-[0-9a-f-]+\.profdata", name):
        raise RuntimeError(f"unexpected profile name {name!r}")
    expected = SHA256.get(name)
    destination = PROFILE_DIR / name
    if expected and destination.exists() and digest(destination) == expected:
        return destination

    print(f"[+] Fetching PGO profile {name}", file=sys.stderr, flush=True)
    PROFILE_DIR.mkdir(parents=True, exist_ok=True)
    # Stored compressed: about 80 MB instead of 290.
    request = urllib.request.Request(URL + name, headers={"Accept-Encoding": "gzip"})
    handle, temporary = tempfile.mkstemp(dir=PROFILE_DIR, prefix=".profile-")
    try:
        with os.fdopen(handle, "wb") as output, urllib.request.urlopen(
            request, timeout=60
        ) as response:
            body = response
            if response.headers.get("Content-Encoding") == "gzip":
                body = gzip.GzipFile(fileobj=response)
            while chunk := body.read(1 << 20):
                output.write(chunk)
        actual = digest(Path(temporary))
        if actual != expected:
            raise RuntimeError(
                f"{name} has SHA-256 {actual}, expected "
                f"{expected or 'an entry in ' + Path(__file__).name}"
            )
        os.chmod(temporary, 0o644)
        os.replace(temporary, destination)
    finally:
        Path(temporary).unlink(missing_ok=True)

    # Profiles of earlier versions.
    for old in PROFILE_DIR.glob(f"chrome-{target}-[0-9]*.profdata"):
        if old != destination:
            old.unlink()
    return destination


def main() -> int:
    default = "mac-arm" if platform.system() == "Darwin" else "linux"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", choices=("linux", "mac-arm"), default=default)
    try:
        print(fetch(parser.parse_args().target))
    except (OSError, RuntimeError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
