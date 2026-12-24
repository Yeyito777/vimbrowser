#!/usr/bin/env python3
"""Check speculation rules: prefetch runs, prerender is refused quietly.

Linux: python3 tests/engine_speculation_test.py build-ci/Release/vimbrowser

A prerender rule must keep doing what it always did here: the page can see
the whole API, no request leaves for the rule, nothing is left behind, and
the later navigation is an ordinary one. DevTools is told why. The same run
must pass on builds from before and after the prerender code was removed.
"""
import argparse
from contextlib import contextmanager
import http.server
import json
import threading
import urllib.request

import websocket

from engine_harness import MAC, launch, until
from engine_network_test import never, resolve


# "both" is in a prefetch and a prerender rule: only the prefetch may fetch it.
RULES = {
    "prerender": [
        {"source": "list", "urls": ["/prerender", "/both"], "eagerness": "immediate"},
        {"source": "list", "urls": ["/blank"], "eagerness": "immediate",
         "target_hint": "_blank"},
    ],
    "prefetch": [
        {"source": "list", "urls": ["/prefetch", "/both"], "eagerness": "immediate"},
    ],
}
WATCH = """<script>
    window.changes = 0;
    document.addEventListener('prerenderingchange', () => changes++);
    window.early = document.prerendering;
</script>"""
FACTS = """({
    supports: HTMLScriptElement.supports('speculationrules'),
    prerendering: document.prerendering,
    early: early,
    handler: 'onprerenderingchange' in document,
    changes: changes,
    activation: performance.getEntriesByType('navigation')[0].activationStart,
    visible: document.visibilityState,
})"""
ORDINARY = {"supports": True, "prerendering": False, "early": False, "handler": True,
            "changes": 0, "activation": 0, "visible": "visible"}


class Page(http.server.BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        purpose = self.headers.get("Sec-Purpose", "")
        self.server.hits.append((self.path, purpose))
        name = self.path.strip("/") or "start"
        rules = ""
        if self.path == "/rules":
            rules = f'<script type="speculationrules">{json.dumps(RULES)}</script>'
        data = f"<!doctype html><title>{name}</title>{WATCH}{rules}<body>{name}".encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        if self.path == "/clear":
            self.send_header("Clear-Site-Data", '"prefetchCache", "prerenderCache", "cache"')
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


@contextmanager
def fixture():
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Page) as server:
        server.hits = []
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            yield server, f"http://127.0.0.1:{server.server_port}"
        finally:
            server.shutdown()
            thread.join()


def between(b, tab, expression):
    """Evaluate while a navigation may replace the document."""
    try:
        return b.js(tab, expression)
    except RuntimeError as error:  # Between two documents.
        assert "ERR " in str(error), error
        return None


def go(b, tab, path):
    b.js(tab, f"location.assign({json.dumps(path)}); true")
    until(lambda: between(b, tab, "location.pathname + document.readyState") ==
          path + "complete", f"navigation to {path}")


def devtools_reasons(b, url, count):
    """Preload.enable replays the state of every rule of the document."""
    with urllib.request.urlopen(f"http://127.0.0.1:{b.port}/json/list", timeout=5) as r:
        address = next(t["webSocketDebuggerUrl"] for t in json.load(r)
                       if t["type"] == "page" and t["url"] == url)
    sock = websocket.create_connection(address, timeout=8, suppress_origin=True)
    try:
        for i, (method, params) in enumerate((
                # A client may forbid prerendering. It must still be answered.
                ("Page.enable", {}),
                ("Page.setPrerenderingAllowed", {"isAllowed": False}),
                ("Page.setPrerenderingAllowed", {"isAllowed": True}),
                ("Preload.enable", {}))):
            sock.send(json.dumps({"id": i, "method": method, "params": params}))
        found, answers = {}, set()
        while len(found) < count or len(answers) < 4:
            message = json.loads(sock.recv())
            if "id" in message:
                assert "error" not in message, message
                answers.add(message["id"])
            if message.get("method") == "Preload.prerenderStatusUpdated":
                p = message["params"]
                key = p["key"]
                found[key["url"]] = (key["action"], key.get("targetHint"), p["status"],
                                     p.get("prerenderStatus"))
        return found
    finally:
        sock.close()


