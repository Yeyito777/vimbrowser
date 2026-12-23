#!/usr/bin/env python3
"""Check per-tab observation, blocking and redirects against a loopback server.

Linux: python3 tests/engine_network_test.py build-ci/Release/vimbrowser
Pass --wrap to exercise eviction from the 1,000-record rolling log.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import http.server
import json
import socket
import threading
import time
from urllib.parse import urlsplit

from engine_harness import launch, until


class Fixture(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *_):
        pass

    def do_GET(self):
        self.serve()

    def do_POST(self):
        self.serve(self.rfile.read(int(self.headers["Content-Length"])))

    def serve(self, body=b""):
        parsed = urlsplit(self.path)
        path = parsed.path
        self.server.received.append((self.headers.get("Host"), path, body))
        kind = "text/plain"
        data = b"seen:" + body
        if path == "/gate":
            self.server.waiting.set()
            if not self.server.release.wait(15):
                self.send_error(504)
                return
        if path == "/redirect":
            self.send_response(302)
            self.send_header("Location", self.server.tracker + "/after-redirect")
        else:
            self.send_response(200)
        if path == "/page":
            kind = "text/html"
            data = b"<!doctype html><title>Loopback</title><body>local</body>"
        if path == "/style":
            kind = "text/css"
            data = b"body { --fixture: allowed; }"
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Type", kind)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


@contextmanager
def fixture():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server:
        server.received = []
        server.waiting = threading.Event()
        server.release = threading.Event()
        server.tracker = f"http://stats.tapad.com:{server.server_port}"
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield server
        finally:
            server.release.set()
            server.shutdown()
            thread.join()


def resolve(b, tab, expression):
    b.js(tab, f"""window.out = null; Promise.resolve({expression})
        .then(x => window.out = {{value:x}}, e => window.out = {{error:e.name}}); 1""")
    return json.loads(until(lambda: b.js(tab, "out && JSON.stringify(out)"),
                            "fixture response", timeout=25))


def waiting_for_network(b):
    with socket.socket(socket.AF_UNIX) as client:
        client.settimeout(1)
        client.connect(str(b.profile / "ipc.sock.health"))
        client.sendall(b"health\n")
        with client.makefile("rb") as source:
            op = json.load(source)["operation"]
    return op and op["command"] == "network" and op["state"] == "in_flight"


def verify_record(b, tab, root, net):
    body = 'first "line"\\\r\n\x00\b\f\t' + "Ω日" * 8192
    note = 'two "quotes" and a \\'
    request = json.dumps({"method": "POST", "body": body,
                          "headers": {"X-Fixture": note}})
    data = resolve(b, tab, f"fetch('/echo/text', {request}).then(r=>r.text())")
    assert data == {"value": "seen:" + body}
    match = net("wait", root + "/echo/text", 1500)["request"]
    rid = match["id"]
    until(lambda: net("detail", rid)["complete"], "text capture")
    detail = net("detail", rid)
    summary = net("list")["requests"][-1]
    assert summary["id"] == rid and summary["request_status"] == "success"
    assert summary["duration_ms"] >= 0
    assert summary["body_size"] == len(("seen:" + body).encode())
    assert not summary["body_truncated"]
    assert detail["request_body"] == body
    assert detail["request_body_size"] == len(body.encode())
    assert not detail["request_body_truncated"]
    for key, value in summary.items():
        assert detail[key] == value, key
    assert set(detail) - set(summary) == {
        "request_headers", "response_headers", "request_body",
        "request_body_size", "request_body_truncated"}
    for key, name, value in (("request_headers", "x-fixture", note),
                             ("response_headers", "content-type", "text/plain")):
        assert any(h["name"].lower() == name and h["value"] == value
                   for h in detail[key]), key


def verify_wait(b, tab, server, root, net):
    prefix = root + "/echo/future"
    cursor = net("capture", "status")["latest_request_id"]
    b.js(tab, """fetch('/gate').then(() => fetch('/echo/other'))
        .then(() => fetch('/echo/future')); true""")
    assert server.waiting.wait(5)
    with ThreadPoolExecutor(max_workers=1) as pool:
        pending = pool.submit(net, "wait", prefix, 900, cursor)
        try:
            until(lambda: waiting_for_network(b), "in-flight match")
        finally:
            server.release.set()
        response = pending.result(timeout=5)
        assert response["matched"] and not response["timed_out"], response
        request = response["request"]
        assert request["url"] == prefix and request["id"] > cursor, response
        assert net("wait", root + "/echo", 100, cursor)["request"]["id"] == request["id"]
        # The first wait's old deadline falls inside this new wait. A stale
        # callback must not time out the new operation.
        started = time.monotonic()
        expired = net("wait", prefix, 1200, request["id"])
        assert time.monotonic() - started >= 1.15
        assert expired == {"matched": False, "timed_out": True,
                           "after_request_id": request["id"]}, expired
        other_url = root + "/page?closing-tab"
        other = b.json("open-background-tab", other_url)["tabs"][-1]["id"]
        until(lambda: b.js(other, "document.title") == "Loopback", "closing tab")
        target = next(t for t in b.browser_cdp("Target.getTargets")["targetInfos"]
                      if t["type"] == "page" and t["url"] == other_url)
        pending = pool.submit(b.json, "network", other, "wait", prefix, 5000)
        until(lambda: waiting_for_network(b), "wait before close")
        b.browser_cdp("Target.closeTarget", targetId=target["targetId"])
        try:
            pending.result(timeout=3)
        except RuntimeError as e:
            assert "tab has no client" in str(e), e
        else:
            raise AssertionError("pending capture survived tab removal")


def run(binary, wrap):
    with fixture() as server:
        root = f"http://127.0.0.1:{server.server_port}"
        # Local proxy plus a resolver rule for the non-loopback host spellings.
        # All sites serve the same test content, with no external DNS or HTTP.
        flags = ("--host-resolver-rules=MAP * 127.0.0.1",
                 f"--proxy-server={root}", "--proxy-bypass-list=127.0.0.1")
        url = root + "/page"
        tracker = server.tracker
        def hit(path):
            return any(p == path for _, p, _ in server.received)
        with launch(binary, url=url, switches=flags) as b:
            tab = b.json("tabs")["active_tabid"]
            until(lambda: b.js(tab, "document.title") == "Loopback", "local page")
            def net(*args):
                return b.json("network", tab, *args)
            def get(href):
                return resolve(b, tab, f"fetch({json.dumps(href)}).then(r=>r.text())")
            def records():
                return net("list")["requests"]
            assert not net("capture", "status")["enabled"]
            assert get("/plain?tapad.com") == {"value": "seen:"}
            # The non-matching suffix control must reach our server.
            safe = tracker.replace("stats.tapad.com", "nottapad.com")
            assert get(safe + "/allowed") == {"value": "seen:"} and hit("/allowed")
            assert "error" in get(tracker + "/blocked") and not hit("/blocked")
            assert "error" in get("/redirect") and not hit("/after-redirect")
            style = resolve(b, tab, f"""new Promise((resolve,reject) => {{
                const el = document.createElement('link');
                el.rel = 'stylesheet'; el.href = '{tracker}/style';
                el.onload = () => resolve(getComputedStyle(document.body)
                    .getPropertyValue('--fixture').trim());
                el.onerror = reject; document.head.append(el);
            }})""")
            assert style == {"value": "allowed"} and hit("/style"), style
            assert not records()
            status = net("capture", "on", root + "/echo")
            assert status["enabled"] and status["latest_request_id"] == 0
            assert get("/uncaptured") == {"value": "seen:"}
            assert "error" in get(tracker + "/filtered") and not hit("/filtered")
            data = resolve(b, tab, """fetch('/echo', {method:'POST',body:'payload'})
                           .then(r=>r.text())""")
            assert data == {"value": "seen:payload"}, data
            match = net("wait", root + "/echo", 2000)
            assert match["matched"] and match["request"]["method"] == "POST", match
            rid = match["request"]["id"]
            until(lambda: net("detail", rid)["complete"], "completed capture")
            assert net("detail", rid)["request_body"] == "payload"
            assert b.ipc("network", tab, "body", rid) == "seen:payload"
            assert len(records()) == 1
            other = b.json("open-background-tab", url)["tabs"][-1]["id"]
            assert resolve(b, other, "fetch('/echo').then(r=>r.text())") == {"value":"seen:"}
            assert not b.json("network", other, "list")["requests"]
            assert len(records()) == 1
            net("capture", "on", tracker)
            assert "error" in get(tracker + "/recorded") and not hit("/recorded")
            until(lambda: len(records()) == 2 and records()[-1]["complete"],
                  "blocked completion in trace")
            assert records()[-1]["url"] == tracker + "/recorded"
            top = b.json("open-background-tab", tracker+"/page")["tabs"][-1]["id"]
            until(lambda: b.js(top, "document.title") == "Loopback", "top-level exemption")
            cursor = net("capture", "off")["latest_request_id"]
            assert get("/echo") == {"value": "seen:"}
            assert net("capture", "status")["latest_request_id"] == cursor
            assert net("clear")["cleared"] and not records()
            net("capture", "on", root + "/echo")
            assert get("/echo/new") == {"value": "seen:"}
            assert net("wait", root + "/echo", 2000, cursor)["request"]["id"] > cursor
            verify_record(b, tab, root, net)
            verify_wait(b, tab, server, root, net)
            if wrap:
                count = 1008
                batch = resolve(b, tab, f"""(async () => {{
                  for (let start=0;start<{count};start+=6)
                    await Promise.all(Array.from({{length:6}},(_,i) =>
                      fetch('/echo/' + (start+i)).then(r=>r.text())));
                  return 'ok';
                }})()""")
                assert batch == {"value": "ok"}, batch
                until(lambda: records()[-1]["complete"], "last record")
                events = records()
                assert len(events) == 1000
                first = events[0]["id"]
                assert [x["id"] for x in events] == list(range(first, first + 1000))
                for offset in (0, 25, 500, 999):
                    assert net("detail", first+offset)["url"] == events[offset]["url"]
                try:
                    net("detail", first-1)
                except RuntimeError as e:
                    assert "no such request" in str(e), e
                else:
                    raise AssertionError("evicted record still present")
        with launch(binary, url=url, switches=(*flags, "--disable-vimbrowser-content-blocking",
                                               "--enable-vimbrowser-network-capture")) as b:
            tab = b.json("tabs")["active_tabid"]
            until(lambda: b.js(tab, "document.title") == "Loopback", "local page")
            assert net("capture", "off")["global_enabled"]
            assert get(tracker + "/optout") == {"value":"seen:"} and hit("/optout")
            assert net("wait", tracker + "/optout", 2000)["matched"]
    print("PASS network blocking, redirect, exemptions, per-tab capture, event wait, timeout, close, clear, global modes"
          + (", ring rollover" if wrap else ""))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--wrap", action="store_true")
    options = parser.parse_args()
    run(options.binary, options.wrap)
