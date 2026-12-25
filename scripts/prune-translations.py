#!/usr/bin/env python3
"""Remove the engine's string translations that we don't build.

Usage: scripts/prune-translations.py [LANGUAGE...]
Without arguments everything but English and British English goes. Drops the
<output> and <file> entries of .grd files, the .gritdeps lines and the .xtb
files (in sparse checkouts too). Safe to run again.
"""
from pathlib import Path
import re
import subprocess
import sys

ENGINE = Path(__file__).resolve().parents[1] / "backend/chromium"
KEEP = {"en", "en-GB"}
# The <permission> element shows its text in the language of the page, so Blink
# compiles in every one of these (generate_permission_element_grd.py).
USED = "permission_element_strings"


def git(*args):
    return subprocess.run(["git", "-C", ENGINE, *args], check=True, text=True,
                          stdout=subprocess.PIPE).stdout


def main():
    drop = set(sys.argv[1:])
    unwanted = lambda lang: lang in drop if drop else lang not in KEEP
    gone = set()
    for name in git("ls-files", "*.grd", ":!tools/grit").splitlines():
        path = ENGINE / name
        if not path.exists():  # sparse: these have no translations
            continue
        lines = path.read_text().splitlines(keepends=True)
        kept = []
        for line in lines:
            entry = re.match(r'\s*<(output|file) .*lang="([^"]+)" />$', line)
            if entry and unwanted(entry[2]) and (entry[1] == "output" or USED not in line):
                if entry[1] == "file":
                    source = re.search(r'path="([^"]+)"', line)[1]
                    gone.add(str(Path(name).parent / source))
                continue
            kept.append(line)
        if kept != lines:
            path.write_text("".join(kept))
    for name in git("ls-files", "*.gritdeps").splitlines():
        path = ENGINE / name
        if path.exists():
            path.write_text("".join(line for line in path.read_text().splitlines(keepends=True)
                                    if line.strip() not in gone))
    tracked = set(git("ls-files", "*.xtb").splitlines())
    if tracked & gone:
        git("rm", "-q", "--sparse", "--", *sorted(tracked & gone))
    print(f"removed {len(tracked & gone)} translations, {len(tracked - gone)} left")


if __name__ == "__main__":
    main()