def credentials(b, tab):
    """Credential calls that cannot succeed must settle, not hang or crash.

    The results are printed, so that two builds can be compared.
    """
    facts = {}
    # There is no user activation, so no digital credential may be shown.
    facts["digital"] = resolve(b, tab, """(async () => {
        if (!('DigitalCredential' in window)) return 'absent';
        return navigator.credentials.get({mediation: 'required', digital: {requests:
            [{protocol: 'openid4vp-v1-unsigned', data: {}}]}}).then(() => 'granted');
    })()""")
    # Abort while the browser is still asking the provider. The rejection for a
    # failed provider is delayed on purpose, so an abort is the quick way out.
    facts["fedcm"] = resolve(b, tab, """(async () => {
        if (!('IdentityCredential' in window)) return 'absent';
        const stop = new AbortController();
        setTimeout(() => stop.abort(), 300);
        return navigator.credentials.get({signal: stop.signal, identity: {providers: [
            {configURL: 'https://idp.invalid/config.json', clientId: '1'}
        ]}}).then(() => 'granted');
    })()""")
    facts["prevent"] = resolve(b, tab,
                               "navigator.credentials.preventSilentAccess().then(() => 'done')")
    for name in ("digital", "fedcm"):
        assert facts[name].get("error") or facts[name] == {"value": "absent"}, facts
    assert facts["prevent"] == {"value": "done"}, facts
    return facts


def run(binary):
    with fixture() as (server, root), launch(binary, url=root + "/") as b:
        tab = b.json("tabs")["active_tabid"]
        until(lambda: between(b, tab, "document.title") == "start", "first page")

        def hits(path):
            return [purpose for p, purpose in server.hits if p == path]

        def facts():
            return json.loads(b.js(tab, f"JSON.stringify({FACTS})"))

        go(b, tab, "/rules")
        until(lambda: hits("/prefetch") and hits("/both"), "prefetch requests")
        never(lambda: hits("/prerender") or hits("/blank") or
              any("prerender" in purpose for _, purpose in server.hits),
              "a prerender rule sent a request")
        assert all("prefetch" in p for p in hits("/prefetch") + hits("/both")), server.hits
        assert len(hits("/prefetch")) == len(hits("/both")) == 1, server.hits
        assert facts() == ORDINARY, facts()

        reasons = devtools_reasons(b, root + "/rules", 3)
        refused = ("Failure", "PreloadingDisabled")
        assert reasons == {
            root + "/prerender": ("Prerender", None, *refused),
            root + "/both": ("Prerender", None, *refused),
            root + "/blank": ("Prerender", "Blank", *refused),
        }, reasons

        # The prerendered URL loads now, once, as a plain navigation.
        go(b, tab, "/prerender")
        assert hits("/prerender") == [""], server.hits
        assert facts() == ORDINARY, facts()

        # The prefetched document is used. No second request may leave.
        # Only a visible window prefetches. The hidden one of the macOS tests
        # counts as visible just long enough for the first page above.
        for path in () if MAC else ("/prefetch", "/both"):
            go(b, tab, "/rules")
            until(lambda: hits(path), "prefetch")
            before = len(hits(path))
            until(lambda: b.js(tab, "document.readyState") == "complete", "rules page")
            never(lambda: len(hits(path)) > before + 1, "repeated prefetch")
            before = len(hits(path))
            go(b, tab, path)
            assert len(hits(path)) == before, (path, server.hits)
            assert facts() == ORDINARY, facts()

        # Clearing the two caches has to finish: the response waits for it.
        assert resolve(b, tab, "fetch('/clear').then(r => r.status)") == {"value": 200}
        # A page without rules has no prefetch to use.
        before = len(hits("/both"))
        go(b, tab, "/")
        go(b, tab, "/both")
        assert len(hits("/both")) == before + 1 and hits("/both")[-1] == "", server.hits

        seen = credentials(b, tab)
    print("PASS prefetch used once, prerender refused without a request, page API, "
          f"DevTools reasons, Clear-Site-Data, credential refusals {json.dumps(seen)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    run(parser.parse_args().binary)
