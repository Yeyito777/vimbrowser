#!/usr/bin/env python3
"""Exercise the frame bridge, popup ownership, and history on a disposable display.

Run on a Linux builder with python3 tests/engine_frames_test.py build-ci/Release/vimbrowser.
Use --require-bfcache for a build with the back-forward cache enabled.
--mock-a26 is for a dedicated builder with an empty, private /run/a26-shell.
It binds the test socket exclusively and refuses to replace a running service.
"""

import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import http.server
import json
import os
from pathlib import Path
import socketserver
import threading
import urllib.parse

from engine_harness import launch, until


def encode(value):
    return base64.b64encode(value.encode()).decode()


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        path = urllib.parse.urlsplit(self.path).path
        port = self.server.server_port
        if path == "/to-program":
            self.send_response(302)
            self.send_header("Location", "mailto:nobody@example.invalid")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        # Use two sites, with a same-site and a cross-site frame on one page.
        fixtures = ""
        if path == "/home":
            fixtures = f"""
            <iframe name="local" src="/local"></iframe>
            <iframe name="remote" src="http://localhost:{port}/remote"></iframe>"""
        elif path == "/popup":
            fixtures = """<script>
              window.addEventListener('message', event => {
                if (event.source === opener && event.data === 'ping')
                  opener.postMessage('pong',event.origin);
              });
            </script>"""
        page = f"""<!doctype html><meta charset=utf-8>
        <title>test {path}</title>
        <style>button {{width:150px;height:60px;display:block}}</style>
        <button id="popup">Open child</button>
        <span id="content">visible {path} Ωム🧭</span>
        <input id="text"><input type="url" id="url"><input type="search" id="search">
        <input type="number" id="number"><input type="password" id="password">
        <div id="rich" contenteditable>edit</div><textarea id="textarea"></textarea>
        {fixtures}
        <script>
          window.wasRestored = false;
          window.addEventListener('pageshow', e => {{
            window.wasRestored = e.persisted;
            if (performance.getEntriesByType('navigation')[0].type === 'reload')
              document.title = 'reloaded';
          }});
          window.addEventListener('message', event => {{
            if(event.source === window.child && event.data === 'pong')
              window.received = true;
          }});
          document.getElementById('popup').onclick = event => {{
            if(event.isTrusted)
              window.child = window.open("http://localhost:{port}/popup", "window-name");
          }};
        </script>""".encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=UTF-8")
        self.send_header("Content-Length", str(len(page)))
        self.end_headers()
        self.wfile.write(page)


@contextmanager
def site():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield server.server_port
        finally:
            server.shutdown()
            thread.join()


def frame_js(browser, tab, frame, js):
    result = browser.json("frame-js-base64", tab, frame, encode(js))
    assert result["ok"], result
    return result["result"]


def wait_page(browser, tab, path):
    def loaded():
        tree = browser.json("frame-tree", tab)
        if not any(f["main"] and f["url"].endswith(path)
                   for f in tree.get("frames", [])):
            return None
        if browser.js(tab, "document.readyState") == "complete":
            return tree
        return None
    return until(loaded, path)


def reject_frame(browser, tab, frame):
    for op, args in (("frame-html", ()), ("frame-text", ()),
                     ("frame-js-base64", (encode("window.wrongTarget=true"),))):
        try:
            browser.ipc(op, tab, frame, *args)
        except RuntimeError as exc:
            assert "no requested frame" in str(exc), exc
        else:
            raise AssertionError(f"{op} accepted stale or cross-tab frame")


def click_button(browser, tab, tree):
    def invoke(command, **params):
        reply = browser.json(command, tab, encode(json.dumps(dict(version=1, **params))))
        assert reply["ok"], reply
        return reply

    point = dict(x=58, y=35)
    handle = invoke("input-region", frame_id=tree["main_frame_id"], **point)["handle"]
    invoke("pointer-gesture", handle=handle, bound="element",
           steps=[dict(type=kind, **point) for kind in ("down", "up")])


