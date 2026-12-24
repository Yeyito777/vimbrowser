#!/usr/bin/env python3
"""Checks the cursor drawings compiled into the browser.

Usage: tests/cursor_art_test.py

They are used where no platform cursor exists, mainly for the pointer that is
painted into captured tabs. Every cursor in cursor_util.cc needs a drawing, and
each drawing's path data has to be consistent, because a wrong offset there
would crash the browser.
"""

import json
import pathlib
import re
import subprocess
import sys
import tempfile

CHROMIUM = pathlib.Path(__file__).resolve().parent.parent / "backend/chromium"
GENERATOR = CHROMIUM / "ui/wm/core/generate_cursor_art.py"
DRAWINGS = CHROMIUM / "ui/resources/vector/common/pointers"
POINTS_PER_VERB = {"M": 1, "L": 1, "C": 3, "Z": 0, "O": 2}


def generate(inputs, output):
    return subprocess.run(
        [sys.executable, GENERATOR, "--output", output, *inputs],
        capture_output=True, text=True)


def body(text, name):
    return re.search(rf"{name}\[\] = ?\{{?(.*?)\}}?;", text, re.S).group(1)


def main():
    build = (CHROMIUM / "ui/wm/BUILD.gn").read_text()
    names = re.findall(r'"\$_drawings/(\w+\.json)"', build)
    with tempfile.TemporaryDirectory() as directory:
        output = pathlib.Path(directory) / "cursor_art.h"
        result = generate([DRAWINGS / name for name in names], output)
        assert result.returncode == 0, result.stderr
        text = output.read_text()

        # An unsupported feature has to fail the build, not vanish.
        drawing = json.loads((DRAWINGS / "left_ptr.json").read_text())
        drawing["layers"][0]["shapes"][0]["it"][0]["ks"]["a"] = 1
        changed = pathlib.Path(directory) / "left_ptr.json"
        changed.write_text(json.dumps(drawing))
        assert generate([changed], output).returncode != 0

    verbs = "".join(re.findall(r'"(\w+)"', body(text, "kCursorVerbs")))
    points = [p for p in body(text, "kCursorPoints").split(",") if p.strip()]
    shapes = [
        [int(n) for n in row] for row in re.findall(
            r"^    \{(\d+), (\d+), (\d+), .*\},$", text, re.M)
    ]
    for first_verb, count, first_point in shapes:
        path = verbs[first_verb:first_verb + count]
        assert len(path) == count and path[0] in "MO", path
        used = 2 * sum(POINTS_PER_VERB[verb] for verb in path)
        assert first_point + used <= len(points), (first_point, used)

    arts = {
        name: (int(first), int(count)) for name, first, count in re.findall(
            r"CursorArt (k\w+Art) = \{(\d+), (\d+), \w+\};", text)
    }
    covered = [i for f, c in arts.values() for i in range(f, f + c)]
    assert sorted(covered) == list(range(len(shapes)))
    used = set(re.findall(
        r"\bk\w+Art\b", (CHROMIUM / "ui/wm/core/cursor_util.cc").read_text()))
    assert used == set(arts), used ^ set(arts)
    print(f"PASS {len(arts)} cursors, {len(shapes)} shapes")


if __name__ == "__main__":
    main()
