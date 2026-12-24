#!/usr/bin/env python3
"""Check frames that inherit their origin from a page without a real one.

python3 tests/engine_opaque_origin_test.py build-source/Release/vimbrowser

A data: page, an about:blank tab and a sandboxed page have an opaque origin,
which equals nothing but itself. Their about:srcdoc and about:blank frames get
that same origin: the page can reach into them and they into the page. If the
browser picks another opaque origin than the renderer, the renderer stops. Frames
with a data: URL or a sandbox get their own origin and stay out of reach, and so
do all frames of a page that is sandboxed itself.
"""
import argparse
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import threading

from engine_harness import launch, until

SCRIPT = r"""(() => {
document.body.textContent = ''; window.told = {}; window.frames_ = {}; window.loads = {};
addEventListener('message', event => { if (event.data.name) told[event.data.name] = event.data.reach; });
const tell = name => `<body>${name}<script>let reach; try { reach = !!parent.document.body } catch { reach = false } parent.postMessage({name: '${name}', reach}, '*')<\/script>`;
const add = (name, set) => { const frame = frames_[name] = document.createElement('iframe'); loads[name] = 0; frame.onload = () => { loads[name]++; }; set(frame); document.body.append(frame); return frame; };
add('srcdoc', f => { f.srcdoc = tell('srcdoc'); });
add('sandboxed', f => { f.sandbox = 'allow-scripts'; f.srcdoc = tell('sandboxed'); });
add('allowed', f => { f.sandbox = 'allow-scripts allow-same-origin'; f.srcdoc = tell('allowed'); });
add('data', f => { f.src = 'data:text/html,' + encodeURIComponent(tell('data')); });
add('blank', f => { f.src = 'about:blank'; });
const back = add('data then blank', f => { f.src = 'data:text/html,first'; });
back.addEventListener('load', () => { back.src = 'about:blank'; }, {once: true});
const twice = add('data then srcdoc', f => { f.src = 'data:text/html,first'; });
twice.addEventListener('load', () => { twice.srcdoc = tell('data then srcdoc'); }, {once: true});
return 1; })()"""
RESULT = r"""JSON.stringify({origin, told, loads, reach: Object.fromEntries(Object.entries(frames_).map(([name, frame]) => {
  try { return [name, !!frame.contentDocument]; } catch { return [name, false]; } }))})"""
NESTED = r"""(() => { const inner = frames_.srcdoc.contentDocument.createElement('iframe');
inner.srcdoc = '<body>inner<script>try { top.told.inner = !!top.document.body } catch { }<\/script>';
frames_.srcdoc.contentDocument.body.append(inner); return 1; })()"""

SCRIPTED = {"srcdoc", "sandboxed", "allowed", "data", "data then srcdoc"}
INHERIT = {"srcdoc", "allowed", "blank", "data then blank", "data then srcdoc"}


class Page(BaseHTTPRequestHandler):
    def do_GET(self) -> None:
        body = b"<!doctype html><title>page</title><body>page"
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        if self.path == "/sandboxed":
            self.send_header("Content-Security-Policy", "sandbox allow-scripts")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args) -> None:
        pass


@contextmanager
def server():
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), Page)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    try:
        yield f"http://127.0.0.1:{httpd.server_port}/"
    finally:
        httpd.shutdown()
        httpd.server_close()


def check(binary: str, url: str, opaque: bool, inherit: set[str]) -> None:
    with launch(binary, url=url) as browser:
        tab = browser.json("tabs")["active_tabid"]
        until(lambda: browser.js(tab, "document.readyState") == "complete", url)
        browser.js(tab, SCRIPT)

        def result():
            state = json.loads(browser.js(tab, RESULT))
            done = SCRIPTED <= state["told"].keys() and min(state["loads"].values()) and all(
                state["loads"][name] >= 2 for name in ("data then blank", "data then srcdoc"))
            return done and state
        state = until(result, f"the frames of {url}")
        assert (state["origin"] == "null") == opaque, (url, state)
        assert {name for name, reach in state["reach"].items() if reach} == inherit, (url, state)
        assert {name for name, reach in state["told"].items() if reach} == inherit & SCRIPTED, (url, state)
        if inherit:
            browser.js(tab, NESTED)
            until(lambda: browser.js(tab, "String(told.inner)") == "true", f"a frame in a frame of {url}")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("binary")
    binary = parser.parse_args().binary
    with server() as base:
        check(binary, base, False, INHERIT)
        check(binary, base + "sandboxed", True, set())
    check(binary, "data:text/html,<!doctype html><title>page</title><body>page", True, INHERIT)
    check(binary, "about:blank", True, INHERIT)
    print("opaque origins: frames inherit the origin of data:, about:blank and sandboxed pages as they should")


if __name__ == "__main__":
    main()
