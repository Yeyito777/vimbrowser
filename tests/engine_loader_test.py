#!/usr/bin/env python3
"""Exercise loader ownership when frames, workers and interceptors change.

Run with a Linux test binary, Xvfb and python3-websocket. Only loopback sites
and temporary profiles are used. --restart-network also restarts the test's
out-of-process network service while the page and its children remain live.
"""
import argparse
from contextlib import contextmanager
import http.server
import json
import os
from pathlib import Path
import signal
import threading
import urllib.request
from urllib.parse import urlsplit

import websocket

from engine_harness import launch, until
from engine_network_test import resolve


WORKER = b"""
self.addEventListener("install", e => e.waitUntil(self.skipWaiting()));
self.addEventListener("activate", e => e.waitUntil(self.clients.claim()));
self.addEventListener("fetch", e => {
  const path = new URL(e.request.url).pathname;
  if (path === "/synthetic") e.respondWith(new Response("worker"));
  if (path === "/forward") e.respondWith(fetch("/from-worker"));
});
"""


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_OPTIONS(self):
        self.serve()

    def do_GET(self):
        self.serve()

    def do_POST(self):
        self.serve()

    def serve(self):
        path = urlsplit(self.path).path
        data = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        self.server.hits.append((self.command, path, data))
        if path in ("/hold", "/quit"):
            self.server.started.set()
            # The client has sent its full request. Wait for the connection
            # to go away so the test knows there was no successful response.
            self.connection.settimeout(25)
            try:
                if not self.connection.recv(1):
                    self.server.disconnected.set()
            except ConnectionResetError:
                self.server.disconnected.set()
            return
        code = 200
        mime = "text/plain"
        content = path[1:].encode()
        if path in ("/scope/page", "/child", "/other"):
            mime = "text/html"
            content = b"<!doctype html><title>Loaded</title><body>ready"
        elif path == "/scope/sw.js":
            mime = "text/javascript"
            content = WORKER
        elif path == "/redirect":
            code = 302
        elif path == "/referrer-redirect":
            code = 302
        elif path == "/referrer":
            content = self.headers.get("Referer", "").encode()
        elif path == "/allowed":
            content = self.headers.get("X-Frame-Check", "absent").encode()
        self.send_response(code)
        if path in ("/allowed", "/referrer"):
            self.send_header("Access-Control-Allow-Origin", self.server.origin)
            self.send_header("Access-Control-Allow-Headers", "X-Frame-Check")
            self.send_header("Access-Control-Allow-Methods", "GET")
        if path == "/redirect":
            self.send_header("Location", "/real")
        if path == "/referrer-redirect":
            self.send_header("Location", self.server.destination + "/referrer")
            self.send_header("Referrer-Policy", "origin, no-referrer, unknown")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(content)))
        self.end_headers()
        self.wfile.write(content)


@contextmanager
def server():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as s:
        s.hits = []
        s.started = threading.Event()
        s.disconnected = threading.Event()
        s.origin = f"http://127.0.0.1:{s.server_port}"
        thread = threading.Thread(target=s.serve_forever, daemon=True)
        thread.start()
        try:
            yield s, s.origin
        finally:
            s.shutdown()
            thread.join()


def fetches(b, tab, origin):
    """Check parent, inherited documents and an independently committed child."""
    for name in ("window", "empty.contentWindow", "inner.contentWindow", "real.contentWindow"):
        result = resolve(b, tab, f"{name}.fetch('{origin}/redirect').then(r=>r.text())")
        assert result == {"value": "real"}, (name, result)


