#!/usr/bin/env python3
"""Exercise the shell's audio events on a private virtual display and silent ALSA sink."""

import argparse

from engine_harness import launch, until
from engine_lifecycle_test import pages


def run(binary):
    with pages() as server:
        url = f"http://127.0.0.1:{server.server_port}"
        with launch(binary, url=url+"/owner",
                    switches=("--alsa-output-device=null",
                              "--autoplay-policy=no-user-gesture-required")) as b:
            owner = b.json("tabs")["active_tabid"]
            work = b.json("open-background-tab", url+"/tone")["tabs"][-1]["id"]
            until(lambda: server.states.get("/tone"), "tone page loaded")

            def audible():
                tabs = b.json("tabs")
                assert tabs["active_tabid"] == tabs["visible_tabid"] == owner
                return {t["id"] for t in tabs["tabs"] if t["audible"]}

            assert not audible()
            for _ in range(2):
                b.js(work, """window.context = new AudioContext();
                   window.tone = context.createOscillator();
                   tone.connect(context.destination);
                   tone.start(); context.resume(); true""")
                until(lambda: b.js(work, "context.state") == "running", "audio context")
                until(lambda: audible() == {work}, "background audible")
                b.js(work, "tone.stop(); context.close(); true")
                until(lambda: not audible(), "background silence")
            b.ipc("tab-close", work)
            assert not audible()
            print("PASS background sound, silence and close without changing active tab")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
