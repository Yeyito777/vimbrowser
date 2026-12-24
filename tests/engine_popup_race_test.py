#!/usr/bin/env python3
"""Close popups, their openers and the window while the popups are being created.

Linux: python3 tests/engine_popup_race_test.py build-ci/Release/vimbrowser
"""

import argparse
import itertools
import json
import threading
import time
import urllib.request

import websocket

from engine_frames_test import site, wait_page
from engine_harness import launch, until


class Pages:
    """One CDP connection that runs script in pages as if the user had clicked."""

    def __init__(self, browser):
        with urllib.request.urlopen(
                f"http://127.0.0.1:{browser.port}/json/version", timeout=5) as r:
            address = json.load(r)["webSocketDebuggerUrl"]
        self.sock = websocket.create_connection(address, timeout=10,
                                                suppress_origin=True)
        self.ids = itertools.count(1)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.sock.close()

    def send(self, method, session=None, **params):
        message = dict(id=next(self.ids), method=method, params=params)
        if session:
            message["sessionId"] = session
        self.sock.send(json.dumps(message))
        return message["id"]

    def call(self, method, session=None, **params):
        wanted = self.send(method, session, **params)
        while True:
            reply = json.loads(self.sock.recv())
            if reply.get("id") == wanted:
                assert "error" not in reply, (method, reply)
                return reply["result"]

    def urls(self):
        return [t["url"] for t in self.call("Target.getTargets")["targetInfos"]
                if t["type"] == "page"]

    def attach(self, url):
        def target():
            return next((t["targetId"] for t in
                         self.call("Target.getTargets")["targetInfos"]
                         if t["type"] == "page" and t["url"] == url), None)
        return self.call("Target.attachToTarget",
                         targetId=until(target, url), flatten=True)["sessionId"]

    def click(self, session, script):
        """Don't wait: the script may close the page that runs it."""
        self.send("Runtime.evaluate", session, expression=script, userGesture=True)


# Each script runs in an opener tab. The flags say whether that tab and the
# popup it created must survive.
RACES = {
    "popup closed before it is shown":
        ("open(URL).close()", True, False),
    "opener closes itself":
        ("open(URL); close()", False, True),
    "opener closes itself, noopener":
        ("open(URL, '_blank', 'noopener'); close()", False, True),
    "popup closes its opener":
        ("open(URL).eval('opener.close()')", False, True),
    "popup and opener close together":
        ("const w = open(URL); w.close(); close()", False, False),
}


def tab(browser, url):
    return next((t["id"] for t in browser.json("tabs")["tabs"] if t["url"] == url),
                None)


def expect(browser, pages, urls, why):
    """The tab strip and the engine agree on exactly |urls|."""
    seen = {}

    def settled():
        seen.update(tabs=sorted(t["url"] for t in browser.json("tabs")["tabs"]),
                    pages=sorted(pages.urls()))
        return seen["tabs"] == sorted(urls) == seen["pages"]
    try:
        until(settled, why)
    except AssertionError as error:
        raise AssertionError(f"{error}, expected {sorted(urls)}, saw {seen}") from None


def open_opener(browser, pages, url):
    created = browser.json("open-background-tab", url)["tabs"][-1]["id"]
    wait_page(browser, created, url.rpartition("/")[2])
    return created, pages.attach(url)


def close_in_script(browser, pages, origin, rounds):
    home = origin + "/source"
    for n in range(rounds):
        for i, (why, (script, keep_opener, keep_popup)) in enumerate(RACES.items()):
            opener, popup = (f"{origin}/{kind}-{n}-{i}" for kind in ("opener", "popup"))
            _, session = open_opener(browser, pages, opener)
            script = "{" + script.replace("URL", json.dumps(popup)) + "}"
            if keep_opener:
                pages.call("Runtime.evaluate", session, expression=script,
                           userGesture=True)
            else:
                pages.click(session, script)
            if keep_popup:
                until(lambda: tab(browser, popup), f"popup: {why}")
            left = [home] + [opener] * keep_opener + [popup] * keep_popup
            expect(browser, pages, left, why)
            for url in left[1:]:
                browser.ipc("tab-close", tab(browser, url))
            expect(browser, pages, [home], f"cleanup: {why}")


