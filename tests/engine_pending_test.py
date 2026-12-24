#!/usr/bin/env python3
"""Requests to a page that hangs get an answer as soon as that page is gone.

A screenshot, text or js request waits on a page stuck in a loop. Killing its
renderer, navigating it elsewhere or closing its tab must end the request with
an error at once. The browser has to survive and the tab must work again.

Linux: python3 tests/engine_pending_test.py build-ci/Release/vimbrowser
macOS: python3 tests/engine_pending_test.py Release/vimbrowser.app/Contents/MacOS/vimbrowser
"""

import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
import os
import signal
import time
import traceback

from engine_frames_test import site
from engine_harness import launch, until
from engine_popup_race_test import Pages

# Well below the requests' own timeouts of 10 to 35 seconds.
PROMPT = 3
REQUESTS = {"screenshot": (), "text": (), "js": ("1",)}


def busy_renderer(cdp):
    """The renderer that spends the next half second working."""
    def times():
        info = cdp.call("SystemInfo.getProcessInfo")["processInfo"]
        return {p["id"]: p["cpuTime"] for p in info if p["type"] == "renderer"}

    seen = []

    def found():
        before = times()
        time.sleep(0.5)
        used = sorted((round(t - before[pid], 2), pid)
                      for pid, t in times().items() if pid in before)
        seen.append(used)
        # On a loaded machine it may not get a whole core.
        others = used[-2][0] if len(used) > 1 else 0
        return used and used[-1][0] > max(0.1, 3 * others) and used[-1][1]
    try:
        return until(found, "one busy renderer")
    except AssertionError as error:
        raise AssertionError(f"{error}; seconds used: {seen}") from None


def end_page(cdp, how, url, away):
    if how == "kill":
        os.kill(busy_renderer(cdp), signal.SIGKILL)
    elif how == "navigate":
        cdp.send("Page.navigate", cdp.attach(url), url=away)
    else:
        target, = [t["targetId"] for t in cdp.call("Target.getTargets")["targetInfos"]
                   if t["url"] == url]
        cdp.send("Target.closeTarget", targetId=target)


def pending(binary, how):
    failures = []
    with site() as port, launch(binary, url=f"http://127.0.0.1:{port}/first") as b, \
            Pages(b) as cdp, ThreadPoolExecutor(1) as pool:
        for request, args in REQUESTS.items():
            url = f"http://localhost:{port}/{request}"
            tab = b.json("open-background-tab", url)["tabs"][-1]["id"]
            until(lambda: b.js(tab, "document.readyState") == "complete", url)
            b.js(tab, "setTimeout(() => { for (;;); }); true")
            reply = pool.submit(b.ipc, request, tab, *args)
            busy_renderer(cdp)
            assert not reply.done(), f"{request} did not wait: {reply.result()[:80]}"
            end_page(cdp, how, url, f"http://127.0.0.1:{port}/away")
            start = time.monotonic()
            error = reply.exception(timeout=40)
            took = time.monotonic() - start
            print(f"{how} {request}: {took:.2f} s, {error!r}", flush=True)
            if not (type(error) is RuntimeError and "ERR " in str(error) and took < PROMPT):
                failures.append(f"{request}: {took:.1f} s, {error!r}")
            b.json("status")
            if how == "close":
                until(lambda: not any(t["id"] == tab for t in b.json("tabs")["tabs"]),
                      "closed tab")
                continue
            if how == "kill":
                b.ipc("reload", tab)
            until(lambda: works(b, tab), f"tab after {how}")
            image = base64.b64decode(b.json("screenshot", tab)["data"], validate=True)
            assert image.startswith(b"\x89PNG"), image[:16]
            b.ipc("tab-close", tab)
    assert not failures, "; ".join(failures)


def works(browser, tab):
    try:
        # A reloaded tab first has an empty document, which is complete too.
        return browser.js(
            tab, "location.protocol === 'http:' && document.readyState") == "complete"
    except RuntimeError as error:  # Between two documents.
        assert "ERR " in str(error), error
        return False


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    binary = parser.parse_args().binary

    def run(how):
        try:
            pending(binary, how)
        except Exception:
            return how, traceback.format_exc()
        return how, None
    failed = []
    with ThreadPoolExecutor(3) as pool:
        for how, error in pool.map(run, ("kill", "navigate", "close")):
            print(f"FAIL {how}\n{error}" if error else f"PASS {how}", flush=True)
            if error:
                failed.append(how)
    if failed:
        raise SystemExit("FAILED: " + ", ".join(failed))
    print("PASS all pending requests", flush=True)


if __name__ == "__main__":
    main()
