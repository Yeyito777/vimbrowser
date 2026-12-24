#!/usr/bin/env python3
"""Keyboard use of a page's permission prompt, with real keys on a private Xvfb.

The prompt starts on its refusing button. Tab and Shift+Tab move between its two
buttons and stay inside it, Space and Return press the focused one, and Escape
always refuses. Nothing but moving to Allow and pressing it grants anything, the
page sees none of these keys, and outside the prompt they work as before.

Run on a Linux builder: python3 tests/engine_dialog_keys_test.py RELEASE/vimbrowser
Builds from 250aaf8c78 (July 2026) until the fix fail "refusals": Return on the
refusing button went to the default button, which allows.
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import json
from pathlib import Path
import tempfile
import time
import traceback

from engine_dialog import Input, active_page, focused_button
from engine_frames_test import site
from engine_harness import launch, until
from engine_permission_test import (answer, ask, load_handle, read_handle, settled,
                                    store_handle)
from engine_popup_test import native_windows

REFUSE, ALLOW = 0, 1
MOVES = ("Tab", "Shift+Tab")

# Every way out that must not grant, each from a new prompt.
REFUSALS = (
    ("space",), ("Return",), ("Escape",),
    ("Tab", "Escape"), ("Shift+Tab", "Escape"),
    ("Tab", "Shift+Tab", "space"), ("Shift+Tab", "Tab", "Return"),
    ("Tab", "Tab", "space"), ("Shift+Tab", "Shift+Tab", "Return"),
)
GRANTS = (("Tab", "space"), ("Shift+Tab", "Return"))


class Prompt:
    """A page holding a stored file handle that it has to ask for."""

    def __init__(self, b, native, window):
        self.b, self.native, self.window = b, native, window
        self.tab, self.tree = active_page(b, "/files?again")
        assert b.js(self.tab, """window.keys = [];
            addEventListener('keydown', e => {
              if (e.key === 'Tab') e.preventDefault();  // Focus stays put.
              if (['Tab', ' ', 'Enter', 'Escape'].includes(e.key))
                keys.push((e.shiftKey ? 'Shift+' : '') + e.key);
            }, true); true""")
        load_handle(b, self.tab)
        native.focus(window)
        self.plain = native.shot()

    def keys(self):
        """What the page has seen since the last call."""
        return json.loads(self.b.js(self.tab, "JSON.stringify(keys.splice(0))"))

    def press(self, key):
        self.native.press(self.window, key)

    def show(self):
        self.keys()
        ask(self.b, self.tab, self.tree, "handle.requestPermission()")
        self.buttons = self.native.prompt(self.plain)
        self.expect(REFUSE, "a new prompt")

    def expect(self, button, why):
        until(lambda: focused_button(self.native.shot(), self.buttons) == button,
              f"focus on button {button} after {why}", 4)
        assert answer(self.b, self.tab) is None, (why, answer(self.b, self.tab))

    def answer(self, keys):
        """Move, checking each step, then press the last key and take the answer."""
        *moves, last = keys
        focus = REFUSE
        for i, key in enumerate(moves):
            assert key in MOVES, keys
            self.press(key)
            focus = ALLOW if focus == REFUSE else REFUSE
            self.expect(focus, "+".join(moves[:i + 1]))
        self.press(last)
        got = settled(self.b, self.tab, f"answer to {keys}")
        self.native.prompt_gone(self.plain)
        assert not self.keys(), f"the page saw keys meant for the prompt: {keys}"
        return got

    def refuse(self, keys):
        got = self.answer(keys)
        assert got == {"value": "prompt"}, (keys, got)
        assert read_handle(self.b, self.tab) == "NotAllowedError", keys

    def page_gets_tab(self, when):
        """The shell still hands Tab to the page when no prompt is up."""
        self.keys()
        for key in MOVES:
            time.sleep(0.2)  # The shell forwards one key at a time.
            self.press(key)
            until(lambda: self.b.js(self.tab, "keys.length"), f"{key} in the page {when}")
            seen = self.keys()
            assert seen == [key], (when, key, seen)


@contextmanager
def prompt(binary):
    with site() as port, tempfile.TemporaryDirectory(prefix="vb-keys-") as scratch:
        page = f"http://127.0.0.1:{port}/files"
        fixture, chosen = Path(scratch, "profile"), Path(scratch, "notes.txt")
        fixture.mkdir()
        chosen.write_text("chosen by hand")
        store_handle(binary, fixture, page, chosen)
        # Another address than the tab the start restores.
        with launch(binary, fixture=str(fixture), url=page + "?again") as b, \
                native_windows(b) as windows, Input(b) as native:
            active_page(b, "/files?again")
            window, = until(windows, "native window")
            yield Prompt(b, native, window)


def refusals(binary):
    with prompt(binary) as p:
        p.page_gets_tab("before any prompt")
        for keys in REFUSALS:
            p.show()
            p.refuse(keys)

        # Moving alone never answers.
        p.show()
        p.press("Tab")
        p.expect(ALLOW, "Tab")
        time.sleep(1.5)
        p.expect(ALLOW, "Tab and a wait")
        p.press("Escape")
        assert settled(p.b, p.tab, "Escape on Allow") == {"value": "prompt"}
        p.native.prompt_gone(p.plain)
        assert not p.keys(), "the page saw keys meant for the prompt"
        p.page_gets_tab("after the prompts")

        # The command line still completes with Tab instead of the page or views.
        p.press("Shift+semicolon")
        time.sleep(0.5)
        p.press("Tab")
        time.sleep(0.5)
        assert not p.keys(), "the page saw the command line's Tab"
        p.press("Escape")
        time.sleep(0.5)
        p.page_gets_tab("after the command line")


def sidebar(binary):
    """Space presses the focused button while the tab list has the shell's focus."""
    with prompt(binary) as p:
        p.show()
        p.press("Control+k")
        p.expect(REFUSE, "moving the shell's focus to the tab list")
        p.refuse(("space",))
        p.press("Control+j")
        time.sleep(0.5)
        p.page_gets_tab("after coming back from the tab list")


def granting(keys):
    def run(binary):
        with prompt(binary) as p:
            p.show()
            got = p.answer(keys)
            assert got == {"value": "granted"}, (keys, got)
            assert read_handle(p.b, p.tab) == "chosen by hand"
            p.page_gets_tab("after a grant")
    return run


CASES = {"refusals": refusals, "sidebar": sidebar,
         **{"allow with " + " then ".join(keys): granting(keys) for keys in GRANTS}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    binary = parser.parse_args().binary

    def run(name):
        try:
            CASES[name](binary)
        except Exception:
            return name, traceback.format_exc()
        return name, None
    failures = []
    with ThreadPoolExecutor(3) as pool:
        for name, error in pool.map(run, CASES):
            print(f"FAIL {name}\n{error}" if error else f"PASS {name}", flush=True)
            if error:
                failures.append(name)
    if failures:
        raise SystemExit("FAILED: " + ", ".join(failures))
    print("PASS all prompt keyboard checks", flush=True)


if __name__ == "__main__":
    main()
