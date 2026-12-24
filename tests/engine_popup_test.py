#!/usr/bin/env python3
"""Real web popups, profile identity, CDP targets and document PiP on private Xvfb."""

import argparse
from contextlib import contextmanager
import json
import urllib.request

from Xlib import X, display
from Xlib.error import BadWindow

from engine_frames_test import click_button, site, wait_page
from engine_harness import launch, until


@contextmanager
def native_windows(browser):
    connection = display.Display(browser.display)
    try:
        def visible():
            result = set()
            for w in connection.screen().root.query_tree().children:
                try:
                    attrs = w.get_attributes()
                    if attrs.map_state == X.IsViewable and not attrs.override_redirect:
                        result.add(w.id)
                except BadWindow:
                    # A transient surface closed while enumerating the tree.
                    continue
            return result
        yield visible
    finally:
        connection.close()


def page_dialogs(b, path):
    """alert(), confirm() and prompt() answered through the page's own target."""
    import websocket
    with urllib.request.urlopen(f"http://127.0.0.1:{b.port}/json/list", timeout=5) as r:
        page, = [t for t in json.load(r) if t["type"] == "page" and t["url"].endswith(path)]
    sock = websocket.create_connection(page["webSocketDebuggerUrl"], timeout=10,
                                       suppress_origin=True)
    try:
        def send(number, method, **params):
            sock.send(json.dumps({"id": number, "method": method, "params": params}))

        def receive(wanted):
            while True:
                data = json.loads(sock.recv())
                if wanted(data):
                    assert "error" not in data, data
                    return data

        send(1, "Page.enable")
        receive(lambda d: d.get("id") == 1)
        for number, (code, answer, expected) in enumerate((
                ("alert('a') === undefined", {"accept": True}, True),
                ("confirm('b')", {"accept": True}, True),
                ("confirm('c')", {"accept": False}, False),
                ("prompt('d', 'old')", {"accept": True, "promptText": "new"}, "new"),
                ("prompt('e', 'old')", {"accept": False}, None)), 1):
            send(number * 10, "Runtime.evaluate", expression=code)
            opened = receive(lambda d: d.get("method") == "Page.javascriptDialogOpening")
            assert opened["params"]["type"] == code.split("(")[0], opened
            send(number * 10 + 1, "Page.handleJavaScriptDialog", **answer)
            result = receive(lambda d: d.get("id") == number * 10)["result"]["result"]
            assert result.get("value") == expected, (code, result)
    finally:
        sock.close()


