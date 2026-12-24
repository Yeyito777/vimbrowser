#!/usr/bin/env python3
"""Check per-tab observation, blocking and redirects against a loopback server.

Linux: python3 tests/engine_network_test.py build-ci/Release/vimbrowser
Pass --wrap to exercise eviction from the 1,000-record rolling log.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import gzip
import hashlib
import http.server
import json
import socket
import tempfile
import threading
import time
from urllib.parse import urlsplit

from engine_harness import launch, until
from engine_popup_race_test import Pages


# Every peer answers a URL on the message port it came with.
AGENT = """const answer = e => fetch(e.data).then(r => r.text(), () => 'failed')
    .then(text => e.ports[0].postMessage(text));"""
SCRIPTS = {
    "/worker.js": AGENT + "onmessage = answer;",
    "/shared.js": AGENT + "onconnect = e => { e.ports[0].onmessage = answer; };",
    "/service.js": AGENT + """onmessage = e => e.waitUntil(e.data.navigate
        ? clients.matchAll({includeUncontrolled: true}).then(all => all
            .find(client => client.url.endsWith(e.data.navigate)).navigate(e.data.to))
        : answer(e));""",
}
PEERS = "page frame framed_worker worker shared service".split()


def body_of(size, how):
    # Zeros compress about a thousand times, words about four times.
    return bytes(size) if how == "zeros" else (
        b"".join(b"%d words " % n for n in range(size // 8 + 1))[:size])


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
        if path.startswith("/gate"):
            self.server.waiting.set()
            if not self.server.release.wait(15):
                self.send_error(504)
                return
        location = {
            "/redirect": self.server.tracker + "/after-redirect",
            "/gate-hop": self.server.tracker + "/after-redirect",
            "/gate-keep": "/kept",
            "/hop": "/headers?hopped",
            "/to-program": "mailto:nobody@example.invalid",
            "/frame-hop": f"http://localhost:{self.server.server_port}/frame-hop-2",
            "/frame-hop-2": "/headers?framed",
            "/frame-return": f"http://localhost:{self.server.server_port}/frame-return-2",
            "/frame-return-2": f"http://127.0.0.1:{self.server.server_port}/headers?returned",
        }.get(path)
        if location:
            self.send_response(302)
            self.send_header("Location", location)
        else:
            self.send_response(200)
        if path == "/page":
            kind = "text/html"
            data = b"<!doctype html><title>Loopback</title><body>local</body>"
        if path == "/style":
            kind = "text/css"
            data = b"body { --fixture: allowed; }"
        if path == "/frame":
            kind = "text/html"
            data = (f"<!doctype html><script>{AGENT}"
                    "const worker = new Worker('/worker.js');"
                    "onmessage = e => e.data.worker"
                    "  ? worker.postMessage(e.data.worker, [e.ports[0]]) : answer(e);"
                    "</script>").encode()
        if path in SCRIPTS:
            kind = "text/javascript"
            data = SCRIPTS[path].encode()
        if path == "/body":
            size, how = parsed.query.split("&")[:2]
            data = body_of(int(size), how)
            if how in ("gzip", "zeros"):
                data = gzip.compress(data)
                self.send_header("Content-Encoding", "gzip")
            if how == "chunked":
                data = b"".join(b"%x\r\n%b\r\n" % (len(part), part) for part in
                                (data[i:i + 50000] for i in range(0, len(data), 50000))
                                ) + b"0\r\n\r\n"
                self.send_header("Transfer-Encoding", "chunked")
        if path == "/headers":
            seen = {name.lower(): value for name, value in self.headers.items()}
            data = json.dumps(seen).encode()
            self.server.headers[parsed.query] = seen
        if path == "/hop":
            self.send_header("Set-Cookie", "hop=set; Path=/; SameSite=Lax")
        if path == "/frame-hop-2":
            self.send_header("Set-Cookie", "strict=set; Path=/; SameSite=Strict")
        if path == "/set-cookies":
            for cookie in ("set-plain=1", "set-none=1; SameSite=None; Secure",
                           "set-insecure=1; SameSite=None", "set-foreign=1; Domain=example.com"):
                self.send_header("Set-Cookie", cookie)
            self.send_header("Access-Control-Allow-Credentials", "true")
            self.send_header("Access-Control-Allow-Origin", self.headers["Origin"])
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Type", kind)
        if path not in ("/private", "/set-cookies"):
            self.send_header("Access-Control-Allow-Origin", "*")
        if not (path == "/body" and how == "chunked"):
            self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


@contextmanager
def fixture():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server:
        server.received = []
        server.headers = {}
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


def prefetch(b, tab, url, kind=""):
    """Prefetches run through the browser process. A cross-origin document has
    a request factory of its own there."""
    return resolve(b, tab, f"""new Promise(done => {{
        const link = document.createElement('link');
        link.rel = 'prefetch';
        link.as = '{kind}';
        link.href = {json.dumps(url)};
        link.onload = link.onerror = e => done(e.type);
        document.head.append(link);
    }})""")["value"]


def close_tab(b, url):
    target = next(t for t in b.browser_cdp("Target.getTargets")["targetInfos"]
                  if t["type"] == "page" and t["url"] == url)
    b.browser_cdp("Target.closeTarget", targetId=target["targetId"])


def never(probe, why, seconds=1):
    """Watch for something that must not happen, and fail as soon as it does."""
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        assert not probe(), why
        time.sleep(0.04)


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
        pending = pool.submit(b.json, "network", other, "wait", prefix, 5000)
        until(lambda: waiting_for_network(b), "wait before close")
        close_tab(b, other_url)
        try:
            pending.result(timeout=3)
        except RuntimeError as e:
            assert "tab has no client" in str(e), e
        else:
            raise AssertionError("pending capture survived tab removal")


def verify_paths(b, server, root):
    """Every kind of requester, before, during and after a live capture.

    With capture off, page and worker requests go straight to the network
    service. Turning it on has to reach documents and workers already running.
    """
    local = f"http://localhost:{server.server_port}"
    tracker = server.tracker

    def open_page(*command):
        tab = b.json(*command)["tabs"][-1]["id"]
        until(lambda: b.js(tab, "document.title") == "Loopback", "peer page")
        assert resolve(b, tab, f"""(async () => {{
            const frame = document.createElement('iframe');
            frame.src = '{local}/frame';
            const loaded = new Promise(done => frame.onload = done);
            document.body.append(frame);
            await loaded;
            const worker = new Worker('/worker.js');
            const shared = new SharedWorker('/shared.js').port;
            shared.start();
            await navigator.serviceWorker.register('/service.js');
            const service = (await navigator.serviceWorker.ready).active;
            const send = {{
                frame: (url, port) => frame.contentWindow.postMessage(url, '*', [port]),
                framed_worker: (url, port) =>
                    frame.contentWindow.postMessage({{worker: url}}, '*', [port]),
                worker: (url, port) => worker.postMessage(url, [port]),
                shared: (url, port) => shared.postMessage(url, [port]),
                service: (url, port) => service.postMessage(url, [port]),
            }};
            window.ask = (peer, url) => peer === 'page'
                ? fetch(url).then(r => r.text(), () => 'failed')
                : new Promise(done => {{
                    const channel = new MessageChannel();
                    channel.port1.onmessage = e => done(e.data);
                    send[peer](url, channel.port2);
                }});
            return 'ready';
        }})()""") == {"value": "ready"}
        return tab

    def ask(tab, peer, url):
        return resolve(b, tab, f"ask('{peer}', {json.dumps(url)})")["value"]

    def hit(path):
        return any(p == path for _, p, _ in server.received)

    def recorded(tab):
        return {r["url"]: r for r in b.json("network", tab, "list")["requests"]}

    def check_peers(tab, phase, captured):
        urls = {}
        for peer in PEERS:
            base = local if peer in ("frame", "framed_worker") else root
            urls[peer] = f"{base}/plain?{phase}-{peer}"
            assert ask(tab, peer, urls[peer]) == "seen:", (phase, peer)
            # Shared and service workers belong to no tab. They are neither
            # captured nor filtered.
            owned = peer not in ("shared", "service")
            for kind, url in (("direct", f"{tracker}/{phase}-{peer}"),
                              ("hop", f"{base}/redirect?{phase}-{peer}")):
                server.received.clear()
                result = ask(tab, peer, url)
                path = f"/{phase}-{peer}" if kind == "direct" else "/after-redirect"
                assert result == ("failed" if owned else "seen:"), (phase, peer, kind)
                assert hit(path) != owned, (phase, peer, kind)
        # These requests go through factories that live in the browser process.
        for peer, url, kind in (("prefetch", root, ""),
                                ("prefetch-document", local, "document")):
            urls[peer] = f"{url}/plain?{phase}-{peer}"
            assert prefetch(b, tab, urls[peer], kind) == "load", (phase, peer)
            server.received.clear()
            blocked = f"/{phase}-{peer}"
            assert prefetch(b, tab, tracker + blocked, kind) == "error", (phase, peer)
            assert not hit(blocked), (phase, peer)
        for peer, call in (("keepalive", "fetch(url, {keepalive: true})"),
                           ("later", "fetchLater(url, {activateAfter: 0})")):
            path = f"/{phase}-{peer}"
            urls[peer] = root + path
            b.js(tab, f"{{ const url = '{urls[peer]}'; {call}; }} 1")
            until(lambda: hit(path), f"{phase} {peer}")
        if captured:
            wanted = {u for p, u in urls.items() if p not in ("shared", "service")}
            until(lambda: wanted <= {u for u, r in recorded(tab).items()
                                     if r["complete"]}, f"{phase} records")
        seen = recorded(tab)
        for peer in urls:
            assert (urls[peer] in seen) == (
                captured and peer not in ("shared", "service")), (phase, peer)

    def semantics(tab, phase):
        """What the server and the page see must not depend on capture."""
        def fetched(url, options="{}"):
            return resolve(b, tab, f"fetch({json.dumps(url)}, {options})"
                                   ".then(r => r.text())")
        result = {}
        b.js(tab, "document.cookie = 'hop=; Path=/; Max-Age=0'; 1")
        sent = json.loads(fetched(f"/hop?{phase}")["value"])
        # The cookie set by the redirect goes out on the next request.
        assert "hop=set" in sent["cookie"], sent
        assert sent["referer"] == root + "/page", sent
        result["redirected"] = sent
        result["posted"] = json.loads(
            fetched("/headers?post", "{method: 'POST', body: 'x'}")["value"])
        assert result["posted"]["origin"] == root
        crossed = json.loads(fetched(local + "/headers?cross")["value"])
        assert crossed["origin"] == root and "cookie" not in crossed, crossed
        assert crossed["referer"] == root + "/", crossed
        result["crossed"] = crossed
        # A chain that ends on another site is labelled as cross-site.
        chained = json.loads(fetched("/frame-hop")["value"])
        assert chained["sec-fetch-site"] == "cross-site", chained
        assert chained["origin"] == root and "cookie" not in chained, chained
        result["chained"] = chained
        size = 3 << 20
        assert resolve(b, tab, f"""new Promise((done, fail) => {{
            const x = new XMLHttpRequest();
            let sent = 0;
            x.upload.onload = e => sent = e.loaded;
            x.onload = () => done([sent, x.responseText.length]);
            x.onerror = fail;
            x.open('POST', '/upload');
            x.send('u'.repeat({size}));
        }})""") == {"value": [size, size + len("seen:")]}, phase
        # CORS still decides what a page may read.
        assert "error" in fetched(local + "/private")
        assert fetched("/private") == {"value": "seen:"}
        assert resolve(b, tab, f"fetch('{local}/private', {{mode: 'no-cors'}})"
                               ".then(r => r.type)") == {"value": "opaque"}
        # A subframe redirected across sites stays third-party.
        server.headers.pop("framed", None)
        b.js(tab, """{ const f = document.createElement('iframe');
            f.src = '/frame-hop'; document.body.append(f); } 1""")
        until(lambda: "framed" in server.headers, "redirected frame")
        assert "strict=set" not in server.headers["framed"].get("cookie", "")
        # One that comes back through another site is not same-origin either,
        # and the page may not see when that site answered.
        server.headers.pop("returned", None)
        redirected = resolve(b, tab, """new Promise(done => {
            const f = document.createElement('iframe');
            f.src = '/frame-return';
            f.onload = () => setTimeout(() => done(performance.getEntriesByType('resource')
                .filter(e => e.name.includes('return') && e.redirectStart).length), 50);
            document.body.append(f);
        })""")
        site = server.headers["returned"]["sec-fetch-site"]
        assert (site, redirected) == ("cross-site", {"value": 0}), (site, redirected)
        # A urn:uuid has no page behind it. It must fail and leave the frame
        # able to load something else.
        assert resolve(b, tab, """new Promise(done => {
            const f = document.createElement('iframe');
            f.src = 'urn:uuid:5e2a1f0c-3b7d-4c1e-9a64-0d8f7b2c6e15';
            document.body.append(f);
            setTimeout(() => {
                f.onload = () => {
                    let href = '';
                    try { href = f.contentWindow.location.href; } catch {}
                    if (href.endsWith('/page?after-urn')) done(f.contentDocument.title);
                };
                f.src = '/page?after-urn';
            }, 300);
        })""") == {"value": "Loopback"}, phase
        return result

    tab = open_page("open-background-tab", root + "/page")
    targets = b.browser_cdp("Target.getTargets")["targetInfos"]
    assert any(t["type"] == "iframe" and t["url"].startswith(local) for t in targets), targets
    named = open_page("open-background-context-tab", "netpaths", root + "/page?named")
    other = f"{root}/plain?named-"
    b.js(tab, "document.cookie = 'jar=default; Path=/'; 1")

    check_peers(tab, "before", False)
    before = semantics(tab, "before")

    def switch(capture, path):
        """Flip capture while the server is still holding a request."""
        server.waiting.clear()
        server.release.clear()
        server.received.clear()
        b.js(tab, f"window.held = ask('page', '{path}'); 1")
        assert server.waiting.wait(5)
        b.json("network", tab, "capture", capture)
        server.release.set()
        return resolve(b, tab, "held")["value"]

    # A held request finishes across the switch, but capture starts with new
    # requests. A held redirect to a tracker is stopped in both directions.
    assert switch("on", "/gate") == "seen:"
    assert root + "/gate" not in recorded(tab)
    b.json("network", tab, "capture", "off")
    for capture in ("on", "off", "on"):
        assert switch(capture, "/gate-hop") == "failed", capture
        assert not hit("/after-redirect"), capture
    check_peers(tab, "during", True)
    during = semantics(tab, "during")
    assert during == before, (before, during)

    # Capture belongs to one tab, and named contexts have their own cookies.
    assert ask(named, "page", other + "off") == "seen:"
    assert other + "off" not in recorded(tab) and not recorded(named)
    b.json("network", named, "capture", "on")
    check_peers(named, "named", True)
    sent = json.loads(ask(named, "page", "/headers?named"))
    assert "jar=default" not in sent.get("cookie", ""), sent
    assert not any("named-page" in url for url in recorded(tab))

    b.json("network", tab, "capture", "off")
    check_peers(tab, "after", False)
    assert semantics(tab, "after") == before
    # The other tab is still capturing.
    assert ask(named, "page", other + "still") == "seen:"
    until(lambda: other + "still" in recorded(named), "independent capture")


def verify_unloadable(b, tab, root, net):
    """Redirects are recorded per hop, and schemes nobody loads still finish."""
    net("clear")
    net("capture", "on", root)
    hopped = resolve(b, tab, "fetch('/hop?recorded').then(r => r.json())"
                             ".then(headers => headers.cookie)")
    assert "hop=set" in hopped.get("value", ""), hopped
    until(lambda: any(r["complete"] for r in net("list")["requests"]), "hop record")
    first, last = net("list")["requests"]
    assert first["url"] == root + "/hop?recorded", first
    assert last["url"] == root + "/headers?hopped", last
    assert first["cef_request_id"] == last["cef_request_id"], (first, last)
    assert last["status"] == 200 and last["request_status"] == "success", last
    for record in (first, last):
        names = [h["name"].lower() for h in net("detail", record["id"])["request_headers"]]
        assert names.count("accept-language") == 1, names
    for url in ("vb-unknown://host/x", "mailto:nobody@example.invalid",
                "ftp://127.0.0.1/x"):
        net("clear")
        net("capture", "on", url)
        b.js(tab, f"""{{ const f = document.createElement('iframe');
            f.id = 'unloadable'; f.src = {json.dumps(url)}; document.body.append(f); }} 1""")
        until(lambda: any(r["complete"] for r in net("list")["requests"]), url)
        record, = net("list")["requests"]
        assert record["url"] == url and record["is_navigation"], record
        assert record["request_status"] == "failed" and record["status"] == 0, record
        b.js(tab, "document.getElementById('unloadable').remove(); 1")
    # As in Chrome, a link to another program does not cost the page.
    net("clear")
    net("capture", "on", "mailto:")
    b.js(tab, """window.kept = 1; const a = document.createElement('a');
        a.href = 'mailto:nobody@example.invalid'; a.click(); 1""")
    until(lambda: any(r["complete"] for r in net("list")["requests"]), "mailto link")
    time.sleep(0.3)
    assert b.js(tab, "window.kept === 1 && document.title") == "Loopback"
    # An address that somebody typed says what is wrong with it.
    b.json("open-focus-tab", "vb-unknown://host/typed")
    typed = until(lambda: b.json("tabs")["active_tabid"] not in (tab, None) and
                  b.json("tabs")["active_tabid"], "typed address")
    until(lambda: "vb-unknown" in b.js(typed, "document.body.innerText"), "error page")
    b.ipc("tab-close", typed)
    typed = b.json("open-background-tab", root + "/to-program")["tabs"][-1]["id"]
    until(lambda: "mailto" in b.js(typed, "document.body.innerText"), "error page")
    b.ipc("tab-close", typed)
    b.json("tab-focus", tab)
    net("capture", "on", root + "/echo")


def verify_bodies(b, tab):
    """Bodies of every size arrive whole, and one of up to 2 MB frees its
    connection even if the page never reads it."""
    sizes = (0, 1, 1023, 1024, 4095, 4096, 4097, 65536, 300000,
             2**21 - 4097, 2**21 - 4096, 2**21 - 1, 2**21, 2**21 + 1, 5000000)
    cases = [(size, how) for how in ("sized", "gzip", "zeros", "chunked") for size in sizes]
    got = resolve(b, tab, f"""Promise.all({json.dumps(cases)}.map(async ([size, how]) => {{
        const body = await (await fetch(`/body?${{size}}&${{how}}`)).arrayBuffer();
        const hash = new Uint8Array(await crypto.subtle.digest('SHA-256', body));
        return Array.from(hash, x => x.toString(16).padStart(2, '0')).join('');
    }}))""")["value"]
    for (size, how), digest in zip(cases, got, strict=True):
        assert digest == hashlib.sha256(body_of(size, how)).hexdigest(), (size, how)
    # Six unread bodies that held on to their connections would block the rest.
    unread = [(size, how) for size, how in cases
              if size <= 2**21 - 4096 and how != "zeros"]
    assert resolve(b, tab, f"""Promise.all({json.dumps(unread)}.map(([size, how]) =>
        fetch(`/body?${{size}}&${{how}}&unread`))).then(all => {{
            window.kept = all;
            return all.filter(response => response.ok).length;
        }})""") == {"value": len(unread)}
    b.js(tab, "delete window.kept; 1")


def restart_network_process(b, tab):
    import psutil

    def network_process():
        for p in psutil.Process(b.process.pid).children(recursive=True):
            try:
                if "--utility-sub-type=network.mojom.NetworkService" in p.cmdline():
                    return p
            except psutil.Error:
                continue

    old = network_process()
    assert old, "no network process"
    old.kill()
    until(lambda: resolve(b, tab, "fetch('/plain?restarted').then(r => r.text())")
          == {"value": "seen:"}, "network process restart")
    assert network_process().pid != old.pid


def verify_client_navigation(b, server, root):
    """A service worker can navigate a frame without touching the page around
    it. When it navigates the page, the request is the worker's, not the user's."""
    tab = b.json("open-background-tab", root + "/page?clients")["tabs"][-1]["id"]
    until(lambda: b.js(tab, "document.title") == "Loopback", "clients page")
    # The worker controls only pages loaded after it started.
    b.js(tab, """(async () => {
        await navigator.serviceWorker.register('/service.js', {scope: '/page'});
        window.worker = (await navigator.serviceWorker.ready).active;
        const frame = document.createElement('iframe');
        frame.src = '/page?inner';
        const loaded = new Promise(done => frame.onload = done);
        document.body.append(frame);
        await loaded;
        worker.postMessage({navigate: '/page?inner', to: '/page?moved'});
    })(); 1""")
    places = lambda: b.js(tab, """location.search +
        (frames[0] ? frames[0].location.search : '')""")
    until(lambda: "?moved" in places(), "navigated frame")
    assert places() == "?clients?moved", places()
    server.headers.pop("client", None)
    b.js(tab, """frames[0].navigator.serviceWorker.controller.postMessage(
        {navigate: '/page?moved', to: '/headers?client'}); 1""")
    until(lambda: "client" in server.headers, "frame's request")
    assert server.headers["client"]["sec-fetch-dest"] == "iframe", server.headers["client"]
    controlled = b.json("open-background-tab", root + "/page?controlled")["tabs"][-1]["id"]
    until(lambda: b.js(controlled, "document.title") == "Loopback", "controlled page")
    server.headers.pop("client", None)
    b.js(controlled, """navigator.serviceWorker.controller.postMessage(
        {navigate: '/page?controlled', to: '/headers?client'}); 1""")
    until(lambda: "client" in server.headers, "page's request")
    seen = server.headers["client"]
    assert (seen["sec-fetch-dest"], seen["sec-fetch-site"]) == (
        "document", "same-origin"), seen


def verify_written_cookies(b, tab, url):
    """A request carries the cookie its page has just written, even when the
    write is the first thing the page asks of a new network process. Such a
    write goes through the browser, and the request used to overtake it in
    about one of three rounds."""
    for number in range(12):
        restart_network_process(b, tab)
        with Pages(b) as pages:
            page = pages.attach(url)
            pages.call("Network.enable", page)
            sent = pages.call("Runtime.evaluate", page, awaitPromise=True,
                              returnByValue=True, expression=f"""
                document.cookie = 'written{number}=1; max-age=60';
                fetch('/headers?written').then(r => r.json())
                    .then(headers => headers.cookie || '')""")["result"]["value"]
            assert f"written{number}=1" in sent.split("; "), (number, sent)


def verify_lifecycle(b, tab, server, root):
    """Requests that outlive their page, and a network process that dies."""
    def fetched(url):
        return resolve(b, tab, f"fetch({json.dumps(url)}).then(r => r.text())")

    def hit(path):
        return any(p == path for _, p, _ in server.received)

    # The last page of a tab sends requests and leaves some of them held by the
    # server. Whether or not the tab captured, they finish as Chromium intends,
    # and trackers stay blocked at every step.
    for start, end in (("off", "off"), ("on", "on"), ("off", "on"), ("on", "off")):
        phase = f"{start}-{end}"
        url = f"{root}/page?leaving-{phase}"
        leaving = b.json("open-background-tab", url)["tabs"][-1]["id"]
        until(lambda: b.js(leaving, "document.title") == "Loopback", "leaving tab")
        b.json("network", leaving, "capture", start)
        server.received.clear()
        server.release.clear()
        assert b.js(leaving, f"""addEventListener('pagehide', () => {{
                navigator.sendBeacon('{server.tracker}/tracked', 'x');
                navigator.sendBeacon('/goodbye', 'x');
            }});
            for (const path of ['/gate-keep', '/gate-hop'])
                fetch(path, {{keepalive: true}}).catch(() => 0);
            navigator.sendBeacon('{server.tracker}/tracked', 'x')""")
        until(lambda: hit("/gate-keep") and hit("/gate-hop"), "held requests")
        b.json("network", leaving, "capture", end)
        close_tab(b, url)
        until(lambda: all(t["id"] != leaving for t in b.json("tabs")["tabs"])
              and all(t["url"] != url for t in
                      b.browser_cdp("Target.getTargets")["targetInfos"]),
              "closed tab")
        assert not hit("/kept"), phase
        server.release.set()
        until(lambda: hit("/kept"), f"request that outlives its tab, {phase}")
        until(lambda: hit("/goodbye"), f"beacon sent while closing, {phase}")
        never(lambda: hit("/tracked") or hit("/after-redirect"),
              f"tracker reached, {phase}")
        assert fetched("/plain?left") == {"value": "seen:"}

    # Make both prefetch factories before the process they lead to goes away.
    cross = f"http://localhost:{server.server_port}/plain?prefetch-"
    assert prefetch(b, tab, root + "/plain?prefetch-old") == "load"
    assert prefetch(b, tab, cross + "old", "document") == "load"
    restart_network_process(b, tab)
    assert prefetch(b, tab, root + "/plain?prefetch-new") == "load"
    assert prefetch(b, tab, cross + "new", "document") == "load"
    b.js(tab, "fetchLater('/later', {activateAfter: 0}); 1")
    until(lambda: hit("/later"), "fetchLater after a network process restart")
    server.received.clear()
    assert "error" in fetched(server.tracker + "/restarted")
    assert "error" in fetched("/redirect")
    assert not hit("/restarted") and not hit("/after-redirect")


def verify_devtools(b, url):
    """DevTools gets a request's raw headers and cookies from the network
    service, and the Application panel asks the browser for a site's name."""
    with Pages(b) as pages:
        page = pages.attach(url)
        site = pages.call("Network.fetchSchemefulSite", page,
                          origin="https://a.b.example.co.uk:444")
        assert site == {"schemefulSite": "https://example.co.uk"}, site
        # Shared Storage is gone, but its commands must still be answered.
        wanted = pages.send("Storage.getSharedStorageEntries", page,
                            ownerOrigin=url)
        while (reply := json.loads(pages.sock.recv())).get("id") != wanted:
            pass
        assert reply["error"]["message"] == "Shared storage is disabled", reply
        pages.call("Network.enable", page)
        pages.send("Runtime.evaluate", page, expression="""
            document.cookie = 'raw=1'; fetch('/echo/devtools'); 1""")
        while True:  # The socket has a timeout.
            event = json.loads(pages.sock.recv())
            sent = event.get("params", {})
            if (event.get("method") == "Network.requestWillBeSentExtraInfo" and
                    "raw=1" in sent["headers"].get("Cookie", "")):
                break
        assert "raw" in [c["cookie"]["name"] for c in sent["associatedCookies"]], sent


