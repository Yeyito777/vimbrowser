#!/usr/bin/env python3
"""Keep a page's late, unhandled Escape out of the next command prompt."""
import argparse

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


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
