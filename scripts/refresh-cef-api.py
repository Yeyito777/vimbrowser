#!/usr/bin/env python3
"""Regenerate the in-tree CEF C bridge and its matching platform hashes."""

import json
import os
from pathlib import Path
import sys


def main():
    cef = Path(__file__).resolve().parents[1] / "backend/chromium/cef"
    os.chdir(cef)
    sys.path.insert(0, str(cef / "tools"))
    from cef_api_hash import CefApiHasher
    from translator import translate
    from version_util import EXP_VERSION

    # In this fork CEF and Chromium are vendored in the same repository.
    # Preserve the upstream stamp and our tracked-file rules.
    count = translate(str(cef), bindings_only=True)
    hasher = CefApiHasher(str(cef / "include"), None)
    hashes = hasher.calculate(EXP_VERSION, [])
    if set(hashes) != {"linux", "mac"}:
        raise RuntimeError(f"Incomplete CEF API hashes: {sorted(hashes)}")
    path = cef / "cef_api_untracked.json"
    versions = json.loads(path.read_text())
    current = versions["hashes"][str(EXP_VERSION)]
    if any(current.get(k) != v for k, v in hashes.items()):
        current.update(hashes)
        path.write_text(json.dumps(versions, sort_keys=True, indent=2))
        count += 1
    print(f"Updated {count} CEF files.")


if __name__ == "__main__":
    main()
