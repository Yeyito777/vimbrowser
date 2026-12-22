#!/usr/bin/env python3
"""Check native frame counters on an isolated display during continuous scrolling."""

import argparse
import math
import time

from engine_harness import launch, until
from engine_lifecycle_test import pages
from engine_session_test import session


def run(binary):
    with pages() as server:
        url = f"http://127.0.0.1:{server.server_port}"
        with launch(binary, state=session(url)[0]) as b:
            active = b.json("tabs")["active_tabid"]
            until(lambda: server.states.get("/222"), "active tab loaded")
            b.js(active, """document.body.style.height = '300000px';
                const marker = document.createElement("div");
                document.body.append(marker);
                marker.style.cssText = "position:fixed;left:0;top:0;width:50px;height:50px";
                function paint() {
                  marker.style.background = n % 2 ? "red" : "blue";
                  requestAnimationFrame(paint);
                }
                paint(); true""")
            b.ipc("showfps", "on")
            until(lambda: b.json("status")["fps_has_sample"], "first complete interval")
            base = int(b.ipc("fps"))
            refresh = float(b.ipc("refresh"))
            assert math.isfinite(refresh) and refresh > 0 and base > 0, (base, refresh)
            peer = b.json("open-background-tab", url+"/peer")["tabs"][-1]["id"]
            until(lambda: server.states.get("/peer"), "background live tab")

            # Span two full sample intervals even when the first one just ended.
            start = time.monotonic()
            seen = []

            def scrolling():
                sample = b.json("scroll", 110)
                assert sample["fps_has_sample"] and sample["fps"] is not None, sample
                seen.append(sample["fps"])
                return time.monotonic() - start >= 2.25

            until(scrolling, "two uninterrupted samples")
            assert b.js(active, "scrollY") > 110, "scrolling did not start"
            # Allow timebase jitter, but a second count per wheel update is a bug.
            assert 0 < seen[-1] and max(seen) < refresh * 1.4, (refresh, seen)
            tabs = {t["id"]: t for t in b.json("tabs")["tabs"]}
            assert tabs[active]["fps_has_sample"]
            assert tabs[active]["fps"] == tabs[peer]["fps"], (tabs[active], tabs[peer])
            assert not tabs[500]["fps_has_sample"] and tabs[500]["fps"] is None
            assert tabs[500]["refresh_rate"] == 0
            b.ipc("tab-focus", peer)
            b.ipc("tab-close", active)
            assert int(b.ipc("fps")) > 0 and float(b.ipc("refresh")) == refresh
            b.ipc("showfps", "off")
            print(f"PASS shared FPS, scroll and tab switch ({base}, {seen[-1]} at {refresh} Hz)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
