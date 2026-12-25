#!/usr/bin/env python3
"""A key that a page leaves unhandled must not act in the mode the browser has since entered.

python3 tests/engine_late_keys_test.py build-source/Release/vimbrowser

The page's answer to a key arrives after the keys typed since then. Every page
here holds one key back until the next key has changed the mode, which on a
busy machine happens by itself.
"""
import argparse

from engine_harness import launch, until
from engine_network_test import fixture

# name: (field focused, keys before, key the page holds, keys after it with the mode each gives)
CASES = {
    "typed a, then Escape": (True, ["i"], "a", [("escape", "NORMAL")]),
    "typed i, then Escape": (True, ["i"], "i", [("escape", "NORMAL")]),
    "typed a, then Escape twice": (True, ["i"], "a", [("escape", "NORMAL"), ("escape", "WEBSITE")]),
    "typed f, then Escape": (True, ["i"], "f", [("escape", "NORMAL")]),
    "typed :, then Escape": (True, ["i"], ":", [("escape", "NORMAL")]),
    "typed J, then Escape": (True, ["i"], "shift+j", [("escape", "NORMAL")]),
    "a without a field, then Escape": (False, ["i"], "a", [("escape", "WEBSITE")]),
    "Escape for the page, then i": (False, [], "escape", [("i", "INSERT")]),
}


def check(binary, name):
    field, before, held, after = CASES[name]
    with fixture() as server, launch(binary, url=f"http://127.0.0.1:{server.server_port}/page") as b:
        until(lambda: b.json("status")["title"] == "Loopback", "test page")
        tab = b.json("status")["active_tabid"]
        b.js(tab, """
            const field = document.body.appendChild(document.createElement("input"));
            window.keys = [];
            addEventListener("keydown", event => {
                keys.push(event.key);
                const xhr = new XMLHttpRequest();
                xhr.open("GET", "/gate", false);
                xhr.send();
                // Two frames later the browser has the answer to the key.
                requestAnimationFrame(() => requestAnimationFrame(() => { document.title = "Processed"; }));
            }, {once: true});
            if (%s) field.focus();
            // Chromium drops input until the first frame of a page is on the screen.
            new PerformanceObserver(() => { document.title = "Ready"; }).observe({type: "paint", buffered: true});
            true
        """ % ("true" if field else "false"))
        until(lambda: b.json("status")["title"] == "Ready", "first paint")
        key = lambda name: b.json("key", name)["mode"]
        try:
            for name_before in before:
                key(name_before)
            key(held)
            assert server.waiting.wait(10), f"{held} did not reach the page"
            for name_after, mode in after:
                now = key(name_after)
                assert now == mode, f"{name_after} gives {now}, expected {mode}"
        finally:
            server.release.set()
        until(lambda: b.json("status")["title"] == "Processed", "the page's answer")
        # A script's round trip comes after everything the page sent before it.
        keys = b.js(tab, "keys.length")
        now = b.json("status")["mode"]
        b.close_window()
        return None if (keys, now) == (1, after[-1][1]) else f"{name}: {after[-1][1]} became {now}"


def run(binary):
    failed = []
    for name in CASES:
        problem = check(binary, name)
        if problem:
            failed.append(problem)
    assert not failed, "\n".join(failed)
    print(f"PASS {len(CASES)} late keys leave the mode alone")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