def verify_cookie_reports(b, url, other):
    """DevTools shows every cookie of a request, and why one was left out.
    Its Issues panel depends on what the network service tells the browser,
    which leaves out cookies that nothing is wrong with."""
    lax = "SameSiteUnspecifiedTreatedAsLax"
    kinds = {  # attributes, reasons to block it for a request from another site
        "plain": ({}, [lax]),
        "none": (dict(sameSite="None", secure=True), []),
        "lax": (dict(sameSite="Lax"), ["SameSiteLax"]),
        "strict": (dict(sameSite="Strict"), ["SameSiteStrict"]),
        "path": (dict(path="/elsewhere"), ["NotOnPath", lax]),
    }
    names = [f"{kind}-{n}" for kind in kinds for n in range(3)]
    kind_of = lambda name: name.split("-")[0]
    with Pages(b) as pages:
        page = pages.attach(url)
        pages.call("Storage.clearCookies")
        pages.call("Storage.setCookies", cookies=[
            dict(url=site, name=name, value="1", **kinds[kind_of(name)][0])
            for site in (url, other) for name in names])
        # The Application panel's table.
        for site in (url, other):
            shown = pages.call("Network.getCookies", page,
                               urls=[site, site.replace("/page", "/elsewhere")])
            assert sorted(c["name"] for c in shown["cookies"]) == sorted(names), shown

        pages.call("Audits.enable", page)
        pages.call("Network.enable", page)
        pages.send("Runtime.evaluate", page, expression=f"""
            fetch('/headers?same').then(() =>
                fetch('{other.replace("/page", "/set-cookies")}', {{credentials: 'include'}}))
            .then(() => fetch('/headers?last')); 1""")
        requests, issues, blocked = {}, {}, {}
        while True:  # The socket has a timeout.
            event = json.loads(pages.sock.recv())
            method, params = event.get("method"), event.get("params", {})
            if method == "Network.requestWillBeSentExtraInfo":
                requests[params["requestId"]] = {
                    c["cookie"]["name"]: sorted(c["blockedReasons"])
                    for c in params["associatedCookies"]}
            elif method == "Network.responseReceivedExtraInfo":
                for cookie in params["blockedCookies"]:
                    blocked[cookie["cookieLine"].split("=")[0]] = cookie["blockedReasons"]
            elif method == "Audits.issueAdded":
                issue = params["issue"]["details"].get("cookieIssueDetails")
                if issue:
                    assert issue["request"]["url"].endswith("/set-cookies"), issue
                    issues.setdefault(issue["operation"], {})[issue["cookie"]["name"]] = (
                        issue["cookieExclusionReasons"] + issue["cookieWarningReasons"])
            if len(requests) == 3 and len(issues.get("SetCookie", {})) == 3 and blocked:
                break

    first, crossing, last = requests.values()
    for seen in (first, last):
        assert seen == {name: ["NotOnPath"] if kind_of(name) == "path" else []
                        for name in names}, seen
    assert crossing == {name: sorted(kinds[kind_of(name)][1]) for name in names}, crossing
    assert blocked == {"set-plain": [lax], "set-insecure": ["SameSiteNoneInsecure"],
                       "set-foreign": ["InvalidDomain"]}, blocked
    warned = {
        "plain": ["Exclude" + lax, "WarnSameSiteUnspecifiedCrossSiteContext"],
        "none": ["WarnThirdPartyPhaseout"],
        "lax": ["ExcludeSameSiteLax"],
        "strict": ["ExcludeSameSiteStrict"],
        "path": ["Exclude" + lax],
    }
    assert issues["ReadCookie"] == {name: warned[kind_of(name)] for name in names}, issues
    assert issues["SetCookie"] == {
        "set-plain": warned["plain"], "set-none": warned["none"],
        "set-insecure": ["ExcludeSameSiteNoneInsecure", "WarnSameSiteNoneInsecure"],
    }, issues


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
            verify_paths(b, server, root)
            verify_client_navigation(b, server, root)
            verify_unloadable(b, tab, root, net)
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
            net("capture", "off")
            verify_bodies(b, tab)
            verify_lifecycle(b, tab, server, root)
            verify_written_cookies(b, tab, url)
            verify_devtools(b, url)
            verify_cookie_reports(b, url, url.replace("127.0.0.1", "localhost"))
        with launch(binary, url=url, switches=(*flags, "--disable-vimbrowser-content-blocking",
                                               "--enable-vimbrowser-network-capture")) as b:
            tab = b.json("tabs")["active_tabid"]
            until(lambda: b.js(tab, "document.title") == "Loopback", "local page")
            assert net("capture", "off")["global_enabled"]
            assert get(tracker + "/optout") == {"value":"seen:"} and hit("/optout")
            assert net("wait", tracker + "/optout", 2000)["matched"]
        # Blocking must not depend on the CORS loader, which this flag bypasses.
        # Chromium honours the flag only with an explicit data directory.
        with tempfile.TemporaryDirectory(prefix="vb-engine-data-") as data, launch(
                binary, url=url, switches=(*flags, "--disable-web-security",
                                           f"--user-data-dir={data}")) as b:
            tab = b.json("tabs")["active_tabid"]
            until(lambda: b.js(tab, "document.title") == "Loopback", "local page")
            private = f"http://localhost:{server.server_port}/private"
            assert get(private) == {"value": "seen:"}, "the flag had no effect"
            server.received.clear()
            assert "error" in get(tracker + "/unsafe") and not hit("/unsafe")
            assert "error" in get("/redirect") and hit("/redirect")
            assert not hit("/after-redirect")
    print("PASS network blocking, redirect, DevTools requests, exemptions, per-tab capture, frames and workers, named contexts, cookies, CORS, uploads, beacons, tab close, network restart, event wait, timeout, close, clear, global modes, unloadable schemes, blocking without the CORS loader"
          + (", ring rollover" if wrap else ""))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("--wrap", action="store_true")
    options = parser.parse_args()
    run(options.binary, options.wrap)
