#!/usr/bin/env python3
"""Download Chrome's profile for V8's builtins and adapt it to our V8.

V8's embedded builtins are laid out after a profile that Google publishes for
each V8 version; x64 and arm64 share it. A profile only fits a builtin whose
code is unchanged. For the ones we changed, the entries come from
changed-builtins.profile, recorded from our own V8 by
record-builtins-profile.py. Builtins that fit neither are built without a
profile, and mksnapshot lists them.
"""

from __future__ import annotations

import hashlib
import os
import re
import sys
import tempfile
import urllib.request
from pathlib import Path


V8_DIR = Path(__file__).resolve().parent.parent / "backend" / "chromium" / "v8"
TOOLS_DIR = V8_DIR / "tools" / "builtins-pgo"
OURS = TOOLS_DIR / "changed-builtins.profile"
DESTINATION = TOOLS_DIR / "profiles" / "x64.profile"
URL = "https://storage.googleapis.com/chromium-v8-builtins-pgo/by-version/"
SHA256 = {
    "14.7.173.20":
        "ba7762fe2e2de1c08e31ca8ac297c9a4c3304b8536ea919938f8c472e5361028",
}


# Marks a changed builtin that the recording never ran.
NO_DATA = "no_data"


def v8_version() -> str:
    text = (V8_DIR / "include" / "v8-version.h").read_text()
    return ".".join(
        re.search(rf"#define V8_{part} (\d+)", text)[1]
        for part in ("MAJOR_VERSION", "MINOR_VERSION", "BUILD_NUMBER",
                     "PATCH_LEVEL"))


def download(version: str) -> bytes:
    """Returns Chrome's profile, from the last download if there is one."""
    expected = SHA256.get(version)
    cached = DESTINATION.with_name(f"chrome-{version}.profile")
    if cached.exists():
        data = cached.read_bytes()
        if hashlib.sha256(data).hexdigest() == expected:
            return data
    print(f"[+] Fetching V8 builtins profile {version}", file=sys.stderr,
          flush=True)
    with urllib.request.urlopen(f"{URL}{version}/x64.profile",
                                timeout=60) as response:
        data = response.read()
    actual = hashlib.sha256(data).hexdigest()
    if actual != expected:
        raise RuntimeError(
            f"profile of V8 {version} has SHA-256 {actual}, expected "
            f"{expected or 'an entry in ' + Path(__file__).name}")
    for old in DESTINATION.parent.glob("chrome-*.profile"):
        old.unlink()
    write(cached, data)
    return data


def write(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    handle, temporary = tempfile.mkstemp(dir=path.parent, prefix=".profile-")
    try:
        with os.fdopen(handle, "wb") as file:
            file.write(data)
        os.chmod(temporary, 0o644)
        os.replace(temporary, path)
    finally:
        Path(temporary).unlink(missing_ok=True)


def builtin(line: str) -> str:
    return line.rstrip("\n").split(",", 2)[1]


def merge(chrome: str, ours: str) -> str:
    """Replaces everything Chrome's profile says about the builtins in ours."""
    own = ours.splitlines(keepends=True)
    changed = {builtin(line) for line in own}
    return "".join(
        [line for line in own if not line.startswith(NO_DATA)] +
        [line for line in chrome.splitlines(keepends=True)
         if builtin(line) not in changed])


def main() -> int:
    try:
        chrome = download(v8_version()).decode()
        profile = merge(chrome, OURS.read_text()).encode()
        # An unchanged profile must not rebuild the builtins.
        if not DESTINATION.exists() or DESTINATION.read_bytes() != profile:
            write(DESTINATION, profile)
    except (OSError, RuntimeError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