def open_popup(browser, tab, tree):
    click_button(browser, tab, tree)

    def child_tab():
        return next((t["id"] for t in browser.json("tabs")["tabs"]
                     if t["id"] != tab and t["url"].endswith("/popup")), None)

    popup = until(child_tab, "popup tab")
    wait_page(browser, popup, "/popup")
    assert browser.js(popup, "!!window.opener && name === 'window-name'")
    assert browser.js(tab, "child.postMessage('ping','*'); !child.closed")
    until(lambda: browser.js(tab, "!!window.received"), "popup round trip")
    browser.js(tab, "child.close(); true")
    until(lambda: len(browser.json("tabs")["tabs"]) == 1, "popup tab close")
    assert browser.js(tab, "child.closed")


def run(binary, port, require_cache):
    origin = f"http://127.0.0.1:{port}"
    other = f"http://localhost:{port}"
    with launch(binary, url=origin+"/home") as b:
        tab = b.json("tabs")["active_tabid"]
        tree = wait_page(b, tab, "/home")
        main = tree["main_frame_id"]
        frames = {item["url"].split("/")[-1]: item for item in tree["frames"]}
        assert len(tree["frames"]) == 3 and set(frames) == {"home", "local", "remote"}, tree
        assert frames["home"]["id"] == main and not frames["home"]["parent_id"]
        for path in ("local", "remote"):
            frame = frames[path]
            assert frame["parent_id"] == main and frame["depth"] == 1, frame
            assert frame["out_of_process"] == (path == "remote"), frame
            assert frame_js(b, tab, frame["id"], "location.pathname") == "/"+path
            assert f"visible /{path} Ωム🧭" in b.ipc("frame-text", tab, frame["id"])
            assert f'content">visible /{path} Ωム🧭' in b.ipc("frame-html", tab, frame["id"])
        for op in ("text", "html"):
            document = b.ipc(op, tab)
            assert "visible /home Ωム🧭" in document
            assert document == b.ipc("frame-"+op, tab, main)
        # Exercise the large UTF-16 shared memory path without changing the top page.
        remote = frames["remote"]["id"]
        value = "βλ😎" * 18000
        frame_js(b, tab, remote, "document.getElementById('content').textContent='βλ😎'.repeat(18000);true")
        assert value in b.ipc("frame-html", tab, remote)
        assert value in b.ipc("frame-text", tab, remote)
        b.js(tab, "window.marker=12;location.hash='a';true")
        until(lambda: b.js(tab, "location.hash") == "#a", "same-document navigation")
        assert frame_js(b, tab, main, "window.marker") == 12
        b.ipc("open", tab, other+"/second")
        second = wait_page(b, tab, "/second")
        assert len(second["frames"]) == 1, second
        for old in (main, remote, frames["local"]["id"]):
            reject_frame(b, tab, old)
        assert b.js(tab, "window.wrongTarget===undefined")
        b.ipc("back", tab)
        restored = wait_page(b, tab, "/home#a")
        cached = (until(lambda: b.js(tab, "wasRestored"), "BFCache restore", 4)
                  if require_cache else b.js(tab, "wasRestored"))
        if cached:
            assert restored["main_frame_id"] == main and len(restored["frames"]) == 3
            assert frame_js(b, tab, main, "window.marker") == 12
            assert value in b.ipc("frame-text", tab, remote)
        b.ipc("forward", tab)
        wait_page(b, tab, "/second")
        b.ipc("back", tab)
        restored = wait_page(b, tab, "/home#a")
        assert b.js(tab, "window.beforeReload=true")
        b.ipc("reload", tab)
        # JS sent to the outgoing document can legitimately disconnect. Wait
        # for the replacement's pageshow through browser state before probing it.
        until(lambda: b.json("status")["title"] == "reloaded", "reload pageshow")
        tree = wait_page(b, tab, "/home#a")
        assert b.js(tab, "typeof beforeReload === 'undefined'")
        isolated = b.json("open-background-context-tab-brief", "fixture-test", origin+"/home")["tab"]["id"]
        other_tree = wait_page(b, isolated, "/home")
        reject_frame(b, tab, other_tree["main_frame_id"])
        reject_frame(b, isolated, tree["main_frame_id"])
        assert b.js(isolated, "window.wrongTarget===undefined")
        b.ipc("tab-close", isolated)
        until(lambda: len(b.json("tabs")["tabs"]) == 1, "context close")
        open_popup(b, tab, tree)
        # Repeated removals while reads are in flight must finish every reply.
        with ThreadPoolExecutor(max_workers=6) as pool:
            for idx in range(12):
                address = (origin if idx % 2 else other) + f"/dynamic{idx}"
                b.js(tab, "letFrame=document.createElement('iframe');letFrame.id='dynamic';"
                           f"letFrame.src='{address}';document.body.append(letFrame);true")
                frame = until(lambda: next((f["id"] for f in b.json("frame-tree", tab)["frames"]
                                            if f["url"] == address), None), "dynamic frame")
                requests = [pool.submit(b.ipc, "frame-text", tab, frame) for _ in range(6)]
                b.js(tab, "document.getElementById('dynamic').remove();true")
                for request in requests:
                    try:
                        text = request.result(timeout=6)
                        assert not text or f"visible /dynamic{idx} " in text, text[:140]
                    except RuntimeError as error:
                        assert any(reason in str(error) for reason in (
                            "no requested frame", "frame disconnected", "document changed")), error
                until(lambda: len(b.json("frame-tree", tab)["frames"]) == 3, "frame release")
                reject_frame(b, tab, frame)
        assert b.js(tab, "!window.wrongTarget")
        print("PASS frame text, markup, history, isolation, popup, 72 concurrent reads, BFCache =", cached)