def close_from_shell(browser, pages, origin, rounds):
    """The shell drops the opener with no regard for its unfinished popup."""
    home = origin + "/source"
    for n in range(rounds):
        features = ("", "noopener")[n % 2]
        opener, popup = f"{origin}/shell-{n}", f"{origin}/shell-popup-{n}"
        opener_tab, session = open_opener(browser, pages, opener)
        pages.click(session, f"open('{popup}', '_blank', '{features}')")
        browser.ipc("tab-close", opener_tab)
        # Either order is legal. What must not remain is a page without a tab.
        def settled():
            shown = sorted(t["url"] for t in browser.json("tabs")["tabs"])
            return (opener not in shown and shown == sorted(pages.urls()) and
                    "about:blank" not in shown)
        until(settled, f"opener closed by the shell, round {n}")
        if popup_tab := tab(browser, popup):
            browser.ipc("tab-close", popup_tab)
        expect(browser, pages, [home], f"cleanup round {n}")


def close_picture_in_picture(browser, pages, origin, rounds):
    """A PiP window lives exactly as long as the page that opened it."""
    home = origin + "/source"
    home_tab = tab(browser, home)
    from engine_popup_test import native_windows  # X11 only.
    with native_windows(browser) as windows:
        initial = windows()
        for n, end in itertools.product(range(rounds), ("race", "close", "navigate")):
            why = f"PiP opener, {end}, round {n}"
            opener, after = f"{origin}/pip-{end}-{n}", f"{origin}/after-{n}"
            opener_tab, session = open_opener(browser, pages, opener)
            browser.ipc("tab-focus", opener_tab)
            until(lambda: browser.js(opener_tab, "document.visibilityState") == "visible",
                  "foreground PiP opener")
            pages.click(session, "documentPictureInPicture.requestWindow()")
            if end != "race":
                until(lambda: len(windows() - initial) == 1, f"window: {why}")
                # Neither a same-document navigation nor another tab ends it.
                browser.js(opener_tab, "history.pushState(0, '', '#same'); true")
                browser.ipc("tab-focus", home_tab)
                time.sleep(0.3)
                assert len(windows() - initial) == 1, why
                assert browser.js(opener_tab, "!!documentPictureInPicture.window"), why
            if end == "navigate":
                browser.ipc("open", opener_tab, after)
                expect(browser, pages, [home, after], why)
            browser.ipc("tab-close", opener_tab)
            expect(browser, pages, [home], why)
            until(lambda: windows() == initial, f"native window: {why}")


def close_window_while_opening(binary, features):
    """A slow page holds the window open while another keeps creating popups."""
    with site() as port:
        origin = f"http://127.0.0.1:{port}"
        with launch(binary, url=origin + "/source") as browser:
            wait_page(browser, browser.json("tabs")["active_tabid"], "/source")
            with Pages(browser) as pages:
                # A different site, so that its handler can't stall the opener.
                _, slow = open_opener(browser, pages, f"http://localhost:{port}/slow")
                _, opener = open_opener(browser, pages, origin + "/opener")
                pages.call("Runtime.evaluate", slow, userGesture=True, expression="""
                    addEventListener('beforeunload', e => {
                      e.preventDefault();
                      for (const end = Date.now() + 700; Date.now() < end;);
                    })""")
                done = threading.Event()
                sent = itertools.count()

                def keep_opening():
                    while not done.wait(0.02):
                        try:
                            pages.click(opener, f"open('{origin}/late-{next(sent)}', "
                                                f"'_blank', '{features}')")
                        except (OSError, websocket.WebSocketException):
                            return  # The browser has exited.

                worker = threading.Thread(target=keep_opening)
                worker.start()
                try:
                    until(lambda: any("/late-" in t["url"] for t in
                                      browser.json("tabs")["tabs"]), "first popup")
                    browser.close_window()  # Asserts a clean exit.
                finally:
                    done.set()
                    worker.join()
                assert next(sent) > 5


def run(binary, rounds):
    with site() as port:
        origin = f"http://127.0.0.1:{port}"
        with launch(binary, url=origin + "/source") as browser:
            wait_page(browser, browser.json("tabs")["active_tabid"], "/source")
            with Pages(browser) as pages:
                close_in_script(browser, pages, origin, rounds)
                close_from_shell(browser, pages, origin, rounds * 4)
                close_picture_in_picture(browser, pages, origin, rounds)
            browser.close_window()
    for features in ("", "noopener"):
        close_window_while_opening(binary, features)
    print("PASS popups closed during creation, by script, shell, PiP and window")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--rounds", type=int, default=5)
    args = parser.parse_args()
    run(args.binary, args.rounds)