def run(binary):
    with site() as port:
        origin = f"http://127.0.0.1:{port}"
        with launch(binary, url=origin+"/source") as b, native_windows(b) as windows:
            source = b.json("tabs")["active_tabid"]
            tree = wait_page(b, source, "/source")
            initial = until(windows, "native window")
            assert len(initial) == 1, initial

            # No user activation. A rejected attempt must not consume the
            # next legitimate popup or create a new native window.
            assert b.js(source, """document.getElementById('popup').onclick = () => {
                  window.rejected = window.open('/popup', 'same-window') === null;
                }; document.getElementById('popup').click(); window.rejected""")
            assert len(b.json("tabs")["tabs"]) == 1 and windows() == initial

            other = b.json("open-background-context-tab-brief",
                           "isolated", origin+"/other")["tab"]["id"]
            other_tree = wait_page(b, other, "/other")
            prepare = """sessionStorage.setItem('owner', location.pathname);
                localStorage.setItem('owner', location.pathname);
                document.getElementById('popup').onclick = e => {
                  if (!e.isTrusted) return;
                  window.lastChild = window.child;
                  window.child = window.open('/popup', 'same-window', 'popup');
                }; true"""
            for parent in (source, other):
                assert b.js(parent, prepare)
            click_button(b, other, other_tree)
            click_button(b, source, tree)

            def children():
                data = b.json("tabs")
                matches = [t for t in data["tabs"] if t["url"].endswith("/popup")]
                return matches if len(matches) == 2 else None

            pair = until(children, "same URL in two different profiles")
            assert {t["context"] for t in pair} == {None, "isolated"}, pair
            assert windows() == initial
            for t in pair:
                child = t["id"]
                wait_page(b, child, "/popup")
                owner = "/other" if t["context"] else "/source"
                assert b.js(child, """!!opener && name === 'same-window' &&
                    opener.location.pathname === sessionStorage.getItem('owner') &&
                    localStorage.getItem('owner')""") == owner, t
                # Popups of an automated click stay behind, with the opener's activity lease.
                until(lambda: b.js(child, "document.hasFocus()"), f"active popup of {owner}")

            # The same name in the same browsing context reuses its WindowProxy.
            click_button(b, other, other_tree)
            until(lambda: b.js(other, "!!child && child === lastChild"), "named reuse")
            assert len(b.json("tabs")["tabs"]) == 4
            for parent in (other, source):
                assert b.js(parent, "child.close(); true")
            until(lambda: len(b.json("tabs")["tabs"]) == 2, "both child windows closed")

            b.ipc("tab-focus", source)
            until(lambda: b.js(source, "document.visibilityState === 'visible'"),
                  "foreground opener")
            assert b.js(source, """document.getElementById('popup').onclick = e => {
                  if (e.isTrusted) window.open('/detached', '_blank', 'noopener');
                }; true""")
            click_button(b, source, tree)
            detached = until(lambda: next((t["id"] for t in b.json("tabs")["tabs"]
                                           if t["url"].endswith("/detached")), None),
                             "noopener tab")
            wait_page(b, detached, "/detached")
            assert b.js(detached, "opener === null")
            b.ipc("tab-close", detached)
            b.ipc("tab-focus", source)
            until(lambda: b.js(source, "document.visibilityState === 'visible'"),
                  "foreground after noopener close")

            # Document PiP is a separate native surface, never a tab.
            assert b.js(source, """document.getElementById('popup').onclick = async e => {
                  if (!e.isTrusted) return;
                  try {
                    window.pip = await documentPictureInPicture.requestWindow(
                        {width:360, height:240});
                    pip.document.body.textContent='PiP';
                    window.pipResult = 'opened';
                  } catch (err) { window.pipResult = err.name; }
                }; !!window.documentPictureInPicture""")
            click_button(b, source, tree)
            assert until(lambda: b.js(source, "window.pipResult || ''"), "PiP") == "opened"
            until(lambda: len(windows() - initial) == 1, "one additional native surface")
            assert len(b.json("tabs")["tabs"]) == 2
            assert b.js(source, "pip.close(); true")
            until(lambda: windows() == initial, "PiP shutdown")

            # Page fullscreen fills the page area without another window.
            assert b.js(source, """document.getElementById('popup').onclick = e => {
                  if (e.isTrusted) document.documentElement.requestFullscreen()
                      .catch(err => { window.fullscreenError = err.name; });
                }; true""")
            click_button(b, source, tree)
            full = """window.fullscreenError || [!!document.fullscreenElement,
                      matchMedia('(display-mode: fullscreen)').matches].join()"""
            until(lambda: b.js(source, full) == "true,true", "page fullscreen")
            assert windows() == initial
            assert b.js(source, "document.exitFullscreen(); true")
            until(lambda: b.js(source, full) == "false,false", "leaving fullscreen")

            page_dialogs(b, "/source")

            target = b.browser_cdp("Target.createTarget", url=origin+"/target",
                                   background=True)
            until(lambda: any(t["url"].endswith('/target') for t in b.json('tabs')["tabs"]),
                  "CDP popup")
            b.browser_cdp("Target.closeTarget", targetId=target["targetId"])
            until(lambda: len(b.json("tabs")["tabs"]) == 2, "CDP close")
            assert windows() == initial
            print("PASS blocked, named, isolated, reused, noopener, PiP and CDP popups, fullscreen, page dialogs")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