def verify_keyboard(binary, port):
    path = Path("/run/a26-shell/control.sock")
    parent = path.parent.stat()
    if parent.st_uid != os.getuid() or (parent.st_mode & 0o077) or path.parent.is_symlink():
        raise RuntimeError("Use an isolated builder with a private /run/a26-shell")
    commands = []

    class Keyboard(socketserver.StreamRequestHandler):
        def handle(self):
            command = self.rfile.readline(64).decode().strip()
            result = dict(ok=True, visible=command != "keyboard hide")
            if result["visible"]:
                result["purpose"] = command.split()[-1]
            self.wfile.write((json.dumps(result, separators=(",", ":")) + "\n").encode())
            commands.append(command)

    # Exclusive bind. The production shell has no socket override switch.
    with socketserver.UnixStreamServer(str(path), Keyboard) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            with launch(binary, url=f"http://127.0.0.1:{port}/home", switches=("--a26-shell",)) as b:
                tab = b.json("tabs")["active_tabid"]
                tree = wait_page(b, tab, "/home")
                child = next(f["id"] for f in tree["frames"] if f["url"].endswith("/remote"))
                for frame in (tree["main_frame_id"], child):
                    for field in ("text", "url", "search", "number", "password", "rich", "textarea"):
                        expected = "text" if field in ("rich", "textarea") else field
                        index = len(commands)
                        script = f"document.getElementById('{field}').focus();document.activeElement.id"
                        assert frame_js(b, tab, frame, script) == field
                        until(lambda: f"keyboard show {expected}" in commands[index:], field, 4)
                        index = len(commands)
                        frame_js(b, tab, frame, "document.activeElement.blur();true")
                        until(lambda: "keyboard hide" in commands[index:], "hide on blur", 4)
                assert all(c in {"keyboard hide", "keyboard show text", "keyboard show url",
                                 "keyboard show search", "keyboard show number", "keyboard show password"}
                           for c in commands), commands
                print("PASS keyboard purpose and blur for main frame and cross-site iframe")
        finally:
            server.shutdown()
            thread.join()
            path.unlink()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--require-bfcache", action="store_true")
    parser.add_argument("--mock-a26", action="store_true")
    options = parser.parse_args()
    with site() as port:
        run(options.binary, port, options.require_bfcache)
        if options.mock_a26:
            verify_keyboard(options.binary, port)