def devtools(b, tab, origin, other):
    with urllib.request.urlopen(f"http://127.0.0.1:{b.port}/json/list", timeout=5) as r:
        address = next(t["webSocketDebuggerUrl"] for t in json.load(r)
                       if t["type"] == "page" and t["url"] == origin + "/scope/page")
    sock = websocket.create_connection(address, timeout=8, suppress_origin=True)
    try:
        def receive(field, value):
            while True:
                message = json.loads(sock.recv())
                if message.get(field) == value:
                    assert "error" not in message, message
                    return message

        def call(seq, method, **params):
            sock.send(json.dumps({"id": seq, "method": method, "params": params}))
            receive("id", seq)

        call(1, "Fetch.enable", patterns=[{"urlPattern": origin + "/intercept*"}])
        # The inherited documents predate the DevTools change. Cold has made
        # no requests yet. Both paths must see the new interception policy.
        for seq, frame in enumerate(("window", "empty.contentWindow", "cold.contentWindow"), 2):
            path = f"/intercept-{seq}"
            b.js(tab, f"""window.intercepted = null;
                {frame}.fetch('{origin}{path}').then(r=>r.text()).then(t=>intercepted=t);1""")
            event = receive("method", "Fetch.requestPaused")["params"]
            assert event["request"]["url"] == origin + path, event
            call(seq, "Fetch.continueRequest", requestId=event["requestId"])
            until(lambda: b.js(tab, "window.intercepted") == path[1:], "DevTools continuation")
        # The original request is same-origin. Rewriting the destination to
        # another port in DevTools must not leak the full page URL.
        b.js(tab, """window.intercepted = null;
            fetch('/intercept-referrer', {referrerPolicy:'same-origin'})
                .then(r=>r.text()).then(t=>intercepted=t, e=>intercepted=e.name);1""")
        event = receive("method", "Fetch.requestPaused")["params"]
        assert event["request"]["url"] == origin + "/intercept-referrer"
        call(5, "Fetch.continueRequest", requestId=event["requestId"], url=other + "/referrer")
        until(lambda: b.js(tab, "window.intercepted!==null"), "DevTools URL change")
        assert b.js(tab, "window.intercepted") == ""
        call(6, "Fetch.disable")
        fetches(b, tab, origin)
    finally:
        sock.close()


def begin_pending(browser, tab, s, path):
    s.started.clear()
    s.disconnected.clear()
    browser.js(tab, f"""
        window.pending = null;
        window.stopPending = new AbortController();
        real.contentWindow.fetch('/{path}', {{signal:stopPending.signal}})
           .then(() => window.pending = 'unexpected success',
                 e => window.pending = e.name);
        true
    """)
    assert s.started.wait(timeout=12), path


