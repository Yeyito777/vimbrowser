#!/usr/bin/env python3
"""Keep a page's late, unhandled Escape out of the next command prompt."""
import argparse
from pathlib import Path
import tempfile

from engine_harness import launch, until
from engine_network_test import fixture


def run(binary):
    with fixture() as server, launch(
            binary, url=f"http://127.0.0.1:{server.server_port}/page") as b:
        until(lambda: b.json("status")["title"] == "Loopback", "test page")
        tab = b.json("status")["active_tabid"]
        b.js(tab, """
            window.keys = [];
            addEventListener("keydown", event => {
                keys.push(event.key);
                if (event.key !== "Escape") return;
                // Keep the key in the renderer until the prompt is open.
                const xhr = new XMLHttpRequest();
                xhr.open("GET", "/gate", false);
                xhr.send();
                requestAnimationFrame(() => requestAnimationFrame(() => {
                    document.title = "Escape processed";
                }));
            });
            requestAnimationFrame(() => document.title = "Ready");
            true
        """)
        until(lambda: b.json("status")["title"] == "Ready", "first frame")

        def key(name):
            return b.json("key", name)["mode"]

        try:
            assert key("escape") == "WEBSITE"
            assert server.waiting.wait(10), "Escape did not reach the page"
            assert key(":") == "CMD-I"
        finally:
            server.release.set()
        until(lambda: b.json("status")["title"] == "Escape processed", "page key processed")
        mode = key("q")
        assert mode == "CMD-I", mode
        assert key("escape") == "WEBSITE"
        assert b.js(tab, "keys") == ["Escape"]
        b.close_window()
        print("PASS delayed page Escape, command input and explicit cancellation")



def check_history(binary):
    with fixture() as server, tempfile.TemporaryDirectory(
            prefix="vb-command-", dir="/tmp", ignore_cleanup_errors=True) as tmp:
        root = f"http://127.0.0.1:{server.server_port}"
        longest = root + "/page/" + "b" * 190
        listed = [root + f"/item/{i:03d}" for i in range(996)]
        entries = listed + [root + "/a", root + "/A", root + "/b", longest]
        state = "".join(f"open_history={entry}\n" for entry in entries)
        state += ("search_history_yt=first\nsearch_history_yt=later\n"
                  "search_history_gh=first\nsearch_history_gh=later\n")

        def prompt(browser, text, *actions):
            for key in [*text, *actions]:
                mode = browser.json("key", "space" if key == " " else key)["mode"]
                expected = "WEBSITE" if key in ("escape", "enter") else "CMD-I"
                assert mode == expected, (text, key, mode)

        def history(prefix):
            lines = (Path(tmp) / "state").read_text().splitlines()
            return [line[len(prefix):] for line in lines if line.startswith(prefix)]

        with launch(binary, state=state, fixture=tmp, url=root + "/page") as b:
            until(lambda: b.json("status")["title"] == "Loopback", "history page")
            # The two static actions precede the newest of equally short URLs.
            prompt(b, ":open ", "tab", "ctrl+x", "tab", "tab", "ctrl+x")
            assert history("open_history=") == entries[:-2] + [longest]
            # An IPC open changes history while the selected row is still on screen.
            b.json("open-background-tab", root + "/c")
            prompt(b, "", "ctrl+x", "escape")
            assert history("open_history=") == listed + [longest, root + "/c"]
            prompt(b, ":open yt ", "tab", "ctrl+x", "escape")
            prompt(b, ":open tab gh ", "shift+tab", "ctrl+x", "escape")
            assert history("search_history_yt=") == ["first"]
            assert history("search_history_gh=") == ["later"]
            # Wrap backwards past the first row. The drawn URL is abbreviated.
            prompt(b, ":open ", "tab", "shift+tab", "enter")
            until(lambda: b.json("status")["url"] == longest, "unabridged URL")
            until(lambda: any(root + path == longest for _, path, _ in server.received),
                  "full request path")
            b.close_window()

        with launch(binary, fixture=tmp) as b:
            until(lambda: b.json("status")["url"] == longest, "restored command URL")
            prompt(b, ":open ", "shift+tab", "ctrl+x", "ctrl+x", "escape")
            assert history("open_history=") == listed[1:] + [root + "/c"]
            prompt(b, ":open yt ", "tab", "ctrl+x", "escape")
            assert history("search_history_yt=") == []
            assert history("search_history_gh=") == ["later"]
            b.close_window()
        print("PASS history order, deletion, search scope, IPC updates, wrap and restart")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    binary = parser.parse_args().binary
    run(binary)
    check_history(binary)
