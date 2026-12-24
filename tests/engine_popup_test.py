#!/usr/bin/env python3
"""Real web popups, profile identity, CDP targets and document PiP on private Xvfb."""

import argparse
from contextlib import contextmanager
import json
import time
import urllib.request

from Xlib import X, display
from Xlib.error import BadWindow

from engine_dialog import Input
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

            # A tab opened for another program's link does not stay behind empty.
            tabs = [t["id"] for t in b.json("tabs")["tabs"]]
            for url in ("mailto:nobody@example.invalid", "/to-program"):
                for how in ("window.child = window.open(url, '_blank')",
                            "Object.assign(document.createElement('a'),"
                            " {href: url, target: '_blank'}).click()"):
                    assert b.js(source, f"""window.child = null; window.clicked = false;
                        document.getElementById('popup').onclick = e => {{
                          if (!e.isTrusted) return;
                          const url = {json.dumps(url)}; {how}; clicked = true;
                        }}; true""")
                    click_button(b, source, tree)
                    until(lambda: b.js(source, "clicked && (!child || child.closed)"), how)
                    # The link's tab has no handle to watch. Leave it time to show up.
                    time.sleep(0.5)
                    until(lambda: [t["id"] for t in b.json("tabs")["tabs"]] == tabs,
                          f"no tab left by {how} of {url}")
                    assert b.json("tabs")["active_tabid"] == source
                    assert b.js(source, "document.title") == "test /source"

            # Document PiP is a separate native surface, never a tab.
            assert b.js(source, """document.getElementById('popup').onclick = async e => {
                  if (!e.isTrusted) return;
                  try {
                    window.pip = await documentPictureInPicture.requestWindow(pipOptions);
                    pip.document.body.textContent='PiP';
                    window.pipResult = 'opened';
                  } catch (err) { window.pipResult = err.name; }
                }; !!window.documentPictureInPicture""")
            screen = b.js(source, "[screen.width, screen.height]")
            area = screen[0] * screen[1]

            def pip_size():
                return b.js(source, "[pip.innerWidth, pip.innerHeight]")

            # The page picks a size, but never one that could pass for the screen.
            for options, fits in (
                    ({}, lambda w, h: w <= screen[0] / 2 and h <= screen[1] / 2),
                    ({"width": 5000, "height": 5000}, lambda w, h: w * h <= area / 4),
                    ({"width": 360, "height": 240}, lambda w, h: [w, h] == [360, 240])):
                b.js(source, f"window.pipResult = ''; window.pipOptions = {json.dumps(options)}; 1")
                click_button(b, source, tree)
                assert until(lambda: b.js(source, "pipResult"), "PiP") == "opened"
                pip, = until(lambda: windows() - initial, "one additional native surface")
                assert len(b.json("tabs")["tabs"]) == 2
                until(lambda: fits(*pip_size()), f"size for {options}")
                if options.get("width") != 360:
                    assert b.js(source, "pip.close(); true")
                    until(lambda: windows() == initial, "PiP shutdown")

            # Resizing takes a click in the window, and has the same limit.
            assert b.js(source, """window.resizes = 0; pip.onresize = () => { ++resizes; };
                try { pip.resizeTo(400, 300); 'resized' } catch (err) { err.name }"""
                        ) == "NotAllowedError"
            with Input(b) as mouse:
                for size, fits in (((420, 310), lambda w, h: [w, h] == [420, 310]),
                                   ((5000, 5000), lambda w, h: 420 * 310 < w * h <= area / 4)):
                    assert b.js(source, f"""resizes = 0; pip.onclick = e => {{
                          if (e.isTrusted) pip.resizeTo({size[0]}, {size[1]});
                        }}; true""")
                    left, top, _, _ = mouse.bounds(pip)
                    mouse.click(pip, left + 60, top + 40)
                    until(lambda: fits(*pip_size()) and b.js(source, "resizes > 0"),
                          f"resize to {size}")
                    left, top, right, bottom = mouse.bounds(pip)
                    assert [right - left, bottom - top] == pip_size()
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
            print("PASS blocked, named, isolated, reused, noopener, mailto, PiP and CDP popups, fullscreen, page dialogs")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