def restart(b, tab, origin, s):
    import psutil
    parent = psutil.Process(b.process.pid)

    def network():
        children = []
        for child in parent.children(recursive=True):
            try:
                if ("--utility-sub-type=network.mojom.NetworkService" in child.cmdline()
                        and os.getpgid(child.pid) == b.process.pid):
                    children.append(child)
            except psutil.NoSuchProcess:
                continue
        return children

    children = network()
    assert len(children) == 1, children
    old = children[0]
    begin_pending(b, tab, s, 'quit')
    old.send_signal(signal.SIGKILL)
    assert s.disconnected.wait(timeout=10)
    failure = until(lambda: b.js(tab, "pending"), "pending request completion")
    assert failure == 'TypeError', failure
    until(lambda: any(p.pid != old.pid for p in network()), "network service replacement")
    until(lambda: resolve(b, tab, f"fetch('{origin}/warm').then(r=>r.text())") ==
          {"value": "warm"}, "network recovery")
    fetches(b, tab, origin)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("--restart-network", action="store_true")
    opts = parser.parse_args()
    with server() as (s, url), server() as (remote, other):
        remote.origin = url
        s.destination = other
        with launch(opts.binary, url=url + "/scope/page") as b:
            tab = b.json("tabs")["active_tabid"]
            until(lambda: b.js(tab, "document.title") == "Loaded", "local page")

            def check(expression, expected):
                result = resolve(b, tab, expression)
                assert result == {"value": expected}, (expression, result)

            check("""(async () => {
                const frame = (w, src) => {
                    const f = w.document.createElement('iframe');
                    if (src) f.src = src;
                    w.document.body.appendChild(f);
                    return f;
                };
                window.empty = frame(window);
                window.inner = frame(empty.contentWindow);
                window.cold = frame(window);
                window.real = frame(window, '/child');
                await new Promise(r => real.onload = r);
                return real.contentDocument.title;
            })()""", "Loaded")
            fetches(b, tab, url)
            check("inner.contentWindow.fetch('data:text/plain,nested').then(r=>r.text())", "nested")
            check("""(async () => {
                const u = URL.createObjectURL(new Blob(['child blob']));
                try { return await (await empty.contentWindow.fetch(u)).text(); }
                finally { URL.revokeObjectURL(u); }
            })()""", "child blob")
            for dest, policy, expected in (
                (url, "same-origin", url + "/scope/page"),
                (url, "no-referrer", ""),
                (other, "same-origin", ""),
                (other, "strict-origin-when-cross-origin", url + "/"),
                (other, "unsafe-url", url + "/scope/page"),
            ):
                check(f"fetch('{dest}/referrer',{{referrerPolicy:'{policy}'}}).then(r=>r.text())",
                      expected)
            check("fetch('/referrer-redirect',{referrerPolicy:'unsafe-url'}).then(r=>r.text())", "")
            check("""fetch('/referrer', {referrer: location.origin + '/long/' + 'x'.repeat(4100),
                     referrerPolicy:'unsafe-url'}).then(r=>r.text())""", url + "/")
            devtools(b, tab, url, other)
            check("""(async () => {
                const sw = navigator.serviceWorker;
                const claimed = new Promise(r => sw.oncontrollerchange = r);
                await sw.register('/scope/sw.js');
                await sw.ready;
                if (!sw.controller) await claimed;
                return (await fetch('/synthetic')).text();
            })()""", "worker")
            check("fetch('/forward').then(r=>r.text())", "from-worker")
            fetches(b, tab, url)
            check(f"fetch('{other}/allowed',{{headers:{{'X-Frame-Check':'ok'}}}}).then(r=>r.text())", "ok")
            assert ("OPTIONS", "/allowed", b"") in remote.hits
            denied = resolve(b, tab, f"fetch('{other}/denied').then(r=>r.text())")
            assert denied == {"error": "TypeError"}, denied
            assert ("GET", "/denied", b"") in remote.hits
            begin_pending(b, tab, s, 'hold')
            b.js(tab, "stopPending.abort();true")
            assert until(lambda: b.js(tab, "pending"), "fetch aborted") == "AbortError"
            assert s.disconnected.wait(timeout=12)
            check("""Promise.all(Array.from({length:32}, async (_,i) => {
                const text = await (await real.contentWindow.fetch(
                    i%4===0 ? '/redirect' : '/many'+i)).text();
                return text === (i%4===0 ? 'real' : 'many'+i);
            })).then(values=>values.every(Boolean))""", True)
            if opts.restart_network:
                restart(b, tab, url, s)
                check("fetch('/synthetic').then(r=>r.text())", "worker")
            check("""(async () => {
                const doc = real.contentWindow;
                doc.addEventListener('pagehide', () => doc.navigator.sendBeacon('/beacon','bye'));
                const moved = new Promise(r => real.onload = r);
                real.src = '/other';
                await moved;
                return real.contentWindow.location.pathname;
            })()""", "/other")
            until(lambda: ("POST", "/beacon", b"bye") in s.hits, "pagehide beacon")
            check("""(async () => {
                const reg = await navigator.serviceWorker.getRegistration();
                return reg.unregister();
            })()""", True)
    print("PASS inherited frames, DevTools refresh, referrer policies, SW claim and fallback, CORS, redirects, "
          "data, blob, cancellation, concurrent redirects, pagehide beacon" + (", network service replacement" if opts.restart_network else ""))


if __name__ == "__main__":
    main()
